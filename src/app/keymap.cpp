#include "keymap.h"
#include "appcontroller.h"
#include "cleargroups.h"
#include "ctlconfig.h"
#include "docstore.h"
#include "macros.h"
#include "prodoc.h"
#include "props.h"
#include "screens.h"
#include "settings.h"
#include "stage.h"
#include "timers.h"
#include <QGuiApplication>
#include <QKeyEvent>
#include <QKeySequence>
#include <QQuickItem>
#include <QQuickWindow>

using rv::data::KeyMapping;
using Keyboard = KeyMapping::ComputerKeyboard;

namespace hotkey {

QString name(rv::data::KeyCode c)
{
    return c == rv::data::KEY_CODE_UNKNOWN ? QString() : QString::fromStdString(rv::data::KeyCode_Name(c)).remove("KEY_CODE_").remove("ANSI_");
}

rv::data::KeyCode code(const QString &n)
{
    rv::data::KeyCode c = rv::data::KEY_CODE_UNKNOWN;
    const std::string s = n.trimmed().toUpper().toStdString();
    if (!s.empty() && !rv::data::KeyCode_Parse("KEY_CODE_ANSI_" + s, &c)) rv::data::KeyCode_Parse("KEY_CODE_" + s, &c);
    return c;
}

rv::data::KeyCode fromQt(int key, Qt::KeyboardModifiers mods)
{
    if (mods & ~(Qt::KeypadModifier | Qt::ShiftModifier)) return rv::data::KEY_CODE_UNKNOWN;
    const QString pad = mods & Qt::KeypadModifier ? "KEYPAD_" : "";
    if (key >= Qt::Key_0 && key <= Qt::Key_9) return code(pad + QChar(key));
    if (mods & Qt::ShiftModifier) return rv::data::KEY_CODE_UNKNOWN;
    if (key >= Qt::Key_A && key <= Qt::Key_Z) return code(QChar(key));
    if (key >= Qt::Key_F1 && key <= Qt::Key_F20) return code("F" + QString::number(key - Qt::Key_F1 + 1));
    static const QHash<int, const char *> other = {
        {Qt::Key_Equal, "EQUAL"}, {Qt::Key_Minus, "MINUS"}, {Qt::Key_BracketLeft, "LEFT_BRACKET"}, {Qt::Key_BracketRight, "RIGHT_BRACKET"},
        {Qt::Key_Apostrophe, "QUOTE"}, {Qt::Key_Semicolon, "SEMICOLON"}, {Qt::Key_Backslash, "BACKSLASH"}, {Qt::Key_Comma, "COMMA"},
        {Qt::Key_Slash, "SLASH"}, {Qt::Key_Period, "PERIOD"}, {Qt::Key_Home, "HOME"}, {Qt::Key_End, "END"}};
    return code(QString::fromLatin1(other.value(key)));
}

} // namespace hotkey

KeyMap *KeyMap::instance()
{
    static KeyMap *s = new KeyMap;
    return s;
}

KeyMap::KeyMap(QObject *parent) : QObject(parent)
{
    ctl::load("KeyMappings", m_doc);
    connect(qApp, &QGuiApplication::focusWindowChanged, this, &KeyMap::mainFocusedChanged);
    m_numberTimer.setSingleShot(true);
    m_numberTimer.setInterval(2000);
    connect(&m_numberTimer, &QTimer::timeout, this, [this] { setNumber({}); });
}

bool KeyMap::mainFocused() const
{
    const QWindow *w = QGuiApplication::focusWindow();
    return !w || w == m_window;
}

QObject *KeyMap::focusWindow() const { return QGuiApplication::focusWindow(); }

bool KeyMap::asking() const
{
    const auto *w = qobject_cast<QQuickWindow *>(m_window);
    if (!w) return false;
    for (const QQuickItem *layer : w->contentItem()->parentItem() ? w->contentItem()->parentItem()->childItems() : w->contentItem()->childItems()) {
        if (!layer->inherits("QQuickOverlay")) continue;
        for (const QQuickItem *i : layer->childItems())
            if (i->isVisible() && i->parent() && i->parent()->inherits("QQuickPopup") && i->parent()->property("modal").toBool()) return true;
    }
    return false;
}

bool KeyMap::closeFocused()
{
    if (mainFocused()) return false;
    if (!outputFocused()) QGuiApplication::focusWindow()->close();
    return true;
}

bool KeyMap::outputFocused() const
{
    const QWindow *w = QGuiApplication::focusWindow();
    return w && m_outputs.contains(w);
}

// Digits, then Enter: go to that slide (SPEC §5.1).
void KeyMap::setNumber(const QString &n)
{
    if (n.isEmpty()) m_numberTimer.stop();
    else m_numberTimer.start();
    if (n == m_number) return;
    // keys that are shortcuts (arrows, Space, menu commands) never reach the window: watch for them while a number is pending
    if (m_number.isEmpty()) qApp->installEventFilter(this);
    else if (n.isEmpty()) qApp->removeEventFilter(this);
    m_number = n;
    emit numberChanged();
}

int KeyMap::takeNumber()
{
    if (m_number.isEmpty()) return -1;
    const int n = m_number.toInt();   // 0 when it does not fit
    setNumber({});
    return n;
}

// The original keeps one list per platform; Linux uses the Windows one.
google::protobuf::RepeatedPtrField<KeyMapping> *KeyMap::list()
{
#ifdef Q_OS_MACOS
    return m_doc.mutable_macos_keymappings();
#else
    return m_doc.mutable_windows_keymappings();
#endif
}

static KeyMapping::CollectionElementTypeKey *target(KeyMapping &m, const QString &kind)
{
    if (kind == "clearGroup") return m.mutable_clear_group_identifier();
    if (kind == "macro") return m.mutable_macro_identifier();
    if (kind == "prop") return m.mutable_prop_identifier();
    if (kind == "timer") return m.mutable_timer_identifier();
    if (kind == "group") return m.mutable_group_identifier();
    if (kind == "cue") return m.mutable_cue_identifier();
    return nullptr;
}

static QString kindOf(const KeyMapping &m)
{
    switch (m.TargetIdentifier_case()) {
    case KeyMapping::kMenuItem: return m.menu_item().starts_with("@look/") ? "look" : m.menu_item().starts_with("@stageLayout/") ? "stageLayout" : "menu";
    case KeyMapping::kClearGroupIdentifier: return "clearGroup";
    case KeyMapping::kMacroIdentifier: return "macro";
    case KeyMapping::kPropIdentifier: return "prop";
    case KeyMapping::kTimerIdentifier: return "timer";
    case KeyMapping::kGroupIdentifier: return "group";
    case KeyMapping::kCueIdentifier: return "cue";
    default: return {};
    }
}

static QString idOf(const KeyMapping &m)
{
    const QString k = kindOf(m);
    if (k == "menu") return QString::fromStdString(m.menu_item());
    if (k == "look" || k == "stageLayout") return QString::fromStdString(m.menu_item()).section('/', 1, 1).toUpper();
    KeyMapping copy = m;
    auto *t = target(copy, k);
    return t ? pro::uuid(t->parameter_uuid()) : QString();
}

// "Control" of a portable sequence is Command on a Mac.
static const std::pair<Qt::KeyboardModifier, Keyboard::ModifierFlags> kMods[] = {
#ifdef Q_OS_MACOS
    {Qt::ControlModifier, Keyboard::MODIFIERFLAGS_COMMAND_KEY}, {Qt::MetaModifier, Keyboard::MODIFIERFLAGS_CONTROL_KEY},
#else
    {Qt::ControlModifier, Keyboard::MODIFIERFLAGS_CONTROL_KEY}, {Qt::MetaModifier, Keyboard::MODIFIERFLAGS_COMMAND_KEY},
#endif
    {Qt::ShiftModifier, Keyboard::MODIFIERFLAGS_SHIFT_KEY}, {Qt::AltModifier, Keyboard::MODIFIERFLAGS_OPTION_KEY}};

static QKeySequence toSequence(const Keyboard &k)
{
    const QKeySequence key(QString::fromStdString(k.key_equivalent()), QKeySequence::PortableText);
    if (key.isEmpty()) return {};
    Qt::KeyboardModifiers mods;
    for (int f : k.key_equivalent_modifier_flags()) for (const auto &[q, p] : kMods) if (f == p) mods |= q;
    return QKeySequence(QKeyCombination(mods, key[0].key()));
}

KeyMapping *KeyMap::find(const QString &kind, const QString &id)
{
    for (auto &m : *list()) if (kindOf(m) == kind && idOf(m) == (kind == "menu" ? id : id.toUpper())) return &m;
    return nullptr;
}

QVariant KeyMap::sequence(const QString &kind, const QString &id) const
{
    const auto *m = const_cast<KeyMap *>(this)->find(kind, id);
    return m ? QVariant(toSequence(m->keyboard()).toString(QKeySequence::PortableText)) : QVariant();
}

void KeyMap::assign(const QString &kind, const QString &id, const QString &name, const QString &sequence)
{
    auto *m = find(kind, id);
    if (!m) {
        m = list()->Add();
        if (kind == "menu") m->set_menu_item(id.toStdString());
        else if (kind == "look" || kind == "stageLayout") m->set_menu_item(('@' + kind + '/' + id.toUpper() + '/' + name).toStdString());
        else if (auto *t = target(*m, kind)) { t->mutable_parameter_uuid()->set_string(id.toUpper().toStdString()); t->set_parameter_name(name.toStdString()); }
        else { list()->RemoveLast(); return; }
    }
    const QKeySequence s(sequence, QKeySequence::PortableText);
    auto *k = m->mutable_keyboard();
    k->Clear();
    if (!s.isEmpty()) {
        k->set_key_equivalent(QKeySequence(s[0].key()).toString(QKeySequence::PortableText).toLower().toStdString());
        for (const auto &[q, p] : kMods) if (s[0].keyboardModifiers() & q) k->add_key_equivalent_modifier_flags(p);
    }
    save();
}

void KeyMap::reset(const QString &kind, const QString &id)
{
    for (int i = 0; i < list()->size(); ++i)
        if (&list()->Get(i) == find(kind, id)) { list()->DeleteSubrange(i, 1); save(); return; }
}

void KeyMap::resetAll() { list()->Clear(); save(); }

void KeyMap::save()
{
    ctl::save("KeyMappings", m_doc);
    ++m_rev;
    emit changed();
}

QVariantList KeyMap::targets() const
{
    QVariantList out;
    auto add = [&](const QString &kind, const QString &prefix, const QVariantList &items) {
        for (const auto &v : items)
            if (const QVariantMap m = v.toMap(); !m["uuid"].toString().isEmpty()) out << QVariantMap{{"kind", kind}, {"id", m["uuid"]}, {"name", prefix + " ▸ " + m["name"].toString()}};
        // what is gone since it got its key
        for (KeyMapping &k : *const_cast<KeyMap *>(this)->list()) {
            const QString id = idOf(k);
            if (kindOf(k) != kind || std::any_of(out.cbegin(), out.cend(), [&](const QVariant &o) { return o.toMap()["kind"] == kind && o.toMap()["id"].toString().toUpper() == id; })) continue;
            const auto *t = target(k, kind);
            const QString name = QString::fromStdString(t ? t->parameter_name() : k.menu_item());
            out << QVariantMap{{"kind", kind}, {"id", id}, {"name", prefix + " ▸ " + (t ? name : name.section('/', 2))}, {"missing", true}};
        }
    };
    add("clearGroup", tr("Clear Group"), ClearGroups::instance()->list());
    add("macro", tr("Macro"), Macros::instance()->allMacros());
    add("prop", tr("Prop"), Props::instance()->allProps());
    add("timer", tr("Timer"), Timers::instance()->list());
    add("group", tr("Group"), Prefs::instance()->groups());
    add("look", tr("Look"), Screens::instance()->looks());
    QVariantList stage;
    for (const auto &s : Screens::instance()->screensOfType("stage", false))   // also those turned off
        for (const auto &l : StageLayouts::instance()->layouts())
            stage << QVariantMap{{"uuid", s.toMap()["uuid"].toString() + '.' + l.toMap()["uuid"].toString()}, {"name", s.toMap()["name"].toString() + " ▸ " + l.toMap()["name"].toString()}};
    add("stageLayout", tr("Stage Layout"), stage);
    return out;
}

QString KeyMap::sequenceOf(int key, int modifiers)
{
    if (key == Qt::Key_Control || key == Qt::Key_Shift || key == Qt::Key_Alt || key == Qt::Key_Meta || key == Qt::Key_AltGr || key == Qt::Key_unknown || !key) return {};
    if (key == Qt::Key_Backtab) key = Qt::Key_Tab;
    return QKeySequence(QKeyCombination(Qt::KeyboardModifiers(modifiers) & ~(Qt::KeypadModifier | Qt::GroupSwitchModifier), Qt::Key(key))).toString(QKeySequence::PortableText);
}

// ---------------------------------------------------------------- runtime

void KeyMap::attach(QQuickWindow *w)
{
    if (m_window) m_window->removeEventFilter(this);
    m_window = w;
    emit mainFocusedChanged();
    if (w) w->installEventFilter(this);
}

void KeyMap::attachOutput(QQuickWindow *w)
{
    if (!w) return;
    m_outputs.removeAll(nullptr);
    m_outputs << w;
    w->installEventFilter(this);
    emit mainFocusedChanged();
}

bool KeyMap::eventFilter(QObject *o, QEvent *e)
{
    if (e->type() == QEvent::ShortcutOverride && !m_number.isEmpty()) {
        const int key = static_cast<QKeyEvent *>(e)->key();
        if ((key < Qt::Key_0 || key > Qt::Key_9) && key != Qt::Key_Return && key != Qt::Key_Enter && !sequenceOf(key, 0).isEmpty()) setNumber({});
        return false;
    }
    if (o == m_window && e->type() == QEvent::MouseButtonPress) emit pressed(static_cast<QMouseEvent *>(e)->scenePosition());
    if ((o != m_window && !m_outputs.contains(o)) || (e->type() != QEvent::KeyPress && e->type() != QEvent::KeyRelease)) return false;
    auto *k = static_cast<QKeyEvent *>(e);
    if (k->isAutoRepeat()) return false;
    const bool press = e->type() == QEvent::KeyPress;
    if (k->key() == Qt::Key_AsciiTilde || k->key() == Qt::Key_QuoteLeft || (!press && m_peek)) {
        if (const bool on = press && m_hotKeys; on != m_peek) { m_peek = on; emit peekChanged(); }
        return false;
    }
    if (!press) return false;
    if (o != m_window && m_window) {   // first what is a shortcut on the main window, as there
        QVariant taken;
        QMetaObject::invokeMethod(m_window, "outputKey", Q_RETURN_ARG(QVariant, taken), Q_ARG(QVariant, sequenceOf(k->key(), k->modifiers())));
        if (taken.toBool()) { setNumber({}); return true; }
    }
    if (o == m_window && asking()) return false;
    const QString typed = m_number;
    if (handle(k->key(), k->modifiers())) { if (!typed.isEmpty() && m_number == typed) setNumber({}); return true; }   // a hot key: not part of a number
    const bool digit = k->key() >= Qt::Key_0 && k->key() <= Qt::Key_9 && !(k->modifiers() & ~(Qt::KeypadModifier | Qt::ShiftModifier));   // Shift: French keyboards
    if (digit && m_hotKeys && m_commands) { setNumber(m_number + QChar(k->key())); return true; }
    if (!sequenceOf(k->key(), 0).isEmpty()) setNumber({});
    return false;
}

bool KeyMap::trigger(const QString &kind, const QString &id)
{
    if (kind == "clearGroup") ClearGroups::instance()->trigger(id);
    else if (kind == "macro") Macros::instance()->trigger(id);
    else if (kind == "prop") Props::instance()->toggle(id);
    else if (kind == "timer") Timers::instance()->toggle(id);
    else if (kind == "look" || kind == "stageLayout") {
        const QVariantList all = targets();
        if (std::none_of(all.cbegin(), all.cend(), [&](const QVariant &v) { const QVariantMap m = v.toMap(); return m["kind"] == kind && m["id"] == id && !m["missing"].toBool(); })) return false;
        if (kind == "look") Screens::instance()->makeLookLive(id);
        else Screens::instance()->setStageLayout(id.section('.', 0, 0), id.section('.', 1));
    }
    else return false;
    return true;
}

bool KeyMap::handle(int key, Qt::KeyboardModifiers mods)
{
    if (!m_commands) return false;
    const QString seq = sequenceOf(key, mods);
    if (seq.isEmpty()) return false;
    const bool plain = !(mods & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier));
    auto *app = AppController::instance();
    const auto *doc = DocStore::instance()->get(app->selectedPath());
    const auto rows = doc ? pro::slidesInOrder(*doc, app->arrangementOf(app->selectedPath())) : QVector<pro::SlideRef>();
    // slide = the cue itself, or the first slide of a group
    auto fire = [&](auto match) {
        for (int i = 0; i < rows.size(); ++i) if (match(rows[i])) { app->trigger(app->selectedPath(), rows[i].cueIndex, i); return true; }
        return false;
    };
    if (!plain || m_hotKeys)
        for (const auto &m : *list()) {
            if (toSequence(m.keyboard()).toString(QKeySequence::PortableText) != seq) continue;
            const QString kind = kindOf(m), id = idOf(m);
            if (trigger(kind, id)) return true;
            if (kind == "cue" && fire([&](const pro::SlideRef &r) { return pro::uuid(doc->cues(r.cueIndex).uuid()) == id; })) return true;
            if (kind == "group") for (const auto &g : Prefs::instance()->groups())
                if (g.toMap()["uuid"].toString() == id && fire([&](const pro::SlideRef &r) { return r.groupName.compare(g.toMap()["name"].toString(), Qt::CaseInsensitive) == 0; })) return true;
        }
    const auto code = m_hotKeys ? hotkey::fromQt(key, mods) : rv::data::KEY_CODE_UNKNOWN;
    if (code == rv::data::KEY_CODE_UNKNOWN) return false;
    if (fire([&](const pro::SlideRef &r) { return doc->cues(r.cueIndex).hot_key().code() == code; })) return true;
    if (fire([&](const pro::SlideRef &r) { return Prefs::instance()->groupHotKey(*doc, r.groupName) == code; })) return true;
    for (const auto &p : app->playlists()) if (p.toMap()["hotKey"].toString() == hotkey::name(code)) { app->setCurrentPlaylist(p.toMap()["uuid"].toString()); return true; }
    return false;
}
