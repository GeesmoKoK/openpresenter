#include "messages.h"
#include "ctlconfig.h"
#include "docstore.h"
#include "prodoc.h"
#include "rtf.h"
#include "timers.h"
#include "transitions.h"
#include "template.pb.h"
#include "themes.h"
#include <QDirIterator>
#include <QRegularExpression>
#include <QSettings>
#include <QTimer>

using rv::data::Message;

namespace msgtext {

QString tokenName(const Message::Token &t)
{
    if (t.has_text()) return QString::fromStdString(t.text().name());
    if (t.has_timer()) return QString::fromStdString(t.timer().name());
    return QStringLiteral("Clock");
}

const Message::TokenValue *valueFor(const Message &m, const Message::Token &t, const Values *ov)
{
    const QString id = pro::uuid(t.uuid()), name = tokenName(t);
    for (const Values *vs : {ov, &m.token_values()}) {
        if (!vs) continue;
        for (const auto &v : *vs) if (!id.isEmpty() && pro::uuid(v.token_id()) == id) return &v;
        for (const auto &v : *vs) if (QString::fromStdString(v.token_name()) == name) return &v;
    }
    return nullptr;
}

QString substitute(const Message &m, const Values *ov, const Dynamic &dyn)
{
    QString s = QString::fromStdString(m.message_text());
    for (const auto &t : m.tokens()) {
        const auto *v = valueFor(m, t, ov);
        QString val = t.has_text() ? (v ? QString::fromStdString(v->text().value()) : QString()) : (dyn ? dyn(t, v) : QString());
        s.replace('{' + tokenName(t) + '}', val);
    }
    return s;
}

void syncTokens(Message &m, const std::function<QString(const QString &)> &timerUuid)
{
    static const QRegularExpression re("\\{([^{}]+)\\}");
    QStringList names;
    for (auto it = re.globalMatch(QString::fromStdString(m.message_text())); it.hasNext();) {
        QString n = it.next().captured(1);
        if (!names.contains(n)) names << n;
    }
    google::protobuf::RepeatedPtrField<Message::Token> kept;
    for (const QString &n : names) {
        bool found = false;
        for (const auto &t : m.tokens()) if (tokenName(t) == n) { *kept.Add() = t; found = true; break; }
        if (found) continue;
        auto *t = kept.Add();
        pro::newUuid(t->mutable_uuid());
        QString tu = timerUuid ? timerUuid(n) : QString();
        if (n.compare("Clock", Qt::CaseInsensitive) == 0) t->mutable_clock();
        else if (!tu.isEmpty()) { t->mutable_timer()->set_name(n.toStdString()); t->mutable_timer()->mutable_timer_uuid()->set_string(tu.toStdString()); }
        else t->mutable_text()->set_name(n.toStdString());
    }
    m.mutable_tokens()->Swap(&kept);
}

rv::data::Slide buildSlide(const QString &text, const rv::data::Slide *theme)
{
    if (theme) {
        rv::data::Slide s = *theme;
        bool placed = false;
        for (auto &e : *s.mutable_elements())
            if (e.element().has_text()) {
                auto *t = e.mutable_element()->mutable_text();
                const QByteArray words = QByteArray::fromStdString(t->rtf_data());
                if (!placed) t->set_rtf_data(rtf::replaceText(words, text).toStdString());
                else if (rtf::toPlainText(words).trimmed() == QString::fromStdString(e.element().name())) t->set_rtf_data(rtf::replaceText(words, {}).toStdString());   // "Text": still to be filled in
                placed = true;
            }
        return s;
    }
    rv::data::Slide s;
    s.mutable_size()->set_width(1920);
    s.mutable_size()->set_height(1080);
    auto band = pro::defaultTextElement(text, 1920, 1080);
    band.mutable_bounds()->mutable_origin()->set_x(0);
    band.mutable_bounds()->mutable_origin()->set_y(880);
    band.mutable_bounds()->mutable_size()->set_width(1920);
    band.mutable_bounds()->mutable_size()->set_height(200);
    band.mutable_fill()->set_enable(true);
    pro::setColor(band.mutable_fill()->mutable_color(), QColor(0, 0, 0, 170));
    band.mutable_stroke()->set_width(0);
    *s.add_elements()->mutable_element() = band;
    return s;
}

} // namespace msgtext

// Theme ("template") slide from <proRoot>/Themes/<name>[.*]. Its number is a place in the file, which is the order of the
// groups; `index` is the cue, as in Themes.themes.
static bool themeSlide(const rv::data::TemplateIdentification &id, rv::data::Slide &out, int *index = nullptr)
{
    const QString name = QString::fromStdString(id.name());
    if (name.isEmpty()) return false;
    QDirIterator it(QDir(AppController::instance()->proRoot()).filePath("Themes"), QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        if (Themes::nameOf(it.filePath()) != name && it.fileInfo().fileName() != name) continue;
        const auto *doc = DocStore::instance()->get(it.filePath());
        const auto order = doc ? pro::slidesInOrder(*doc) : QVector<pro::SlideRef>();
        if (order.isEmpty()) continue;
        int at = order[std::min<uint32_t>(id.slide_index(), uint32_t(order.size() - 1))].cueIndex;   // from a file: may be any number
        for (int i = 0; i < doc->cues_size() && id.has_slide_uuid(); ++i)
            if (const auto *s = pro::slideOf(doc->cues(i)); s && pro::uuid(s->base_slide().uuid()) == pro::uuid(id.slide_uuid())) { at = i; break; }
        const auto *s = pro::slideOf(doc->cues(at));
        if (!s) continue;
        out = s->base_slide();
        if (index) *index = at;
        return true;
    }
    return false;
}

// How a timer token is drawn: as v (its value now) says, else as the message says
static rv::data::Timer::Format timerFormat(const Message &m, const Message::Token &t, const Message::TokenValue *v)
{
    for (const auto *x : {v, msgtext::valueFor(m, t, nullptr)})
        if (x && x->timer().has_format() && timermath::drawsTime(x->timer().format())) return x->timer().format();
    return timermath::defaultFormat();
}

Messages *Messages::instance()
{
    static Messages *s = new Messages;
    return s;
}

Messages::Messages(QObject *parent) : QObject(parent)
{
    ctl::load("Messages", m_doc);
    m_transition = savedTransition();
    rebuild();
    connect(Timers::instance(), &Timers::tickChanged, this, [this] { refresh(false); });
    connect(Timers::instance(), &Timers::expired, this, &Messages::onTimerExpired);
    connect(AppController::instance(), &AppController::clearRequested, this, [this](const QString &l) { if (l == "all" || l == "messages") clearAll(); });
}

QString Messages::renderPath() const { return ctl::scratchPath("messages"); }

void Messages::setTransitionDuration(double d)
{
    Transitions::setOwnDuration(&m_transition, d);
    saveTransition();
}

QVariantMap Messages::transition() const { return Transitions::toMap(m_transition); }

void Messages::setTransition(const QVariantMap &t)
{
    Transitions::setOwn(&m_transition, t);
    saveTransition();
}

rv::data::Transition Messages::savedTransition()
{
    const QSettings s;
    const QByteArray b = s.value("messages/transitionEffect").toByteArray();
    rv::data::Transition t;
    if (!t.ParseFromArray(b.constData(), int(b.size()))) t.Clear();
    Transitions::upgradeOwn(&t, s.value("messages/transition", 0.5).toDouble());
    return t;
}

void Messages::saveTransition()
{
    QSettings().setValue("messages/transitionEffect", QByteArray::fromStdString(m_transition.SerializeAsString()));
    emit messagesChanged();
}

QStringList Messages::themes() const
{
    QStringList out;
    for (const auto &t : Themes::instance()->themes()) out << t.toMap().value("name").toString();
    return out;
}

rv::data::Message *Messages::mfind(const QString &uuid)
{
    for (auto &m : *m_doc.mutable_messages()) if (pro::uuid(m.uuid()) == uuid.toUpper()) return &m;
    return nullptr;
}

int Messages::indexOf(const QString &uuid) const
{
    for (int i = 0; i < m_doc.messages_size(); ++i) if (pro::uuid(m_doc.messages(i).uuid()) == uuid.toUpper()) return i;
    return -1;
}

QString Messages::resolve(const rv::data::CollectionElementType &id) const
{
    if (indexOf(pro::uuid(id.parameter_uuid())) >= 0) return pro::uuid(id.parameter_uuid());
    for (const auto &m : m_doc.messages()) if (m.title() == id.parameter_name()) return pro::uuid(m.uuid());
    return {};
}

void Messages::changed()
{
    ctl::save("Messages", m_doc);
    rebuild();
    emit messagesChanged();
}

QVariantList Messages::list() const
{
    QVariantList out;
    for (const auto &m : m_doc.messages()) {
        QVariantList tokens;
        for (const auto &t : m.tokens()) {
            const auto *v = msgtext::valueFor(m, t, nullptr);
            QString kind = t.has_text() ? "text" : t.has_timer() ? "timer" : "clock";
            QString val = t.has_text() && v ? QString::fromStdString(v->text().value())
                        : t.has_timer() && v && v->timer().configuration().has_countdown() ? timermath::formatHms(v->timer().configuration().countdown().duration()) : QString();
            tokens << QVariantMap{{"name", msgtext::tokenName(t)}, {"kind", kind}, {"value", val},
                                  {"format", t.has_timer() ? timermath::formatMap(timerFormat(m, t, v)) : QVariantMap()},
                                  {"timerUuid", t.has_timer() ? pro::uuid(t.timer().timer_uuid()) : QString()}};
        }
        out << QVariantMap{{"uuid", pro::uuid(m.uuid())}, {"title", QString::fromStdString(m.title())}, {"text", QString::fromStdString(m.message_text())},
                           {"active", isActive(pro::uuid(m.uuid()))}, {"clearType", int(m.clear_type())}, {"timeToRemove", m.time_to_remove()},
                           {"visibleOnNetwork", m.visible_on_network()}, {"theme", QString::fromStdString(m.template_().name())}, {"tokens", tokens}};
    }
    return out;
}

QVariantList Messages::activeIndices() const
{
    QVariantList out;
    for (int i = 0; i < m_doc.messages_size(); ++i) if (m_active.contains(pro::uuid(m_doc.messages(i).uuid()))) out << i;
    return out;
}

QString Messages::add(const QString &title)
{
    auto *m = m_doc.add_messages();
    pro::newUuid(m->mutable_uuid());
    m->set_title((title.isEmpty() ? tr("Message") : title).toStdString());
    m->set_visible_on_network(true);
    m->set_time_to_remove(10);
    changed();
    return pro::uuid(m->uuid());
}

void Messages::remove(const QString &uuid)
{
    int i = indexOf(uuid);
    if (i < 0) return;
    hide(uuid);
    m_doc.mutable_messages()->DeleteSubrange(i, 1);
    changed();
}

void Messages::rename(const QString &uuid, const QString &title)
{
    if (auto *m = mfind(uuid)) { m->set_title(title.toStdString()); changed(); }
}

void Messages::setText(const QString &uuid, const QString &text)
{
    auto *m = mfind(uuid);
    if (!m || m->message_text() == text.toStdString()) return;
    m->set_message_text(text.toStdString());
    msgtext::syncTokens(*m, [](const QString &n) { return Timers::instance()->uuidByName(n); });
    changed();
}

void Messages::setTokenValue(const QString &uuid, const QString &token, const QString &value)
{
    auto *m = mfind(uuid);
    if (!m) return;
    for (const auto &t : m->tokens()) {
        if (msgtext::tokenName(t) != token) continue;
        auto *v = const_cast<Message::TokenValue *>(msgtext::valueFor(*m, t, nullptr));
        if (!v) { v = m->add_token_values(); *v->mutable_token_id() = t.uuid(); v->set_token_name(token.toStdString()); }
        if (t.has_text()) v->mutable_text()->set_value(value.toStdString());
        else if (t.has_timer()) {
            if (value.trimmed().isEmpty()) { if (v->timer().has_format()) v->mutable_timer()->clear_configuration(); else v->clear_timer(); }
            else {
                auto *c = v->mutable_timer()->mutable_configuration();
                if (auto *timer = Timers::instance()->find(pro::uuid(t.timer().timer_uuid()))) *c = timer->configuration();
                c->mutable_countdown()->set_duration(timermath::parseDuration(value));
            }
        }
        changed();
        return;
    }
}

void Messages::setTokenFormat(const QString &uuid, const QString &token, const QString &unit, int style)
{
    auto *m = mfind(uuid);
    if (!m) return;
    for (const auto &t : m->tokens()) {
        if (!t.has_timer() || msgtext::tokenName(t) != token) continue;
        auto *v = const_cast<Message::TokenValue *>(msgtext::valueFor(*m, t, nullptr));
        auto f = timerFormat(*m, t, v);
        if (!timermath::setFormatUnit(&f, unit, style)) return;
        if (!v) { v = m->add_token_values(); *v->mutable_token_id() = t.uuid(); v->set_token_name(token.toStdString()); }
        *v->mutable_timer()->mutable_format() = f;
        changed();
        return;
    }
}

void Messages::setClearType(const QString &uuid, int type)
{
    if (auto *m = mfind(uuid); m && m->clear_type() != type) { m->set_clear_type(Message::ClearType(type)); armRemoval(*m); changed(); }
}

void Messages::setTimeToRemove(const QString &uuid, double s)
{
    if (auto *m = mfind(uuid); m && m->time_to_remove() != s) { m->set_time_to_remove(s); armRemoval(*m); changed(); }
}

void Messages::setVisibleOnNetwork(const QString &uuid, bool on)
{
    if (auto *m = mfind(uuid)) { m->set_visible_on_network(on); changed(); }
}

void Messages::setTheme(const QString &uuid, const QString &theme, int slideIndex)
{
    auto *m = mfind(uuid);
    if (!m) return;
    if (theme.isEmpty()) m->clear_template_();
    else {
        auto *t = m->mutable_template_();
        t->Clear();
        t->set_name(theme.toStdString());
        for (const QVariant &v : Themes::instance()->themes()) {
            const auto *doc = v.toMap()["name"] == theme ? DocStore::instance()->get(v.toMap()["path"].toString()) : nullptr;
            const auto *s = doc && slideIndex >= 0 && slideIndex < doc->cues_size() ? pro::slideOf(doc->cues(slideIndex)) : nullptr;
            if (!s) continue;
            *t->mutable_slide_uuid() = s->base_slide().uuid();
            const auto order = pro::slidesInOrder(*doc);
            for (int i = 0; i < order.size(); ++i) if (order[i].cueIndex == slideIndex) t->set_slide_index(uint32_t(i));
            break;
        }
    }
    changed();
}

int Messages::themeSlideIndex(const QString &uuid) const
{
    int i = 0;
    rv::data::Slide s;
    if (const auto *m = const_cast<Messages *>(this)->mfind(uuid); m && m->has_template_()) themeSlide(m->template_(), s, &i);
    return i;
}

void Messages::themeRenamed(const QString &was, const QString &now)
{
    bool any = false;
    for (auto &m : *m_doc.mutable_messages())
        if (m.has_template_() && QString::fromStdString(m.template_().name()) == was) { m.mutable_template_()->set_name(now.toStdString()); any = true; }
    if (any) changed();
}

QStringList Messages::tokenSuggestions() const
{
    QStringList out;
    for (const auto &t : Timers::instance()->document().timers()) out << QString::fromStdString(t.name());
    out << "Clock";
    return out;
}

QString Messages::textFor(const Message &m) const
{
    auto it = m_active.constFind(pro::uuid(m.uuid()));
    const msgtext::Values *ov = it != m_active.cend() ? &*it : nullptr;
    return msgtext::substitute(m, ov, [&m](const Message::Token &t, const Message::TokenValue *v) -> QString {
        if (t.has_clock()) return v && v->has_clock() ? timermath::clock(QDateTime::currentDateTime(), v->clock().format()) : Timers::instance()->clockText();
        QString id = pro::uuid(t.timer().timer_uuid());
        if (!Timers::instance()->find(id)) id = Timers::instance()->uuidByName(QString::fromStdString(t.timer().name()));
        return Timers::instance()->text(id, timerFormat(m, t, v));
    });
}

QString Messages::preview(const QString &uuid) const
{
    int i = indexOf(uuid);
    return i < 0 ? QString() : textFor(m_doc.messages(i));
}

void Messages::rebuild()
{
    rv::data::Presentation p = pro::newPresentation("Messages");
    for (int i = 0; i < m_doc.messages_size(); ++i) pro::addTextSlide(p, QString());
    DocStore::instance()->adopt(renderPath(), p);
    m_rendered.clear();
    refresh(true);
}

void Messages::refresh(bool force)
{
    auto *store = DocStore::instance();
    auto *p = store->get(renderPath());
    if (!p || m_active.isEmpty()) return;
    bool any = false;
    for (int i = 0; i < m_doc.messages_size() && i < p->cues_size(); ++i) {
        const auto &m = m_doc.messages(i);
        const QString id = pro::uuid(m.uuid());
        if (!m_active.contains(id)) continue;
        QString text = textFor(m);
        if (!force && m_rendered.value(id) == text) continue;
        m_rendered[id] = text;
        rv::data::Slide theme;
        bool hasTheme = themeSlide(m.template_(), theme);
        if (auto *ps = pro::mutableSlideOf(p->mutable_cues(i))) *ps->mutable_base_slide() = msgtext::buildSlide(text, hasTheme ? &theme : nullptr);
        any = true;
    }
    if (any) store->touch(renderPath());
}

// On air: from now on by its own "Clear"; an earlier timer does nothing.
void Messages::armRemoval(const Message &m)
{
    const QString id = pro::uuid(m.uuid());
    if (!m_active.contains(id)) return;
    const int gen = ++m_gen[id];
    if (m.clear_type() == Message::CLEAR_TYPE_AFTER_TIME)
        QTimer::singleShot(int(m.time_to_remove() * 1000), this, [this, id, gen] { if (m_gen.value(id) == gen) hide(id); });
}

void Messages::show(const QString &uuid) { show(uuid, {}); }

void Messages::show(const QString &uuid, const msgtext::Values &overrides)
{
    auto *m = mfind(uuid);
    if (!m) return;
    const QString id = uuid.toUpper();
    m_active[id] = overrides;
    emit shown(id, QString::fromStdString(m->title()));
    // timer tokens: apply the token's configuration and (re)start, or just start the timer
    auto *timers = Timers::instance();
    for (const auto &t : m->tokens()) {
        if (!t.has_timer()) continue;
        QString tid = pro::uuid(t.timer().timer_uuid());
        if (!timers->find(tid)) tid = timers->uuidByName(QString::fromStdString(t.timer().name()));
        const auto *v = msgtext::valueFor(*m, t, &overrides);
        if (v && v->has_timer() && v->timer().has_configuration()) { timers->setConfiguration(tid, v->timer().configuration()); timers->resetAndStart(tid); }
        else if (!timers->isRunning(tid)) timers->start(tid);
    }
    armRemoval(*m);
    m_rendered.remove(id);
    refresh(true);
    emit activeChanged();
    emit messagesChanged();
}

void Messages::onTimerExpired(const QString &timer)
{
    Q_UNUSED(timer)
    for (const auto &m : m_doc.messages()) {
        const QString id = pro::uuid(m.uuid());
        if (!m_active.contains(id) || m.clear_type() != Message::CLEAR_TYPE_AFTER_TIMERS) continue;
        bool all = true, anyTimer = false;
        for (const auto &t : m.tokens())
            if (t.has_timer()) {
                anyTimer = true;
                QString tid = pro::uuid(t.timer().timer_uuid());
                if (!Timers::instance()->find(tid)) tid = Timers::instance()->uuidByName(QString::fromStdString(t.timer().name()));
                all = all && Timers::instance()->isExpired(tid);
            }
        if (anyTimer && all) QTimer::singleShot(0, this, [this, id] { hide(id); });
    }
}

void Messages::hide(const QString &uuid)
{
    if (!m_active.remove(uuid.toUpper())) return;
    ++m_gen[uuid.toUpper()];
    emit activeChanged();
    emit messagesChanged();
}

void Messages::clearAll()
{
    if (m_active.isEmpty()) return;
    m_active.clear();
    emit activeChanged();
    emit messagesChanged();
}
