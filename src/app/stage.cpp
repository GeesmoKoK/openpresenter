#include "stage.h"
#include "actions.h"
#include "timeline.h"
#include "capture.h"
#include "appcontroller.h"
#include "docstore.h"
#include "editorops.h"
#include "mediaengine.h"
#include "rtf.h"
#include "themedoc.h"
#include "renderer.h"
#include "screens.h"
#include "timers.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QSettings>
#include <QPainter>
#include <QTextCursor>
#include <QTextDocument>
#include <QTime>
#include <QRegularExpression>

using namespace rv::data;
using DL = Slide::Element::DataLink;

static void setRect(Graphics::Rect *r, double x, double y, double w, double h)
{
    r->mutable_origin()->set_x(x); r->mutable_origin()->set_y(y);
    r->mutable_size()->set_width(w); r->mutable_size()->set_height(h);
}

// Applies a style change to every run/block of an element's RTF.
static void styleText(Graphics::Element *e, const std::function<void(QTextCharFormat &, QTextBlockFormat &)> &fn)
{
    QTextDocument d;
    rtf::toDocument(QByteArray::fromStdString(e->text().rtf_data()), &d);
    QTextCursor c(&d);
    c.select(QTextCursor::Document);
    QTextCharFormat cf; QTextBlockFormat bf = c.blockFormat();
    fn(cf, bf);
    c.mergeCharFormat(cf);
    c.setBlockFormat(bf);
    e->mutable_text()->set_rtf_data(rtf::fromDocument(&d).toStdString());
}
static QTextCharFormat firstFormat(const Graphics::Element &e)
{
    QTextDocument d;
    rtf::toDocument(QByteArray::fromStdString(e.text().rtf_data()), &d);
    QTextCursor c(&d);
    c.movePosition(QTextCursor::End);
    return c.charFormat();
}

static const struct { const char *kind, *label; } kKinds[] = {
    {"currentSlide", "Current Slide"}, {"nextSlide", "Next Slide"},
    {"currentText", "Current Slide Text"}, {"nextText", "Next Slide Text"},
    {"currentNotes", "Current Slide Notes"}, {"nextNotes", "Next Slide Notes"},
    {"clock", "System Clock"}, {"timer", "Timer"}, {"stageMessage", "Stage Message"},
    {"videoCountdown", "Video Countdown"}, {"audioCountdown", "Audio Countdown"},
    {"groupName", "Group Name"}, {"nextGroupName", "Next Group Name"}, {"groupColor", "Group Color"},
    {"slideLabel", "Slide Label"}, {"slideCount", "Slide Count"}, {"presentation", "Presentation Name"},
    {"playlistItem", "Playlist Item"}, {"nextPlaylistItem", "Next Playlist Item"}, {"playlistHeader", "Playlist Header"}, {"nextPlaylistHeader", "Next Playlist Header"}, {"arrangement", "Group / Arrangement Strip"},
    {"ccli", "CCLI"}, {"chordChart", "Chord Chart"}, {"autoAdvance", "Auto Advance Time Remaining"},
    {"captureStatus", "Capture Status"}, {"captureColor", "Capture Status Color"}, {"playbackMarker", "Next Playback Marker"}, {"timecode", "Timecode"}, {"screen", "Screen Preview"},
    {"presentationNotes", "Presentation Notes"}, {"elementText", "Text of Another Object"}, {"fileFeed", "Text File"},
    {"text", "Text"}, {"shape", "Shape"},
};

// The original has no "3 / 7": there 0 is the number alone. Here 0 has always been drawn as "3 / 7", so the number alone has its own value.
static constexpr int kCountNumberOnly = 100;

static Slide::Element makeObject(const QString &kind, QRectF r, double fontSize = 60, QColor color = Qt::white)
{
    Slide::Element se;
    QString label = kind;
    for (const auto &k : kKinds) if (kind == k.kind) label = QString::fromUtf8(k.label);
    auto e = pro::defaultTextElement(kind == "shape" ? QString() : (kind == "text" ? QObject::tr("Text") : label));
    e.set_name(label.toStdString());
    setRect(e.mutable_bounds(), r.x(), r.y(), r.width(), r.height());
    e.mutable_stroke()->set_enable(false);
    if (kind == "shape") { e.clear_text(); e.mutable_fill()->set_enable(true); pro::setColor(e.mutable_fill()->mutable_color(), QColor("#303035")); }
    else styleText(&e, [&](QTextCharFormat &cf, QTextBlockFormat &) { cf.setFontPointSize(fontSize); cf.setForeground(color); });
    *se.mutable_element() = e;
    StageLayouts::link(&se, kind);
    if (QStringList{"groupColor", "captureColor", "arrangement", "screen"}.contains(kind)) se.mutable_element()->clear_text();
    if (kind == "groupColor") se.mutable_element()->mutable_fill()->set_enable(true);
    return se;
}

void StageLayouts::link(Slide::Element *se, const QString &kind)
{
    for (int i = se->data_links_size() - 1; i >= 0; --i)
        if (!se->data_links(i).has_visibility_link()) se->mutable_data_links()->DeleteSubrange(i, 1);
    auto *dl = se->mutable_data_links()->Add();
    if (kind == "currentSlide" || kind == "nextSlide") dl->mutable_slide_image()->set_source_slide(kind == "nextSlide" ? DL::SLIDE_SOURCE_TYPE_NEXT_SLIDE : DL::SLIDE_SOURCE_TYPE_CURRENT_SLIDE);
    else if (QStringList{"currentText", "nextText", "currentNotes", "nextNotes"}.contains(kind)) {
        auto *t = dl->mutable_slide_text();
        t->set_source_slide(kind.startsWith("next") ? DL::SLIDE_SOURCE_TYPE_NEXT_SLIDE : DL::SLIDE_SOURCE_TYPE_CURRENT_SLIDE);
        t->set_source_option(kind.endsWith("Notes") ? DL::SlideText::TEXT_SOURCE_OPTION_NOTES : DL::SlideText::TEXT_SOURCE_OPTION_TEXT);
    }
    else if (kind == "clock") dl->mutable_clock_text();
    else if (kind == "timer") dl->mutable_timer_text();
    else if (kind == "stageMessage") { dl->mutable_stage_message()->set_should_flash(true); pro::setColor(dl->mutable_stage_message()->mutable_flash_color(), QColor("#B00020")); }
    else if (kind == "videoCountdown") dl->mutable_video_countdown();
    else if (kind == "audioCountdown") dl->mutable_audio_countdown();
    else if (kind == "groupName") dl->mutable_group_name()->set_groupsource(DL::GROUP_SOURCE_TYPE_CURRENT_SLIDE);
    else if (kind == "nextGroupName") dl->mutable_group_name()->set_groupsource(DL::GROUP_SOURCE_TYPE_NEXT_GROUP);
    else if (kind == "groupColor") dl->mutable_group_color();
    else if (kind == "slideLabel") dl->mutable_slide_label_text();
    else if (kind == "slideCount") dl->mutable_slide_count();
    else if (kind == "presentation") dl->mutable_presentation();
    else if (kind == "playlistItem") dl->mutable_playlist_item();
    else if (kind == "nextPlaylistItem") dl->mutable_playlist_item()->set_playlistitemsource(DL::PlaylistItem::PLAYLIST_ITEM_SOURCE_TYPE_NEXT);
    else if (kind == "playlistHeader") dl->mutable_playlist_item()->set_playlistitemsource(DL::PlaylistItem::PLAYLIST_ITEM_SOURCE_TYPE_CURRENT_HEADER);
    else if (kind == "nextPlaylistHeader") dl->mutable_playlist_item()->set_playlistitemsource(DL::PlaylistItem::PLAYLIST_ITEM_SOURCE_TYPE_NEXT_HEADER);
    else if (kind == "arrangement") dl->mutable_key_value_text()->set_key("@arrangement");
    else if (kind == "ccli") dl->mutable_ccli_text();
    else if (kind == "chordChart") dl->mutable_chord_chart();
    else if (kind == "autoAdvance") dl->mutable_auto_advance_time_remaining();
    else if (kind == "captureStatus") dl->mutable_capture_status_text();
    else if (kind == "captureColor") dl->mutable_capture_status_color();
    else if (kind == "playbackMarker") {
        dl->mutable_playback_marker_text()->mutable_identifier()->set_type(DL::PlaybackMarkerIdentifier::PLAYBACK_MARKER_IDENTIFIER_NEXT);
        dl->mutable_playback_marker_text()->mutable_name();
        dl->mutable_playback_marker_text()->set_should_use_marker_color(true);
    }
    else if (kind == "timecode") dl->mutable_timecode_text();
    else if (kind == "screen") dl->mutable_output_screen();
    else if (kind == "presentationNotes") dl->mutable_presentation_notes();
    else if (kind == "elementText") dl->mutable_alternate_text();
    else if (kind == "fileFeed") dl->mutable_file_feed();
    else se->mutable_data_links()->RemoveLast();
}

QString StageLayouts::kindOf(const Slide::Element &e)
{
    for (const auto &dl : e.data_links()) {
        switch (dl.PropertyType_case()) {
        case DL::kSlideImage: return dl.slide_image().source_slide() == DL::SLIDE_SOURCE_TYPE_NEXT_SLIDE ? "nextSlide" : "currentSlide";
        case DL::kSlideText: {
            const bool next = dl.slide_text().source_slide() == DL::SLIDE_SOURCE_TYPE_NEXT_SLIDE;
            const bool notes = dl.slide_text().source_option() == DL::SlideText::TEXT_SOURCE_OPTION_NOTES;
            return QString(next ? "next" : "current") + (notes ? "Notes" : "Text");
        }
        case DL::kClockText: return "clock";
        case DL::kTimerText: return "timer";
        case DL::kStageMessage: return "stageMessage";
        case DL::kVideoCountdown: return "videoCountdown";
        case DL::kAudioCountdown: return "audioCountdown";
        case DL::kGroupName: return dl.group_name().groupsource() == DL::GROUP_SOURCE_TYPE_CURRENT_SLIDE ? "groupName" : "nextGroupName";
        case DL::kGroupColor: return "groupColor";
        case DL::kSlideLabelText: return "slideLabel";
        case DL::kSlideCount: return "slideCount";
        case DL::kPresentation: return "presentation";
        case DL::kPlaylistItem:
            if (dl.playlist_item().playlistitemsource() == DL::PlaylistItem::PLAYLIST_ITEM_SOURCE_TYPE_CURRENT_HEADER) return "playlistHeader";
            if (dl.playlist_item().playlistitemsource() == DL::PlaylistItem::PLAYLIST_ITEM_SOURCE_TYPE_NEXT_HEADER) return "nextPlaylistHeader";
            return dl.playlist_item().playlistitemsource() == DL::PlaylistItem::PLAYLIST_ITEM_SOURCE_TYPE_NEXT ? "nextPlaylistItem" : "playlistItem";
        case DL::kKeyValueText: return dl.key_value_text().key() == "@arrangement" ? "arrangement" : "keyValue";
        case DL::kCcliText: return "ccli";
        case DL::kChordChart: case DL::kChordProChart: return "chordChart";
        case DL::kAutoAdvanceTimeRemaining: return "autoAdvance";
        case DL::kCaptureStatusText: return "captureStatus";
        case DL::kCaptureStatusColor: return "captureColor";
        case DL::kPlaybackMarkerText: return "playbackMarker";
        case DL::kTimecodeText: return "timecode";
        case DL::kOutputScreen: return "screen";
        case DL::kPresentationNotes: return "presentationNotes";
        case DL::kAlternateText: return "elementText";
        case DL::kFileFeed: return "fileFeed";
        default: break;
        }
    }
    return e.element().has_text() ? "text" : "shape";
}

// ---------------------------------------------------------------- document

StageLayouts *StageLayouts::instance()
{
    static StageLayouts *s = new StageLayouts;
    return s;
}

StageLayouts::StageLayouts(QObject *parent) : QObject(parent) { reload(); }

void StageLayouts::reload()
{
    m_doc.Clear();
    QFile f(QDir(Screens::configDir()).filePath("Stage"));
    if (f.open(QIODevice::ReadOnly)) {
        const QByteArray b = f.readAll();
        if (!m_doc.ParseFromArray(b.constData(), int(b.size()))) { // keep the unreadable file, defaults would overwrite it
            m_doc.Clear();
            QFile::copy(f.fileName(), f.fileName() + QDateTime::currentDateTime().toString(".'damaged'-yyyyMMdd-HHmmss"));
        }
    }
    if (m_doc.layouts_size() == 0) {
        for (const auto &p : presets()) {
            const QString id = p.toMap().value("id").toString();
            if (id != "blank") addLayout(id);
        }
    }
    m_undo.clear();
    m_redo.clear();
    m_saved = m_doc.SerializeAsString();
    ++m_rev;
    emit changed();
}

bool StageLayouts::save() const
{
    QDir().mkpath(Screens::configDir());
    QSaveFile f(QDir(Screens::configDir()).filePath("Stage"));
    if (!f.open(QIODevice::WriteOnly)) return false;
    const std::string b = m_doc.SerializeAsString();
    return f.write(b.data(), qint64(b.size())) == qint64(b.size()) && f.commit();
}

void StageLayouts::edited(const QString &merge)
{
    const std::string now = m_doc.SerializeAsString();
    if (now == m_saved) return;   // a field left without changing it
    if (merge.isEmpty() || merge != m_lastMerge || !m_lastEdit.isValid() || m_lastEdit.elapsed() > 1500) {
        m_undo.push_back(m_saved);
        if (m_undo.size() > 60) m_undo.removeFirst();
    }
    m_redo.clear();
    m_lastMerge = merge;
    m_lastEdit.start();
    m_saved = now;
    ++m_rev;
    save();
    emit changed();
}

void StageLayouts::restore(QVector<std::string> &from, QVector<std::string> &to)
{
    if (from.isEmpty()) return;
    to.push_back(m_saved);
    m_saved = from.takeLast();
    m_doc.ParseFromString(m_saved);
    m_lastMerge.clear();
    ++m_rev;
    save();
    emit changed();
}

QVariantList StageLayouts::layouts() const
{
    QVariantList l;
    for (const auto &x : m_doc.layouts()) l << QVariantMap{{"uuid", pro::uuid(x.uuid())}, {"name", QString::fromStdString(x.name())}};
    return l;
}

QVariantList StageLayouts::presets() const
{
    return {QVariantMap{{"id", "currentNext"}, {"name", tr("Current/Next")}}, QVariantMap{{"id", "currentNextClock"}, {"name", tr("Current/Next + Clock")}},
            QVariantMap{{"id", "currentNotes"}, {"name", tr("Current Slide + Notes")}}, QVariantMap{{"id", "lyrics"}, {"name", tr("Lyrics Only")}},
            QVariantMap{{"id", "countdownMessage"}, {"name", tr("Countdown + Message")}}, QVariantMap{{"id", "multiview"}, {"name", tr("Multiview 2×2")}},
            QVariantMap{{"id", "blank"}, {"name", tr("Blank")}}};
}

QVariantList StageLayouts::objectKinds() const
{
    QVariantList l;
    for (const auto &k : kKinds) l << QVariantMap{{"kind", k.kind}, {"name", tr(k.label)}};
    return l;
}

const Stage::Layout *StageLayouts::layout(const QString &uuid) const { return const_cast<StageLayouts *>(this)->layout(uuid); }
Stage::Layout *StageLayouts::layout(const QString &uuid)
{
    for (auto &l : *m_doc.mutable_layouts()) if (pro::uuid(l.uuid()) == uuid.toUpper()) return &l;
    return nullptr;
}

QString StageLayouts::addLayout(const QString &preset, const QString &name)
{
    auto *l = m_doc.add_layouts();
    pro::newUuid(l->mutable_uuid());
    QString n = name;
    for (const auto &p : presets()) if (n.isEmpty() && p.toMap()["id"] == preset) n = p.toMap()["name"].toString();
    l->set_name(n.toStdString());
    auto *s = l->mutable_slide();
    pro::newUuid(s->mutable_uuid());
    s->mutable_size()->set_width(1920); s->mutable_size()->set_height(1080);
    s->set_draws_background_color(true);
    pro::setColor(s->mutable_background_color(), Qt::black);
    auto add = [&](const QString &k, QRectF r, double fs = 60, QColor c = Qt::white) { *s->add_elements() = makeObject(k, r, fs, c); };
    const QColor dim("#9A9AA0");
    if (preset == "currentNext" || preset == "currentNextClock") {
        add("currentText", {40, 40, 1840, 560}, 90);
        add("nextText", {40, 640, preset == "currentNextClock" ? 1240. : 1840., 400}, 60, dim);
        if (preset == "currentNextClock") { add("clock", {1320, 640, 560, 180}, 110); add("stageMessage", {1320, 840, 560, 200}, 48); }
    } else if (preset == "currentNotes") {
        add("currentSlide", {40, 40, 900, 506}); add("groupName", {40, 560, 900, 80}, 44, dim);
        add("currentNotes", {980, 40, 900, 1000}, 54);
    } else if (preset == "lyrics") {
        add("currentText", {20, 20, 1880, 1040}, 130);
    } else if (preset == "countdownMessage") {
        add("videoCountdown", {40, 40, 1840, 500}, 300); add("stageMessage", {40, 580, 1840, 460}, 90);
    } else if (preset == "multiview") {
        add("currentSlide", {0, 0, 960, 540}); add("nextSlide", {960, 0, 960, 540});
        add("screen", {0, 540, 960, 540}); add("clock", {960, 540, 960, 270}, 120); add("timer", {960, 810, 960, 270}, 120);
    }
    const QString id = pro::uuid(l->uuid());
    edited();
    return id;
}

QString StageLayouts::duplicateLayout(const QString &uuid)
{
    const auto *src = layout(uuid);
    if (!src) return {};
    auto *l = m_doc.add_layouts();
    *l = *src;
    pro::newUuid(l->mutable_uuid());
    pro::newUuid(l->mutable_slide()->mutable_uuid());
    for (auto &e : *l->mutable_slide()->mutable_elements()) pro::newUuid(e.mutable_element()->mutable_uuid());
    l->set_name(tr("%1 Copy").arg(QString::fromStdString(src->name())).toStdString());
    const QString id = pro::uuid(l->uuid());
    edited();
    return id;
}

void StageLayouts::removeLayout(const QString &uuid)
{
    auto *list = m_doc.mutable_layouts();
    for (int i = 0; i < list->size(); ++i)
        if (pro::uuid((*list)[i].uuid()) == uuid.toUpper()) { list->DeleteSubrange(i, 1); break; }
    edited();
}

void StageLayouts::renameLayout(const QString &uuid, const QString &name)
{
    if (auto *l = layout(uuid)) { l->set_name(name.toStdString()); edited(); }
}

QString StageLayouts::layoutName(const QString &uuid) const
{
    const auto *l = layout(uuid);
    return l ? QString::fromStdString(l->name()) : QString();
}

QString StageLayouts::layoutFor(const QString &screenUuid) const
{
    const QString id = Screens::instance()->stageLayout(screenUuid);
    if (layout(id)) return id;
    return m_doc.layouts_size() ? pro::uuid(m_doc.layouts(0).uuid()) : QString();
}

QVariantList StageLayouts::elements(const QString &layoutUuid) const
{
    QVariantList out;
    const auto *l = layout(layoutUuid);
    if (!l) return out;
    for (int i = 0; i < l->slide().elements_size(); ++i) {
        const auto &se = l->slide().elements(i);
        const auto &e = se.element();
        QVariantMap m{{"index", i}, {"uuid", pro::uuid(e.uuid())}, {"name", QString::fromStdString(e.name())}, {"kind", kindOf(se)},
                      {"x", e.bounds().origin().x()}, {"y", e.bounds().origin().y()}, {"w", e.bounds().size().width()}, {"h", e.bounds().size().height()},
                      {"fill", pro::color(e.fill().color())}, {"fillEnabled", e.fill().enable()}, {"hasText", e.has_text()},
                      {"rotation", e.rotation()}, {"opacity", e.opacity() > 0 ? e.opacity() : 1.0}, {"hidden", e.hidden()}, {"locked", e.locked()},
                      {"border", e.stroke().enable() ? e.stroke().width() : 0.0}, {"borderColor", pro::color(e.stroke().color())}};
        if (e.has_text()) {
            const QTextCharFormat f = firstFormat(e);
            m["fontSize"] = f.fontPointSize() > 0 ? f.fontPointSize() : 60.0;
            m["color"] = f.foreground().color();
            m["text"] = rtf::toPlainText(QByteArray::fromStdString(e.text().rtf_data()));
        }
        for (const auto &dl : se.data_links()) {
            if (dl.has_stage_message()) { m["flash"] = dl.stage_message().should_flash(); m["flashColor"] = pro::color(dl.stage_message().flash_color()); }
            if (dl.has_timer_text()) { m["timer"] = QString::fromStdString(dl.timer_text().timer_name()); m["triggers"] = timermath::triggersText(dl.timer_text().color_triggers()); }
            if (dl.has_video_countdown()) m["triggers"] = timermath::triggersText(dl.video_countdown().color_triggers());
            if (dl.has_audio_countdown()) m["triggers"] = timermath::triggersText(dl.audio_countdown().color_triggers());
            if (dl.has_clock_text()) m["format"] = QString::fromStdString(dl.clock_text().clock_format_string());
            if (dl.has_output_screen()) m["screen"] = pro::uuid(dl.output_screen().screen_id());
        }
        out << m;
    }
    return out;
}

int StageLayouts::addObject(const QString &layoutUuid, const QString &kind)
{
    auto *l = layout(layoutUuid);
    if (!l) return -1;
    const bool box = kind == "currentSlide" || kind == "nextSlide" || kind == "screen";
    *l->mutable_slide()->add_elements() = makeObject(kind, box ? QRectF(560, 270, 800, 450) : QRectF(460, 440, 1000, 200));
    edited();
    return l->slide().elements_size() - 1;
}

void StageLayouts::removeElement(const QString &layoutUuid, int i)
{
    auto *l = layout(layoutUuid);
    if (!l || i < 0 || i >= l->slide().elements_size()) return;
    l->mutable_slide()->mutable_elements()->DeleteSubrange(i, 1);
    edited();
}

void StageLayouts::raiseElement(const QString &layoutUuid, int i, bool toFront)
{
    auto *l = layout(layoutUuid);
    if (!l || i < 0 || i >= l->slide().elements_size()) return;
    auto *els = l->mutable_slide()->mutable_elements();
    if (toFront) for (int k = i; k + 1 < els->size(); ++k) els->SwapElements(k, k + 1);
    else for (int k = i; k > 0; --k) els->SwapElements(k, k - 1);
    edited();
}

void StageLayouts::setBackground(const QString &layoutUuid, const QColor &c)
{
    if (auto *l = layout(layoutUuid)) { pro::setColor(l->mutable_slide()->mutable_background_color(), c); l->mutable_slide()->set_draws_background_color(true); edited(); }
}

QVariantMap StageLayouts::elementProps(const QString &layoutUuid, int i) const
{
    const auto *l = layout(layoutUuid);
    if (!l || i < 0 || i >= l->slide().elements_size()) return {};
    QVariantMap p = EditorOps::elementProps(l->slide().elements(i));
    p["selected"] = 1;
    return p;
}

void StageLayouts::setElementProp(const QString &layoutUuid, int i, const QString &key, const QVariant &v)
{
    auto *l = layout(layoutUuid);
    if (!l || i < 0 || i >= l->slide().elements_size()) return;
    auto *se = l->mutable_slide()->mutable_elements(i);
    // files may leave the text of a linked object empty, and an empty text keeps no format: live data replaces the words anyway
    if (auto *e = se->mutable_element(); e->has_text() && kindOf(*se) != "text" && rtf::toPlainText(QByteArray::fromStdString(e->text().rtf_data())).isEmpty())
        e->mutable_text()->set_rtf_data(rtf::replaceText(QByteArray::fromStdString(e->text().rtf_data()), e->name().empty() ? tr("Text") : QString::fromStdString(e->name())).toStdString());
    EditorOps::setElementProp(*l->mutable_slide(), *se, key, v);
    edited(QString("%1/%2/%3").arg(layoutUuid).arg(i).arg(key));
}

void StageLayouts::setElement(const QString &layoutUuid, int i, const QString &key, const QVariant &v)
{
    auto *l = layout(layoutUuid);
    if (!l || i < 0 || i >= l->slide().elements_size()) return;
    auto *se = l->mutable_slide()->mutable_elements(i);
    auto *e = se->mutable_element();
    auto *b = e->mutable_bounds();
    auto link = [&](auto has, auto mut) { for (auto &dl : *se->mutable_data_links()) if ((dl.*has)()) return (dl.*mut)(); return (se->add_data_links()->*mut)(); };
    if (key == "x") b->mutable_origin()->set_x(v.toDouble());
    else if (key == "y") b->mutable_origin()->set_y(v.toDouble());
    else if (key == "w") b->mutable_size()->set_width(std::max(10.0, v.toDouble()));
    else if (key == "h") b->mutable_size()->set_height(std::max(10.0, v.toDouble()));
    else if (key == "name") e->set_name(v.toString().toStdString());
    else if (key == "text" && e->has_text()) e->mutable_text()->set_rtf_data(rtf::replaceText(QByteArray::fromStdString(e->text().rtf_data()), v.toString()).toStdString());
    else if (key == "fontSize" && e->has_text()) { setElementProp(layoutUuid, i, "font.size", std::max(4.0, v.toDouble())); return; }
    else if (key == "flash") link(&DL::has_stage_message, &DL::mutable_stage_message)->set_should_flash(v.toBool());
    else if (key == "flashColor") pro::setColor(link(&DL::has_stage_message, &DL::mutable_stage_message)->mutable_flash_color(), v.value<QColor>());
    else if (setLinkOption(se, key, v)) {}
    else if (key == "screen") {
        auto *o = link(&DL::has_output_screen, &DL::mutable_output_screen);
        o->mutable_screen_id()->set_string(v.toString().toUpper().toStdString());
        o->set_screen_name(Screens::instance()->screen(v.toString()).value("name").toString().toStdString());
    }
    else return;
    edited(QStringList{"x", "y", "w", "h"}.contains(key) ? QString("%1/%2/box").arg(layoutUuid).arg(i) : QString());   // a drag sets two of them
}

QVariantMap StageLayouts::timerFormat(const Slide::Element &se)
{
    auto of = [](const auto &l, const Timer::Format &none) { return timermath::formatMap(l.has_timer_format() && timermath::drawsTime(l.timer_format()) ? l.timer_format() : none); };
    for (const auto &dl : se.data_links()) {
        if (dl.has_timer_text()) return of(dl.timer_text(), timermath::fullFormat());
        if (dl.has_video_countdown()) return of(dl.video_countdown(), timermath::defaultFormat());
        if (dl.has_audio_countdown()) return of(dl.audio_countdown(), timermath::defaultFormat());
    }
    return {};
}

QVariantList StageLayouts::linkOptions(const Slide::Element &se)
{
    using Marker = DL::PlaybackMarkerIdentifier;
    QVariantList out;
    auto pick = [&](const char *key, const QString &label, int value, const QList<std::pair<int, QString>> &choices) {
        QVariantList values;
        QStringList names;
        for (const auto &[v, n] : choices) { values << v; names << n; }
        out << QVariantMap{{"key", key}, {"label", label}, {"value", value}, {"values", values}, {"names", names}};
    };
    auto words = [&](const char *key, const QString &label, const std::string &value) { out << QVariantMap{{"key", key}, {"label", label}, {"value", QString::fromStdString(value)}}; };
    const QList<std::pair<int, QString>> layers{{0, tr("Presentation")}, {1, tr("Announcements")}};
    for (const auto &dl : se.data_links()) {
        if (dl.has_slide_count()) pick("count", tr("Show"), dl.slide_count().slidecountsourcetype(), {{DL::SlideCount::SLIDE_COUNT_SOURCE_TYPE_CURRENT, tr("Current / Total")}, {kCountNumberOnly, tr("Current")},
                                       {DL::SlideCount::SLIDE_COUNT_SOURCE_TYPE_REMAINING, tr("Remaining")}, {DL::SlideCount::SLIDE_COUNT_SOURCE_TYPE_TOTAL, tr("Total")}});
        else if (dl.has_video_countdown()) pick("source", tr("Source"), dl.video_countdown().video_countdown_source(), layers);
        else if (dl.has_presentation()) pick("source", tr("Source"), dl.presentation().presentation_source(), layers);
        else if (dl.has_group_name() && dl.group_name().groupsource() != DL::GROUP_SOURCE_TYPE_CURRENT_SLIDE)
            pick("group", tr("Show"), dl.group_name().groupsource(), {{DL::GROUP_SOURCE_TYPE_NEXT_GROUP, tr("Next group")}, {DL::GROUP_SOURCE_TYPE_NEXT_SLIDE, tr("Group of the next slide")}});
        else if (dl.has_slide_label_text()) pick("label", tr("Slide"), dl.slide_label_text().slide_label_source(), {{DL::SLIDE_LABEL_SOURCE_CURRENT_SLIDE, tr("Current")}, {DL::SLIDE_LABEL_SOURCE_NEXT_SLIDE, tr("Next")}});
        else if (dl.has_capture_status_text()) pick("capture", tr("Show"), dl.capture_status_text().has_elapsed_time(), {{0, tr("Status")}, {1, tr("Elapsed time")}});
        else if (dl.has_slide_text() && dl.slide_text().source_option() != DL::SlideText::TEXT_SOURCE_OPTION_NOTES) {
            const auto &t = dl.slide_text();
            words("object", tr("Only Object"), t.source_option() == DL::SlideText::TEXT_SOURCE_OPTION_ELEMENT_MATCHING_NAME ? t.name_to_match() : std::string());
            pick("lines", tr("Text"), t.element_text_transform(), {{0, tr("As it is")}, {1, tr("Without line returns")}, {2, tr("One word per line")}, {3, tr("One character per line")}});
        }
        else if (dl.has_playback_marker_text()) {
            const auto &t = dl.playback_marker_text();
            pick("marker", tr("Marker"), t.identifier().type(), {{Marker::PLAYBACK_MARKER_IDENTIFIER_FIRST, tr("First")}, {Marker::PLAYBACK_MARKER_IDENTIFIER_PREVIOUS, tr("Previous")},
                 {Marker::PLAYBACK_MARKER_IDENTIFIER_NEXT, tr("Next")}, {Marker::PLAYBACK_MARKER_IDENTIFIER_LAST, tr("Last")}, {Marker::PLAYBACK_MARKER_IDENTIFIER_NAME, tr("By name")}});
            if (t.identifier().type() == Marker::PLAYBACK_MARKER_IDENTIFIER_NAME) words("markerName", tr("Name"), t.identifier().name());
            pick("source", tr("Source"), t.identifier().destination(), layers);
            pick("markerText", tr("Show"), t.has_time(), {{0, tr("Name")}, {1, tr("Time to it")}});
            pick("markerColor", tr("Color"), t.should_use_marker_color(), {{0, tr("Its own")}, {1, tr("Of the marker")}});
        }
    }
    return out;
}

static void setOption(DL &dl, const QString &key, const QVariant &v)
{
    const int n = v.toInt();
    const std::string words = v.toString().toStdString();
    if (dl.has_slide_count()) dl.mutable_slide_count()->set_slidecountsourcetype(DL::SlideCount::SlideCountSourceType(n));
    else if (dl.has_video_countdown()) dl.mutable_video_countdown()->set_video_countdown_source(DL::VideoCountdown::VideoCountdownSource(n));
    else if (dl.has_presentation()) dl.mutable_presentation()->set_presentation_source(DL::Presentation::PresentationSource(n));
    else if (dl.has_group_name()) dl.mutable_group_name()->set_groupsource(DL::GroupSourceType(n));
    else if (dl.has_slide_label_text()) dl.mutable_slide_label_text()->set_slide_label_source(DL::SlideLabelSource(n));
    else if (dl.has_capture_status_text()) { if (auto *c = dl.mutable_capture_status_text(); n) c->mutable_elapsed_time(); else c->mutable_status_text(); }
    else if (dl.has_slide_text()) {
        auto *t = dl.mutable_slide_text();
        if (key == "lines") t->set_element_text_transform(DL::AlternateElementText::TextTransformOption(n));
        else {
            t->set_name_to_match(words);
            t->set_source_option(words.empty() ? DL::SlideText::TEXT_SOURCE_OPTION_TEXT : DL::SlideText::TEXT_SOURCE_OPTION_ELEMENT_MATCHING_NAME);
        }
    }
    else if (dl.has_playback_marker_text()) {
        auto *t = dl.mutable_playback_marker_text();
        if (key == "marker") t->mutable_identifier()->set_type(DL::PlaybackMarkerIdentifier::Type(n));
        else if (key == "markerName") t->mutable_identifier()->set_name(words);
        else if (key == "source") t->mutable_identifier()->set_destination(DL::PlaybackMarkerIdentifier::Destination(n));
        else if (key == "markerColor") t->set_should_use_marker_color(n);
        else if (n) t->mutable_time();
        else t->mutable_name();
    }
}

bool StageLayouts::setLinkOption(Slide::Element *se, const QString &key, const QVariant &v)
{
    auto link = [&](auto has, auto mut) { for (auto &dl : *se->mutable_data_links()) if ((dl.*has)()) return (dl.*mut)(); return (se->add_data_links()->*mut)(); };
    if (key == "timer") {
        auto *t = link(&DL::has_timer_text, &DL::mutable_timer_text);
        t->set_timer_name(v.toString().toStdString());
        const QString id = Timers::instance()->uuidByName(v.toString());
        if (!id.isEmpty()) t->mutable_timer_uuid()->set_string(id.toStdString()); else t->clear_timer_uuid();
    }
    else if (key == "triggers") {
        for (auto &dl : *se->mutable_data_links())
            if (dl.has_timer_text()) timermath::parseTriggers(v.toString(), dl.mutable_timer_text()->mutable_color_triggers());
            else if (dl.has_video_countdown()) timermath::parseTriggers(v.toString(), dl.mutable_video_countdown()->mutable_color_triggers());
            else if (dl.has_audio_countdown()) timermath::parseTriggers(v.toString(), dl.mutable_audio_countdown()->mutable_color_triggers());
    }
    else if (key.startsWith("timerFormat.")) {   // timerFormat.minute...: the first choice stores the format that was shown
        auto set = [&](auto *l, const Timer::Format &none) {
            Timer::Format f = l->has_timer_format() && timermath::drawsTime(l->timer_format()) ? l->timer_format() : none;
            if (timermath::setFormatUnit(&f, key.section('.', 1), v.toInt())) *l->mutable_timer_format() = f;
        };
        for (auto &dl : *se->mutable_data_links())
            if (dl.has_timer_text()) set(dl.mutable_timer_text(), timermath::fullFormat());
            else if (dl.has_video_countdown()) set(dl.mutable_video_countdown(), timermath::defaultFormat());
            else if (dl.has_audio_countdown()) set(dl.mutable_audio_countdown(), timermath::defaultFormat());
    }
    else if (key == "format") link(&DL::has_clock_text, &DL::mutable_clock_text)->set_clock_format_string(v.toString().toStdString());
    else if (key == "file") {   // picked by the operator: its folder may be read from now on, on this computer only
        const QUrl u(v.toString());
        const QString f = u.isLocalFile() ? u.toLocalFile() : v.toString();
        pro::setFileUrl(link(&DL::has_file_feed, &DL::mutable_file_feed)->mutable_url(), f);
        const QString dir = QFileInfo(QFileInfo(f).canonicalFilePath()).path();
        QSettings s;
        QStringList l = s.value("stage/feedFolders").toStringList();
        if (!QFileInfo(f).canonicalFilePath().isEmpty() && !l.contains(dir)) s.setValue("stage/feedFolders", l << dir);
    }
    else {
        bool known = false;
        for (auto &dl : *se->mutable_data_links()) {
            Slide::Element one;
            *one.add_data_links() = dl;
            for (const auto &o : linkOptions(one)) {
                const QVariantMap m = o.toMap();
                if (m["key"] != key) continue;
                known = true;
                if (!m.contains("values") || m["values"].toList().contains(v.toInt())) setOption(dl, key, v);
            }
        }
        return known;
    }
    return true;
}

QString StageLayouts::feedText(const QString &file, bool *ok)
{
    if (ok) *ok = false;
    const QString real = QFileInfo(file).canonicalFilePath();   // symlinks resolved
    if (real.isEmpty() || !QFileInfo(real).isFile()) return tr("Text file not found");
    if (!QStringList{"txt", "csv", "json", "xml"}.contains(QFileInfo(real).suffix().toLower())) return tr("Only .txt, .csv, .json and .xml files are shown");
    QStringList roots = DocStore::instance()->mediaDirs() + QSettings().value("stage/feedFolders").toStringList();
    roots << AppController::instance()->proRoot();
    const bool inside = std::any_of(roots.cbegin(), roots.cend(), [&](const QString &r) {
        const QString c = QFileInfo(r).canonicalFilePath();
        return !c.isEmpty() && real.startsWith(c.endsWith('/') ? c : c + '/');
    });
    if (!inside) return tr("Text file refused: pick it in the editor, or put it in the library or a media folder");
    QFile f(real);
    if (!f.open(QIODevice::ReadOnly)) return tr("Text file cannot be read");
    if (ok) *ok = true;
    return QString::fromUtf8(f.read(64 * 1024)).trimmed();
}

// ---------------------------------------------------------------- live data

namespace {
struct LiveInfo {
    QString path;
    int cue = -1, next = -1;
    rv::data::Presentation *doc = nullptr;
    QVector<pro::SlideRef> order;
    int pos = -1;
};

LiveInfo liveInfo()
{
    LiveInfo li;
    auto *app = AppController::instance();
    li.path = app->livePath();
    li.cue = app->liveCue();
    li.next = app->nextCue();
    li.doc = DocStore::instance()->get(li.path);
    if (li.doc) li.order = pro::slidesInOrder(*li.doc, app->liveArrangement());
    li.pos = app->liveRow() < li.order.size() ? app->liveRow() : -1;
    return li;
}

QString slideTextOf(const QString &path, int cue, bool notes)
{
    const auto *s = DocStore::instance()->slide(path, cue);
    if (!s) return {};
    return notes ? rtf::toPlainText(QByteArray::fromStdString(s->notes().rtf_data())) : pro::slideText(s->base_slide());
}

QString mmss(double sec)
{
    if (sec < 0) sec = 0;
    const int s = int(sec + 0.5);
    return s >= 3600 ? QStringLiteral("%1:%2:%3").arg(s / 3600).arg(s / 60 % 60, 2, 10, QChar('0')).arg(s % 60, 2, 10, QChar('0'))
                     : QStringLiteral("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QChar('0'));
}

// l: a VideoCountdown or AudioCountdown
template<class L> QString countdownText(const L &l, double sec)
{
    return l.has_timer_format() && timermath::drawsTime(l.timer_format()) ? timermath::format(std::max(0.0, sec), l.timer_format()) : mmss(sec);
}

QString timerText(const DL::TimerText &t, QColor *color)
{
    auto *timers = Timers::instance();
    QString id = t.has_timer_uuid() ? pro::uuid(t.timer_uuid()) : QString();
    if (!timers->find(id)) id = timers->uuidByName(QString::fromStdString(t.timer_name()));
    if (id.isEmpty()) return {};
    *color = timermath::triggerColor(t.color_triggers(), timers->seconds(id), timermath::isCountdown(timers->find(id)->configuration()));
    return t.has_timer_format() && timermath::drawsTime(t.timer_format()) ? timers->text(id, t.timer_format()) : timers->text(id);
}

// The element a link points to, by id, then by name.
const Slide::Element *other(const Slide &s, const UUID &id, const std::string &name)
{
    for (const auto &e : s.elements()) if (!id.string().empty() && e.element().uuid().string() == id.string()) return &e;
    for (const auto &e : s.elements()) if (!name.empty() && e.element().name() == name) return &e;
    return nullptr;
}
QString plain(const Slide::Element *e) { return e && e->element().has_text() ? rtf::toPlainText(QByteArray::fromStdString(e->element().text().rtf_data())) : QString(); }

QString transformed(QString t, int how)
{
    using A = DL::AlternateElementText;
    if (how == A::TEXT_TRANSFORM_OPTION_REMOVE_LINE_RETURNS) return t.replace('\n', ' ');
    if (how == A::TEXT_TRANSFORM_OPTION_ONE_WORD_PER_LINE) return t.simplified().replace(' ', '\n');
    if (how == A::TEXT_TRANSFORM_OPTION_ONE_CHARACTER_PER_LINE) { QString o; for (QChar c : t) if (!c.isSpace()) o += c, o += '\n'; return o.trimmed(); }
    return t;
}

bool visible(const DL::VisibilityLink &v, const Slide &s)
{
    int pass = 0;
    auto *me = MediaEngine::instance();
    for (const auto &c : v.conditions()) {
        bool ok = true;
        if (c.has_element_visibility()) {
            const auto &ev = c.element_visibility();
            ok = plain(other(s, ev.other_element_uuid(), ev.other_element_name())).trimmed().isEmpty() == (ev.visibility_criterion() == DL::VisibilityLink::Condition::ElementVisibility::ELEMENT_VISIBILITY_CRITERION_HAS_NO_TEXT);
        } else if (c.has_video_countdown_visibility()) {
            using C = DL::VisibilityLink::Condition::VideoCountdownVisibility;
            const bool running = me->playing(), remaining = me->remaining("media") > 0;
            switch (c.video_countdown_visibility().visibility_criterion()) {
            case C::VIDEO_COUNTDOWN_VISIBILITY_CRITERION_HAS_TIME_REMAINING: ok = remaining && running; break;
            case C::VIDEO_COUNTDOWN_VISIBILITY_CRITERION_HAS_EXPIRED: ok = !remaining; break;
            case C::VIDEO_COUNTDOWN_VISIBILITY_CRITERION_IS_RUNNING: ok = running; break;
            case C::VIDEO_COUNTDOWN_VISIBILITY_CRITERION_NOT_RUNNING: ok = !running; break;
            case C::VIDEO_COUNTDOWN_VISIBILITY_CRITERION_LOOPING: ok = AppController::instance()->mediaLoop(); break;
            default: ok = !AppController::instance()->mediaLoop(); break;
            }
        } else if (c.has_audio_countdown_visibility()) {
            using C = DL::VisibilityLink::Condition::AudioCountdownVisibility;
            const auto k = c.audio_countdown_visibility().visibility_criterion();
            ok = (k == C::AUDIO_COUNTDOWN_VISIBILITY_CRITERION_NOT_RUNNING || k == C::AUDIO_COUNTDOWN_VISIBILITY_CRITERION_HAS_EXPIRED) != me->audioPlaying();
        } else if (c.has_timer_visibility()) {
            using C = DL::VisibilityLink::Condition::TimerVisibility;
            auto *timers = Timers::instance();
            QString id = pro::uuid(c.timer_visibility().timer_uuid());
            if (!timers->find(id)) id = timers->uuidByName(QString::fromStdString(c.timer_visibility().timer_name()));
            switch (c.timer_visibility().visibility_criterion()) {
            case C::TIMER_VISIBILITY_CRITERION_HAS_TIME_REMAINING: ok = !timers->isExpired(id); break;
            case C::TIMER_VISIBILITY_CRITERION_HAS_EXPIRED: ok = timers->isExpired(id); break;
            case C::TIMER_VISIBILITY_CRITERION_IS_RUNNING: ok = timers->isRunning(id); break;
            default: ok = !timers->isRunning(id); break;
            }
        } else if (c.has_capture_session_visibility()) {
            ok = (c.capture_session_visibility().visibility_criterion() == 0) == Capture::instance()->active();
        }
        pass += ok;
    }
    const int n = v.conditions_size();
    switch (v.visibility_criterion()) {
    case DL::VisibilityLink::VISIBILITY_CRITERION_ANY: return n == 0 || pass > 0;
    case DL::VisibilityLink::VISIBILITY_CRITERION_NONE: return pass == 0;
    default: return pass == n;
    }
}
} // namespace

bool StageLayouts::linked(const Slide &s)
{
    for (const auto &e : s.elements()) for (const auto &dl : e.data_links()) if (!dl.has_ticker()) return true;
    return false;
}

// Puts live data into linked objects, then hides those whose visibility conditions fail.
void StageLayouts::resolve(Slide *s, bool flash, bool sample, QVector<Extra> *extras)
{
    const LiveInfo li = liveInfo();
    auto *app = AppController::instance();
    auto *me = MediaEngine::instance();
    auto rect = [](const Graphics::Rect &r) { return QRectF(r.origin().x(), r.origin().y(), r.size().width(), r.size().height()); };
    for (int i = s->elements_size() - 1; i >= 0; --i) {
        auto &se = *s->mutable_elements(i);
        const QString kind = kindOf(se);
        auto *e = se.mutable_element();
        QString text;
        QColor color;    // of a passed Color Trigger
        bool replace = true;
        const auto *dl = se.data_links_size() ? &se.data_links(0) : nullptr;
        for (const auto &d : se.data_links()) if (!d.has_visibility_link()) { dl = &d; break; }
        if (kind == "currentText" || kind == "nextText") {
            const int c = kind == "nextText" ? li.next : li.cue;
            const auto &st = dl->slide_text();
            const auto *src = DocStore::instance()->slide(li.path, c);
            text = st.source_option() == DL::SlideText::TEXT_SOURCE_OPTION_ELEMENT_MATCHING_NAME ? (src ? plain(other(src->base_slide(), {}, st.name_to_match())) : QString()) : slideTextOf(li.path, c, false);
            text = transformed(text, st.element_text_transform());
        }
        else if (kind == "elementText") {
            const auto &a = dl->alternate_text();
            const auto *o = other(*s, a.other_element_uuid(), a.other_element_name());
            text = o == &se ? QString() : transformed(plain(o), a.text_transform());
        }
        else if (kind == "presentationNotes") { if (li.doc) text = QString::fromStdString(li.doc->notes()); }
        else if (kind == "fileFeed") {
            text = feedText(pro::resolveUrl(dl->file_feed().url()));
        }
        else if (kind == "currentNotes") text = slideTextOf(li.path, li.cue, true);
        else if (kind == "nextNotes") text = slideTextOf(li.path, li.next, true);
        else if (kind == "currentSlide" || kind == "nextSlide") { if (extras) extras->prepend({i, rect(e->bounds()), kind, kind == "nextSlide" ? li.next : li.cue}); replace = false; }
        else if (kind == "clock") {
            const QString f = QString::fromStdString(dl->clock_text().clock_format_string());
            text = f.isEmpty() ? Timers::instance()->clockText() : QTime::currentTime().toString(QString(f).replace("a", "AP"));
        }
        else if (kind == "timer") text = timerText(dl->timer_text(), &color);
        else if (kind == "stageMessage") {
            text = app->property("stageMessage").toString();
            const auto &m = dl->stage_message();
            if (m.should_flash() && !text.isEmpty() && flash) { e->mutable_fill()->set_enable(true); *e->mutable_fill()->mutable_color() = m.flash_color(); }
        }
        else if (kind == "videoCountdown") {
            const auto &vc = dl->video_countdown();
            const bool ann = vc.video_countdown_source() == DL::VideoCountdown::VIDEO_COUNTDOWN_SOURCE_ANNOUNCEMENT;
            if ((ann ? me->announcementDuration() : app->mediaIsVideo() ? me->duration() : 0) > 0) {
                const double left = me->remaining(ann ? "announcements" : "media") / 1000.0;
                text = countdownText(vc, left);
                color = timermath::triggerColor(vc.color_triggers(), left, true);
            } else text.clear();
        }
        else if (kind == "audioCountdown") text = me->audioDuration() > 0 ? countdownText(dl->audio_countdown(), me->remaining("audio") / 1000.0) : QString();
        if (kind == "audioCountdown" && !text.isEmpty()) color = timermath::triggerColor(dl->audio_countdown().color_triggers(), (me->remaining("audio")) / 1000.0, true);
        else if (kind == "groupName" && li.pos >= 0) text = li.order[li.pos].groupName;
        else if (kind == "nextGroupName" && li.pos >= 0) {
            const bool nextSlide = dl->group_name().groupsource() == DL::GROUP_SOURCE_TYPE_NEXT_SLIDE;
            for (int j = li.pos + 1; j < li.order.size(); ++j)
                if (nextSlide || li.order[j].groupName != li.order[li.pos].groupName) { text = li.order[j].groupName; break; }
        }
        else if (kind == "groupColor") { replace = false; if (li.pos >= 0 && li.order[li.pos].groupColor.isValid()) { e->mutable_fill()->set_enable(true); pro::setColor(e->mutable_fill()->mutable_color(), li.order[li.pos].groupColor); } }
        else if (kind == "slideLabel") {
            const int j = dl->slide_label_text().slide_label_source() == DL::SLIDE_LABEL_SOURCE_NEXT_SLIDE ? li.pos + 1 : li.pos;
            if (j >= 0 && j < li.order.size()) text = li.order[j].label;
        }
        else if (kind == "slideCount" && li.pos >= 0) {
            switch (int(dl->slide_count().slidecountsourcetype())) {
            case DL::SlideCount::SLIDE_COUNT_SOURCE_TYPE_REMAINING: text = QString::number(li.order.size() - li.pos - 1); break;
            case kCountNumberOnly: text = QString::number(li.pos + 1); break;
            case DL::SlideCount::SLIDE_COUNT_SOURCE_TYPE_TOTAL: text = QString::number(li.order.size()); break;
            default: text = QStringLiteral("%1 / %2").arg(li.pos + 1).arg(li.order.size()); break;
            }
        }
        else if (kind == "presentation") {
            const bool ann = dl->presentation().presentation_source() == DL::Presentation::PRESENTATION_SOURCE_ANNOUNCEMENT;
            const QString path = ann ? Screens::instance()->announcementPath() : li.path;
            text = path.isEmpty() ? QString() : DocStore::instance()->name(path);
        }
        else if (kind == "playlistItem" || kind == "nextPlaylistItem") {
            const QVariantList items = app->playlistItems();
            const int j = app->selectedItem() + (kind == "nextPlaylistItem" ? 1 : 0);
            if (j >= 0 && j < items.size()) text = items[j].toMap().value("name").toString();
        }
        else if (kind == "playlistHeader" || kind == "nextPlaylistHeader") {   // around the live item; before anything is live, the selected one
            const QVariantList items = app->playlistItems();
            const int at = app->liveItem() >= 0 || !li.path.isEmpty() ? app->liveItem() : app->selectedItem();
            for (int j = 0; at >= 0 && j < items.size(); ++j) {
                if (items[j].toMap()["kind"] != "header" || (kind == "nextPlaylistHeader" && j <= at)) continue;
                if (kind == "playlistHeader" && j > at) break;
                text = items[j].toMap()["name"].toString();
                if (j > at) break;
            }
        }
        else if (kind == "ccli" && li.doc) {
            const auto &c = li.doc->ccli();
            text = QStringList{QString::fromStdString(c.song_title()), QString::fromStdString(c.author()),
                               c.copyright_year() ? QStringLiteral("© %1 %2").arg(c.copyright_year()).arg(QString::fromStdString(c.publisher())) : QString(),
                               c.song_number() ? QStringLiteral("CCLI Song #%1").arg(c.song_number()) : QString()}.filter(QRegularExpression(".")).join('\n');
        }
        else if (kind == "chordChart") {   // the words of the slide with their chords; an image chart is painted over them
            const auto *cur = DocStore::instance()->slide(li.path, li.cue);
            for (int j = 0; cur && e->has_text() && j < cur->base_slide().elements_size(); ++j) {
                const auto &t = cur->base_slide().elements(j).element().text();
                if (rtf::toPlainText(QByteArray::fromStdString(t.rtf_data())).trimmed().isEmpty()) continue;
                theme::restyle(e->mutable_text(), t);
                auto *look = e->mutable_text()->mutable_chord_pro();
                if (!look->has_color()) { if (t.chord_pro().has_color()) *look->mutable_color() = t.chord_pro().color(); else pro::setColor(look->mutable_color(), QColor("#FDC208")); }
                if (!look->enabled()) look->set_notation(t.chord_pro().notation());
                look->set_enabled(true);
                replace = false;
                break;
            }
            const QString file = li.doc ? pro::resolveUrl(li.doc->chord_chart(), DocStore::instance()->mediaDirs()) : QString();
            if (!file.isEmpty() && !DocStore::instance()->image(file).isNull()) { if (extras) extras->prepend({i, rect(e->bounds()), kind, li.cue}); if (e->has_text()) e->clear_text(); replace = false; }
        }
        else if (kind == "captureStatus") {
            const auto *cap = Capture::instance();
            bool elapsed = false;
            for (const auto &dl : se.data_links()) elapsed = elapsed || dl.capture_status_text().has_elapsed_time();
            text = elapsed ? cap->elapsedText() : cap->active() ? QObject::tr("Capturing") : QObject::tr("Not Capturing");
        }
        else if (kind == "autoAdvance") { const double left = Actions::instance()->autoAdvanceRemaining(); text = left >= 0 ? mmss(std::ceil(left)) : QString(); }
        else if (kind == "timecode") {
            const QVariantMap t = Timeline::instance()->state(li.path);   // the live presentation's timeline
            const double sec = t["offset"].toDouble() + t["position"].toDouble();
            text = t["timecode"].toBool() ? QTime(0, 0).addMSecs(int(std::fmod(sec, 86400) * 1000)).toString("HH:mm:ss") + QString(":%1").arg(int(std::fmod(sec, 1) * 30), 2, 10, QChar('0')) : QString();
        }
        else if (kind == "captureColor") { replace = false; e->mutable_fill()->set_enable(true); pro::setColor(e->mutable_fill()->mutable_color(), Capture::instance()->statusColor()); }
        else if (kind == "playbackMarker") {
            const auto &mt = dl->playback_marker_text();
            using ID = DL::PlaybackMarkerIdentifier;
            const auto &id = mt.identifier();
            const bool ann = id.destination() == ID::PLAYBACK_MARKER_DESTINATION_ANNOUNCEMENT;
            const double pos = (ann ? me->announcementPosition() : me->position()) / 1000.0;
            QVariantMap mk;
            const QVariantList marks = id.destination() == ID::PLAYBACK_MARKER_DESTINATION_PRESENTATION ? me->current().value("markers").toList() : ann ? me->announcement().value("markers").toList() : QVariantList();
            for (const auto &v : marks) {      // sorted by time
                const QVariantMap m = v.toMap();
                const double at = m["time"].toDouble();
                if (id.type() == ID::PLAYBACK_MARKER_IDENTIFIER_FIRST) { mk = m; break; }
                if (id.type() == ID::PLAYBACK_MARKER_IDENTIFIER_LAST || (id.type() == ID::PLAYBACK_MARKER_IDENTIFIER_PREVIOUS && at <= pos)) mk = m;
                if ((id.type() == ID::PLAYBACK_MARKER_IDENTIFIER_NEXT && at > pos) || (id.type() == ID::PLAYBACK_MARKER_IDENTIFIER_NAME && m["name"].toString().toStdString() == id.name())) { mk = m; break; }
            }
            if (!mk.isEmpty()) text = mt.has_time() ? mmss(std::abs(mk["time"].toDouble() - pos)) : mk["name"].toString();
            if (mt.should_use_marker_color() && !mk.isEmpty()) color = mk["color"].value<QColor>();
        }
        else if (kind == "arrangement" || kind == "screen") { if (extras) extras->prepend({i, rect(e->bounds()), kind, -1}); replace = false; }
        else if (kind == "keyValue" ) replace = false;
        else if (kind == "text" || kind == "shape") replace = false;
        if (replace && sample && text.isEmpty()) text = QString::fromStdString(e->name());
        if (replace && e->has_text()) e->mutable_text()->set_rtf_data(rtf::replaceText(QByteArray::fromStdString(e->text().rtf_data()), text).toStdString());
        if (color.isValid() && e->has_text()) {
            styleText(e, [&](QTextCharFormat &cf, QTextBlockFormat &) { cf.setForeground(color); });
            pro::setColor(e->mutable_text()->mutable_attributes()->mutable_text_solid_fill(), color);   // instead of a gradient or another fill
        }
    }
    for (int i = 0; i < s->elements_size() && !sample; ++i)
        for (const auto &dl : s->elements(i).data_links())
            if (dl.has_visibility_link() && !visible(dl.visibility_link(), *s)) {
                s->mutable_elements(i)->mutable_element()->set_hidden(true);
                if (extras) extras->removeIf([i](const Extra &x) { return x.element == i; });
            }
}

// ---------------------------------------------------------------- StageView

StageView::StageView(QQuickItem *parent) : QQuickPaintedItem(parent)
{
    setAntialiasing(true);
    m_tick.setInterval(500);
    connect(&m_tick, &QTimer::timeout, this, [this] { m_phase = !m_phase; update(); });
    m_tick.start();
    auto up = [this] { update(); };
    connect(this, &StageView::layoutChanged, this, up);
    connect(AppController::instance(), &AppController::liveChanged, this, up);
    connect(AppController::instance(), &AppController::stageMessageChanged, this, up);
    connect(StageLayouts::instance(), &StageLayouts::changed, this, up);
    connect(DocStore::instance(), &DocStore::documentChanged, this, up);
    connect(Capture::instance(), &Capture::stateChanged, this, up);
}

QRectF StageView::contentRect() const
{
    const auto *l = StageLayouts::instance()->layout(m_layout);
    const QSizeF s = l ? render::slideSize(l->slide()) : QSizeF(1920, 1080);
    const double k = std::min(width() / s.width(), height() / s.height());
    return QRectF((width() - s.width() * k) / 2, (height() - s.height() * k) / 2, s.width() * k, s.height() * k);
}

void StageView::paint(QPainter *p)
{
    p->fillRect(QRectF(0, 0, width(), height()), Qt::black);
    const auto *l = StageLayouts::instance()->layout(m_layout);
    if (!l) return;
    const QRectF target = contentRect();
    const QSizeF size = render::slideSize(l->slide());
    const double k = target.width() / size.width();
    auto map = [&](const Graphics::Rect &r) { return QRectF(target.x() + r.origin().x() * k, target.y() + r.origin().y() * k, r.size().width() * k, r.size().height() * k); };

    const LiveInfo li = liveInfo();
    Slide s = l->slide();
    QVector<StageLayouts::Extra> extras;
    StageLayouts::resolve(&s, m_phase, m_editing, &extras);
    for (auto &x : extras) x.r = QRectF(target.x() + x.r.x() * k, target.y() + x.r.y() * k, x.r.width() * k, x.r.height() * k);
    render::Context ctx = DocStore::instance()->renderContext(li.path);
    render::paintSlide(p, target, s, ctx);

    for (const auto &x : extras) {
        const auto &e = s.elements(x.element).element();
        if (e.hidden()) continue;
        p->save();
        if (e.opacity() > 0) p->setOpacity(e.opacity());
        p->translate(x.r.center());
        p->rotate(e.rotation());
        p->translate(-x.r.center());
        p->setClipRect(x.r);
        if (x.kind == "currentSlide" || x.kind == "nextSlide") {
            p->fillRect(x.r, Qt::black);
            if (const auto *sl = DocStore::instance()->slide(li.path, x.cue)) {
                const QSizeF ss = render::slideSize(sl->base_slide());
                const double f = std::min(x.r.width() / ss.width(), x.r.height() / ss.height());
                const QRectF r(x.r.center().x() - ss.width() * f / 2, x.r.center().y() - ss.height() * f / 2, ss.width() * f, ss.height() * f);
                if (li.doc) render::paintBackground(p, r, li.doc->background());
                render::paintSlide(p, r, sl->base_slide(), ctx);
            }
            if (!e.stroke().enable()) {
                p->setPen(QPen(x.kind == "currentSlide" ? QColor("#F5A623") : QColor("#555"), 2));
                p->drawRect(x.r.adjusted(1, 1, -1, -1));
            }
        } else if (x.kind == "chordChart") {
            const QImage img = DocStore::instance()->image(pro::resolveUrl(li.doc->chord_chart(), DocStore::instance()->mediaDirs()));
            const QSizeF s = QSizeF(img.size()).scaled(x.r.size(), Qt::KeepAspectRatio);
            p->setRenderHint(QPainter::SmoothPixmapTransform);
            p->drawImage(QRectF(x.r.center() - QPointF(s.width() / 2, s.height() / 2), s), img);
        } else if (x.kind == "arrangement" && !li.order.isEmpty()) {
            // one chip per group run; the live one highlighted
            struct Run { QString name; QColor color; bool live; };
            QVector<Run> runs;
            for (int j = 0; j < li.order.size(); ++j) {
                if (runs.isEmpty() || li.order[j].groupName != li.order[j - 1].groupName || j == 0) runs.push_back({li.order[j].groupName, li.order[j].groupColor, false});
                if (j == li.pos) runs.back().live = true;
            }
            const double w = x.r.width() / runs.size();
            QFont f = p->font();
            f.setPixelSize(int(std::max(8.0, x.r.height() * 0.4)));
            p->setFont(f);
            for (int j = 0; j < runs.size(); ++j) {
                const QRectF c(x.r.x() + j * w + 2, x.r.y() + 2, w - 4, x.r.height() - 4);
                p->fillRect(c, runs[j].live ? (runs[j].color.isValid() ? runs[j].color : QColor("#F5A623")) : QColor("#2A2A2D"));
                p->setPen(runs[j].live ? Qt::white : (runs[j].color.isValid() ? runs[j].color : QColor("#A0A0A6")));
                p->drawText(c, Qt::AlignCenter | Qt::TextWordWrap, runs[j].name.isEmpty() ? QStringLiteral("–") : runs[j].name);
            }
        } else if (x.kind == "screen" && m_editing) {
            p->fillRect(x.r, QColor("#202024"));
            p->setPen(QColor("#A0A0A6"));
            p->drawText(x.r, Qt::AlignCenter, tr("Screen Preview"));
        }
        p->restore();
        if (e.stroke().enable()) {   // the outline of the object goes over its picture
            Slide outline;
            *outline.mutable_size() = s.size();
            auto *o = outline.add_elements()->mutable_element();
            *o = e;
            o->clear_text(); o->clear_shadow(); o->clear_fill();
            render::paintSlide(p, target, outline, ctx);
        }
    }
}
