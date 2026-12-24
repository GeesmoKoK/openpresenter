#include "importers.h"
#include "notifications.h"
#include "appcontroller.h"
#include "docstore.h"
#include "keymap.h"
#include "mediacue.h"
#include "mediaplaylists.h"
#include "pp22.h"
#include "rtf.h"
#include "settings.h"
#include "transitions.h"
#include "zip.h"
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFont>
#include <QPainterPath>
#include <QRectF>
#include <QTextCursor>
#include <QTextBlockFormat>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTextDocument>
#include <QUrl>
#include <QXmlStreamReader>
#include <google/protobuf/descriptor.h>
#include <google/protobuf/reflection.h>

using rv::data::Presentation;
using rv::data::Cue;
using rv::data::URL;

namespace imp {

static QString safeName(const QString &base)
{
    return pp22::cleanName(base);
}

QString uniqueFile(const QString &dir, const QString &base, const QString &suffix)
{
    const QString safe = safeName(base);
    QString p = QDir(dir).filePath(safe + "." + suffix);
    for (int i = 2; QFileInfo::exists(p); ++i) p = QDir(dir).filePath(QString("%1 %2.%3").arg(safe).arg(i).arg(suffix));
    return p;
}

void forEachUrl(google::protobuf::Message &msg, const std::function<void(URL &)> &fn)
{
    if (auto *u = dynamic_cast<URL *>(&msg)) { fn(*u); return; }
    const auto *refl = msg.GetReflection();
    std::vector<const google::protobuf::FieldDescriptor *> fields;
    refl->ListFields(msg, &fields);
    for (const auto *f : fields) {
        if (f->cpp_type() != google::protobuf::FieldDescriptor::CPPTYPE_MESSAGE) continue;
        if (f->is_repeated())
            for (int i = 0; i < refl->FieldSize(msg, f); ++i) forEachUrl(*refl->MutableRepeatedMessage(&msg, f, i), fn);
        else forEachUrl(*refl->MutableMessage(&msg, f), fn);
    }
}

// local path a URL names (without touching the file system), "" if none
static QString urlPath(const URL &u)
{
    QString abs = QString::fromStdString(u.absolute_string());
    if (abs.startsWith("file:")) return QUrl(abs).toLocalFile();
    if (!abs.isEmpty()) return abs;
    return QString::fromStdString(u.local().path());
}
static QString urlFileName(const URL &u) { return QFileInfo(urlPath(u).replace('\\', '/')).fileName(); }

static QColor rgba(const QString &s)
{
    const auto v = s.split(' ', Qt::SkipEmptyParts);
    if (v.size() < 3) return {};
    return QColor::fromRgbF(v[0].toFloat(), v[1].toFloat(), v[2].toFloat(), v.value(3, "1").toFloat());
}

static void setUuid(rv::data::UUID *u, const QString &s)
{
    if (s.isEmpty()) pro::newUuid(u);
    else u->set_string(s.toUpper().toStdString());
}

static bool isTrue(QStringView v) { return v == u"true" || v == u"1"; }

// percent-encoded path of another computer, usually Windows: found later by file name in the media folders
static void setForeignFile(URL *u, const QString &source)
{
    const QString path = QUrl::fromPercentEncoding(source.toUtf8()).replace('\\', '/');
    u->set_absolute_string(QUrl::fromLocalFile(path).toString().toStdString());
    u->mutable_local()->set_root(rv::data::URL::LocalRelativePath::ROOT_BOOT_VOLUME);
    u->mutable_local()->set_path(path.toStdString());
}

static QByteArray normalizeRtf(const QByteArray &src)
{
    QTextDocument doc;
    rtf::setSlideMetrics(&doc);
    rtf::toDocument(src, &doc);
    return rtf::fromDocument(&doc);
}

static rv::data::Graphics::Text *firstText(Cue *cue)
{
    auto *s = pro::mutableSlideOf(cue);
    if (!s) return nullptr;
    for (auto &e : *s->mutable_base_slide()->mutable_elements())
        if (e.element().has_text()) return e.mutable_element()->mutable_text();
    return nullptr;
}

static QString firstTextOf(const Cue &cue)
{
    if (auto *s = pro::slideOf(cue))
        for (const auto &e : s->base_slide().elements())
            if (e.element().has_text()) return rtf::toPlainText(QByteArray::fromStdString(e.element().text().rtf_data()));
    return {};
}

// ---------------------------------------------------------------- ProPresenter 6

bool fromPro6(const QByteArray &xml, const QString &name, Presentation &p)
{
    QXmlStreamReader x(xml);
    if (!x.readNextStartElement() || x.name() != u"RVPresentationDocument") return false;
    const auto &d = x.attributes();
    const double W = d.value("width").toDouble() > 0 ? d.value("width").toDouble() : 1920;
    const double H = d.value("height").toDouble() > 0 ? d.value("height").toDouble() : 1080;
    QString title = d.value("CCLISongTitle").toString();
    p = pro::newPresentation(name.isEmpty() ? title : name);
    p.set_category(d.value("category").toString().toStdString());
    p.set_notes(d.value("notes").toString().toStdString());
    auto *ccli = p.mutable_ccli();
    ccli->set_song_title(title.toStdString());
    ccli->set_author(d.value("CCLIAuthor").toString().toStdString());
    ccli->set_artist_credits(d.value("CCLIArtistCredits").toString().toStdString());
    ccli->set_publisher(d.value("CCLIPublisher").toString().toStdString());
    ccli->set_copyright_year(d.value("CCLICopyrightYear").toUInt());
    ccli->set_song_number(d.value("CCLISongNumber").toUInt());
    ccli->set_display(d.value("CCLIDisplay") == u"true");
    if (QColor bg = rgba(d.value("backgroundColor").toString()); bg.isValid()) {
        pro::setColor(p.mutable_background()->mutable_color(), bg);
        p.mutable_background()->set_is_enabled(d.value("drawingBackgroundColor") == u"true");
    }
    const QString selArr = d.value("selectedArrangementID").toString();

    Presentation::CueGroup *group = nullptr;
    Cue *cue = nullptr;
    rv::data::Graphics::Element *element = nullptr;
    Presentation::Arrangement *arr = nullptr;
    bool inMediaCue = false, haveRtf = false;
    QString plain;
    while (!x.atEnd()) {
        const auto tok = x.readNext();
        const auto n = x.name();
        const auto a = x.attributes();
        if (tok == QXmlStreamReader::StartElement) {
            if (n == u"RVSlideGrouping") {
                group = p.add_cue_groups();
                setUuid(group->mutable_group()->mutable_uuid(), a.value("uuid").toString());
                group->mutable_group()->set_name(a.value("name").toString().toStdString());
                if (QColor c = rgba(a.value("color").toString()); c.isValid()) pro::setColor(group->mutable_group()->mutable_color(), c);
            } else if (n == u"RVDisplaySlide") {
                int ci = pro::addTextSlide(p, QString());
                cue = p.mutable_cues(ci);
                setUuid(cue->mutable_uuid(), a.value("UUID").toString());
                cue->set_isenabled(a.value("enabled") != u"false" && a.value("enabled") != u"0");
                auto *base = pro::mutableSlideOf(cue)->mutable_base_slide();
                base->clear_elements();
                base->mutable_size()->set_width(W);
                base->mutable_size()->set_height(H);
                if (a.value("drawingBackgroundColor") == u"true")
                    if (QColor c = rgba(a.value("backgroundColor").toString()); c.isValid()) pro::setColor(base->mutable_background_color(), c);
                for (auto &act : *cue->mutable_actions())
                    if (act.has_slide() && !a.value("label").isEmpty()) act.mutable_label()->set_text(a.value("label").toString().toStdString());
                if (!a.value("notes").isEmpty()) {
                    auto tmp = pro::defaultTextElement(a.value("notes").toString());
                    pro::mutableSlideOf(cue)->mutable_notes()->set_rtf_data(tmp.text().rtf_data());
                }
                if (const auto key = hotkey::code(a.value("hotKey").toString())) cue->mutable_hot_key()->set_code(key);
                if (group) *group->add_cue_identifiers() = cue->uuid();
            } else if (n == u"RVTextElement" && cue) {
                auto *base = pro::mutableSlideOf(cue)->mutable_base_slide();
                element = base->add_elements()->mutable_element();
                *element = pro::defaultTextElement(QString(), W, H);
                setUuid(element->mutable_uuid(), a.value("UUID").toString());
                element->set_name(a.value("displayName").toString().toStdString());
                element->set_opacity(a.hasAttribute("opacity") ? a.value("opacity").toDouble() : 1);
                element->mutable_stroke()->set_enable(a.value("drawingStroke") == u"true");
                element->mutable_fill()->set_enable(a.value("drawingFill") == u"true");
                if (QColor c = rgba(a.value("fillColor").toString()); c.isValid()) pro::setColor(element->mutable_fill()->mutable_color(), c);
                static const rv::data::Graphics::Text::VerticalAlignment va[] = {
                    rv::data::Graphics::Text::VERTICAL_ALIGNMENT_TOP, rv::data::Graphics::Text::VERTICAL_ALIGNMENT_MIDDLE,
                    rv::data::Graphics::Text::VERTICAL_ALIGNMENT_BOTTOM};
                element->mutable_text()->set_vertical_alignment(va[qBound(0, a.value("verticalAlignment").toInt(), 2)]);
                const QByteArray old = normalizeRtf(QByteArray::fromBase64(a.value("RTFData").toLatin1()));   // versions 4 and 5
                haveRtf = a.hasAttribute("RTFData") && !old.isEmpty();
                if (haveRtf) element->mutable_text()->set_rtf_data(old.toStdString());
                plain.clear();
            } else if (cue && !inMediaCue && (n == u"RVImageElement" || n == u"RVShapeElement" || n == u"RVVideoElement")) {
                // ponytail: shapes other than rectangles become their bounding box
                element = pro::mutableSlideOf(cue)->mutable_base_slide()->add_elements()->mutable_element();
                *element = pro::defaultTextElement(QString(), W, H);
                element->clear_text();
                setUuid(element->mutable_uuid(), a.value("UUID").toString());
                element->set_name(a.value("displayName").toString().toStdString());
                element->set_opacity(a.hasAttribute("opacity") ? a.value("opacity").toDouble() : 1);
                element->set_rotation(a.value("rotation").toDouble());
                element->mutable_stroke()->set_enable(isTrue(a.value("drawingStroke")));
                element->mutable_fill()->set_enable(n != u"RVShapeElement" || isTrue(a.value("drawingFill")));
                if (n == u"RVShapeElement") { if (QColor c = rgba(a.value("fillColor").toString()); c.isValid()) pro::setColor(element->mutable_fill()->mutable_color(), c); }
                else {
                    auto *m = element->mutable_fill()->mutable_media();
                    pro::newUuid(m->mutable_uuid());
                    setForeignFile(m->mutable_url(), a.value("source").toString());
                    auto *drawing = n == u"RVVideoElement" ? m->mutable_video()->mutable_drawing() : m->mutable_image()->mutable_drawing();
                    drawing->set_scale_behavior(a.value("scaleBehavior") == u"0" ? rv::data::Media::SCALE_BEHAVIOR_FIT : rv::data::Media::SCALE_BEHAVIOR_FILL);
                    drawing->set_flipped_horizontally(isTrue(a.value("flippedHorizontally")));
                    drawing->set_flipped_vertically(isTrue(a.value("flippedVertically")));
                }
            } else if (element && (n == u"NSColor" || n == u"NSNumber") && a.value("rvXMLDictionaryKey").startsWith(u"RVShapeElementStroke")) {
                const QString text = x.readElementText();
                if (n == u"NSNumber") element->mutable_stroke()->set_width(text.toDouble());
                else if (QColor c = rgba(text); c.isValid()) pro::setColor(element->mutable_stroke()->mutable_color(), c);
            } else if (n == u"RVMediaCue" && a.value("rvXMLIvarName") == u"backgroundMediaCue") {
                inMediaCue = true;
            } else if (inMediaCue && cue && (n == u"RVImageElement" || n == u"RVVideoElement")) {
                QString src = QUrl::fromPercentEncoding(a.value("source").toUtf8());
                auto *act = cue->add_actions();
                pro::newUuid(act->mutable_uuid());
                act->set_isenabled(true);
                act->set_type(rv::data::Action::ACTION_TYPE_MEDIA);
                auto *m = act->mutable_media();
                m->set_layer_type(rv::data::Action::LAYER_TYPE_BACKGROUND);
                pro::newUuid(m->mutable_element()->mutable_uuid());
                setForeignFile(m->mutable_element()->mutable_url(), a.value("source").toString());
                m->mutable_element()->mutable_metadata()->set_format(QFileInfo(src).suffix().toLower().toStdString());
                if (n == u"RVVideoElement") m->mutable_video(); else m->mutable_image();
            } else if (n == u"_-RVRect3D-_position" && element && a.value("width").toDouble() > 0 && a.value("height").toDouble() > 0) {   // versions 4 and 5
                auto *b = element->mutable_bounds();
                b->mutable_origin()->set_x(a.value("x").toDouble()); b->mutable_origin()->set_y(a.value("y").toDouble());
                b->mutable_size()->set_width(a.value("width").toDouble()); b->mutable_size()->set_height(a.value("height").toDouble());
            } else if (n == u"RVRect3D" && element) {
                const auto v = x.readElementText().remove('{').remove('}').split(' ', Qt::SkipEmptyParts);
                if (v.size() >= 5) {
                    auto *b = element->mutable_bounds();
                    b->mutable_origin()->set_x(v[0].toDouble()); b->mutable_origin()->set_y(v[1].toDouble());
                    b->mutable_size()->set_width(v[3].toDouble()); b->mutable_size()->set_height(v[4].toDouble());
                }
            } else if (n == u"NSString") {
                const QString ivar = a.value("rvXMLIvarName").toString();
                const QString text = x.readElementText();
                if (element && ivar == "RTFData") {
                    QByteArray r = QByteArray::fromBase64(text.toLatin1());
                    if (!r.isEmpty()) { element->mutable_text()->set_rtf_data(normalizeRtf(r).toStdString()); haveRtf = true; }
                } else if (element && ivar == "PlainText") {
                    plain = QString::fromUtf8(QByteArray::fromBase64(text.toLatin1())).replace("\r\n", "\n");
                } else if (arr && ivar.isEmpty()) {
                    setUuid(arr->add_group_identifiers(), text.trimmed());
                }
            } else if (n == u"RVSongArrangement") {
                arr = p.add_arrangements();
                setUuid(arr->mutable_uuid(), a.value("uuid").toString());
                arr->set_name(a.value("name").toString().toStdString());
                if (!selArr.isEmpty() && selArr.compare(a.value("uuid").toString(), Qt::CaseInsensitive) == 0) *p.mutable_selected_arrangement() = arr->uuid();
            }
        } else if (tok == QXmlStreamReader::EndElement) {
            if (n == u"RVTextElement" && element) {
                if (!haveRtf) element->mutable_text()->set_rtf_data(rtf::replaceText(QByteArray::fromStdString(element->text().rtf_data()), plain).toStdString());
                element = nullptr;
            } else if (!inMediaCue && (n == u"RVImageElement" || n == u"RVShapeElement" || n == u"RVVideoElement")) element = nullptr;
            else if (n == u"RVDisplaySlide") cue = nullptr;
            else if (n == u"RVSlideGrouping") group = nullptr;
            else if (n == u"RVSongArrangement") arr = nullptr;
            else if (n == u"RVMediaCue") inMediaCue = false;
        }
    }
    if (x.error() == QXmlStreamReader::PrematureEndOfDocumentError) {
        Notifications::instance()->post("import", QObject::tr("%1 is cut short: only the slides up to there were imported.").arg(name));
        return p.cues_size() > 0;
    }
    return !x.hasError();
}

// ---------------------------------------------------------------- text / reflow

struct Block { QString group; bool header = false; QString text; };

static const QString kEmptySlide = QStringLiteral("---");   // a slide without text (blank, or a picture only)

static QVector<Block> parseBlocks(const QString &text)
{
    QVector<Block> out;
    QString group;
    bool pendingHeader = false; // header seen, no slide yet
    QStringList cur;
    auto flush = [&] {
        if (cur.isEmpty()) return;
        out << Block{group, pendingHeader, cur.join('\n')};
        cur.clear();
        pendingHeader = false;
    };
    static const QRegularExpression header(R"(^\s*\[([^\[\]]*)\]\s*$)");
    for (const QString &raw : QString(text).replace("\r\n", "\n").split('\n')) {
        const QString line = raw.trimmed().isEmpty() ? QString() : raw;
        if (line.trimmed() == kEmptySlide) {
            flush();
            out << Block{group, pendingHeader, {}};
            pendingHeader = false;
        } else if (auto m = header.match(line); m.hasMatch()) {
            flush();
            if (pendingHeader) out << Block{group, true, {}}; // header with no text: one empty slide
            group = m.captured(1).trimmed();
            pendingHeader = true;
        } else if (line.isEmpty()) flush();
        else cur << line.trimmed();
    }
    flush();
    if (pendingHeader) out << Block{group, true, {}};
    return out;
}

QString reflowText(const Presentation &p)
{
    QStringList parts;
    QString lastGroup = "\x01";
    for (const auto &r : pro::slidesInOrder(p, QStringLiteral("-"))) {
        if (r.groupName != lastGroup && !(lastGroup == "\x01" && r.groupName.isEmpty())) parts << "[" + r.groupName + "]";
        lastGroup = r.groupName;
        const QString text = firstTextOf(p.cues(r.cueIndex)).replace(QRegularExpression("\n\\s*\n+"), "\n").trimmed();
        parts << (text.isEmpty() ? kEmptySlide : text) << QString();
    }
    while (!parts.isEmpty() && parts.last().isEmpty()) parts.removeLast();
    // header directly followed by its slide text: no blank line in between
    QString out;
    for (int i = 0; i < parts.size(); ++i) {
        out += parts[i];
        if (i + 1 < parts.size()) out += '\n';
    }
    return out;
}

static void freshIds(Cue &c)
{
    pro::newUuid(c.mutable_uuid());
    for (auto &a : *c.mutable_actions()) {
        pro::newUuid(a.mutable_uuid());
        if (a.has_slide() && a.slide().has_presentation()) {
            auto *s = a.mutable_slide()->mutable_presentation()->mutable_base_slide();
            pro::newUuid(s->mutable_uuid());
            for (auto &e : *s->mutable_elements()) pro::newUuid(e.mutable_element()->mutable_uuid());
        }
    }
}

static const QColor kPalette[] = {"#3E90DF", "#C93A3A", "#7D3AC9", "#3AC96B", "#C9A23A", "#3AC9C2", "#C93A8E"};

void applyReflow(Presentation &p, const QString &text, const ColorFor &colorFor)
{
    const QVector<Block> blocks = parseBlocks(text);
    QVector<int> existing;
    for (const auto &r : pro::slidesInOrder(p, QStringLiteral("-")))
        if (!existing.contains(r.cueIndex)) existing << r.cueIndex;

    QStringList cueIds; // in block order
    int templ = existing.isEmpty() ? -1 : existing.first();
    for (int i = 0; i < blocks.size(); ++i) {
        int ci;
        if (i < existing.size()) ci = templ = existing[i];
        else if (templ >= 0) {
            Cue c = p.cues(templ);
            freshIds(c);
            *p.add_cues() = c;
            ci = p.cues_size() - 1;
        } else ci = pro::addTextSlide(p, QString());
        Cue *cue = p.mutable_cues(ci);
        if (auto *t = firstText(cue)) {
            const QByteArray old = QByteArray::fromStdString(t->rtf_data());
            if (rtf::toPlainText(old) != blocks[i].text) t->set_rtf_data(rtf::replaceText(old, blocks[i].text).toStdString());
        }
        cueIds << pro::uuid(cue->uuid());
    }
    // delete leftovers
    QSet<QString> keep(cueIds.begin(), cueIds.end());
    for (int i = p.cues_size() - 1; i >= 0; --i)
        if (existing.contains(i) && !keep.contains(pro::uuid(p.cues(i).uuid()))) p.mutable_cues()->DeleteSubrange(i, 1);

    // rebuild groups by name, keeping ids/colours of existing ones
    for (auto &g : *p.mutable_cue_groups()) g.clear_cue_identifiers();
    auto groupNamed = [&](const QString &name) -> Presentation::CueGroup * {
        for (auto &g : *p.mutable_cue_groups())
            if (QString::fromStdString(g.group().name()) == name) return &g;
        auto *g = p.add_cue_groups();
        pro::newUuid(g->mutable_group()->mutable_uuid());
        g->mutable_group()->set_name(name.toStdString());
        QColor c = colorFor ? colorFor(name) : QColor();
        pro::setColor(g->mutable_group()->mutable_color(), c.isValid() ? c : kPalette[(p.cue_groups_size() - 1) % 7]);
        return g;
    };
    // slides without a group are shown after all the groups: between groups they get a nameless one, to stay where they are
    const bool grouped = std::any_of(blocks.begin(), blocks.end(), [](const Block &b) { return !b.group.isEmpty(); });
    int nameless = -1;
    for (int i = 0; i < blocks.size(); ++i)
        if (blocks[i].group.isEmpty()) {
            if (!grouped) continue;
            if (!i || !blocks[i - 1].group.isEmpty()) { pro::newUuid(p.add_cue_groups()->mutable_group()->mutable_uuid()); nameless = p.cue_groups_size() - 1; }
            p.mutable_cue_groups(nameless)->add_cue_identifiers()->set_string(cueIds[i].toStdString());
        } else groupNamed(blocks[i].group)->add_cue_identifiers()->set_string(cueIds[i].toStdString());
    QSet<QString> dropped;
    for (int i = p.cue_groups_size() - 1; i >= 0; --i)
        if (p.cue_groups(i).cue_identifiers_size() == 0) { dropped << pro::uuid(p.cue_groups(i).group().uuid()); p.mutable_cue_groups()->DeleteSubrange(i, 1); }
    for (auto &a : *p.mutable_arrangements()) {
        auto *ids = a.mutable_group_identifiers();
        for (int i = ids->size() - 1; i >= 0; --i)
            if (dropped.contains(pro::uuid(ids->Get(i)))) ids->DeleteSubrange(i, 1);
    }
}

Presentation fromText(const QString &name, const QString &text, const ColorFor &colorFor)
{
    Presentation p = pro::newPresentation(name);
    applyReflow(p, text, colorFor);
    return p;
}

QString decodeText(const QByteArray &data)
{
    if (const auto marked = QStringConverter::encodingForData(data)) return QStringDecoder(*marked)(data);
    QStringDecoder utf8(QStringDecoder::Utf8);
    const QString text = utf8(data);
    if (!utf8.hasError()) return text;
    static const char16_t cp1252[] = u"\u20AC\u0081\u201A\u0192\u201E\u2026\u2020\u2021\u02C6\u2030\u0160\u2039\u0152\u008D\u017D\u008F"
                                     u"\u0090\u2018\u2019\u201C\u201D\u2022\u2013\u2014\u02DC\u2122\u0161\u203A\u0153\u009D\u017E\u0178";
    QString out = QString::fromLatin1(data);
    for (QChar &c : out) if (c.unicode() >= 0x80 && c.unicode() < 0xA0) c = QChar(cp1252[c.unicode() - 0x80]);
    return out;
}

// The title above and the credits below the lyrics of a SongSelect text file, taken out of its lines:
//   Author | Author / CCLI Song # 123 / (c) 2006 Publisher / For use solely with... / CCLI License # 456
static rv::data::Presentation::CCLI takeSongSelect(QStringList &lines, const std::function<bool(const QString &)> &isSection)
{
    static const QRegularExpression song(R"(^\s*CCLI Song\s*(?:#|No\.?|Number:?)\s*(\d+))", QRegularExpression::CaseInsensitiveOption),
        copyright(R"(^(?:\x{00A9}|\(c\)|copyright)\s*(?:\x{00A9}\s*)?((?:\d{4}[\s,]*)*)(.*)$)", QRegularExpression::CaseInsensitiveOption),
        legal(R"(^(for use solely|all rights reserved|note: reproduction|www\.ccli|ccli licen[cs]e))", QRegularExpression::CaseInsensitiveOption);
    rv::data::Presentation::CCLI out;
    qsizetype at = lines.indexOf(song);
    if (at < 0) return out;
    out.set_song_number(song.match(lines[at]).captured(1).toUInt());
    auto blank = [&](qsizetype i) { return i < 0 || i >= lines.size() || lines[i].trimmed().isEmpty(); };
    if (!blank(at - 1) && blank(at - 2)) --at;   // the authors may come first
    QStringList authors, publishers;
    for (const QString &l : lines.mid(at)) {
        const QString t = l.trimmed();
        if (t.isEmpty() || song.match(t).hasMatch() || legal.match(t).hasMatch()) continue;
        if (const auto c = copyright.match(t); c.hasMatch()) {
            if (!out.copyright_year()) out.set_copyright_year(c.captured(1).left(4).toUInt());
            publishers << c.captured(2).trimmed();
        } else if (publishers.isEmpty()) authors << t;
    }
    out.set_author(authors.join(", ").replace(" | ", ", ").toStdString());
    out.set_publisher(publishers.join("; ").toStdString());
    lines = lines.mid(0, at);
    qsizetype first = 0;
    while (first < lines.size() && blank(first)) ++first;
    qsizetype next = first + 1;
    while (next < lines.size() && blank(next)) ++next;
    if (next < lines.size() && !isSection(lines[first]) && isSection(lines[next])) {
        out.set_song_title(lines[first].trimmed().toStdString());
        lines = lines.mid(next);
    }
    return out;
}

Presentation fromSongText(const QString &name, const QString &text, const QStringList &groups, const ColorFor &colorFor)
{
    static const QRegularExpression marked(R"(^\s*\[[^\[\]]*\]\s*$)", QRegularExpression::MultilineOption);
    static const QRegularExpression section(R"(^(verse|chorus|pre-?\s?chorus|bridge|tag|intro|outro|ending|interlude|vamp|refrain|estrofa|verso|coro|pre-?\s?coro|estribillo|puente)(\s*\d+)?\s*:?$)",
                                            QRegularExpression::CaseInsensitiveOption);
    QStringList lines = QString(text).replace("\r\n", "\n").replace('\r', '\n').split('\n');
    const rv::data::Presentation::CCLI ccli = takeSongSelect(lines, [&](const QString &l) { return marked.match(l).hasMatch() || section.match(l.trimmed()).hasMatch() || groups.contains(l.trimmed(), Qt::CaseInsensitive); });
    if (!text.contains(marked))
        for (QString &l : lines) {
            QString t = l.trimmed();
            if (!section.match(t).hasMatch() && !groups.contains(t, Qt::CaseInsensitive)) continue;
            if (t.endsWith(':')) t.chop(1);
            l = "[" + t.trimmed() + "]";
        }

    struct Section { QString name; QStringList slides; };
    QList<Section> all;
    for (const Block &b : parseBlocks(lines.join('\n'))) {
        if (all.isEmpty() || b.header) all << Section{b.group, {}};
        all.last().slides << (b.text.isEmpty() ? kEmptySlide : b.text);
    }
    const bool loose = !all.isEmpty() && all.first().name.isEmpty();   // an arrangement has no place for slides without a group
    QHash<QString, QStringList> known;
    QStringList order, parts;
    bool again = false;
    for (Section &s : all) {
        const QString base = s.name;
        for (int i = 2; !base.isEmpty() && known.contains(s.name.toLower()); ++i) {
            if (s.slides == QStringList{kEmptySlide}) s.slides = known[s.name.toLower()];
            if (!loose && known[s.name.toLower()] == s.slides) break;
            s.name = QString("%1 %2").arg(base).arg(i);
        }
        order << s.name.toLower();
        if (!s.name.isEmpty() && known.contains(s.name.toLower())) { again = true; continue; }
        known.insert(s.name.toLower(), s.slides);
        if (!s.name.isEmpty() || !parts.isEmpty()) parts << "[" + s.name + "]";   // [] ends a group
        parts << s.slides.join("\n\n") << QString();
    }
    static const QRegularExpression number("\\s*\\d+$");
    Presentation p = fromText(name, parts.join('\n'), [&](const QString &g) {   // "Verse 7" looks like "Verse 1"
        QColor c = colorFor ? colorFor(g) : QColor();
        const QString plain = QString(g).remove(number);
        for (const QString &like : {plain, plain + " 1"}) if (colorFor && !c.isValid()) c = colorFor(like);
        return c;
    });
    if (ccli.song_number()) *p.mutable_ccli() = ccli;
    if (!again) return p;
    auto *a = p.add_arrangements();
    pro::newUuid(a->mutable_uuid());
    a->set_name(LibraryOps::tr("Song Order").toStdString());
    for (const QString &n : std::as_const(order))
        for (const auto &g : p.cue_groups()) if (QString::fromStdString(g.group().name()).toLower() == n) { *a->add_group_identifiers() = g.group().uuid(); break; }
    *p.mutable_selected_arrangement() = a->uuid();
    return p;
}

// ---------------------------------------------------------------- PowerPoint

// Text boxes, shapes and pictures at their places and in their order, with first-run font size, colour and alignment,
// picture or solid backgrounds, speaker notes and transitions.
// ponytail: no tables, charts, connectors, freeforms or animations; draw them as pictures from a renderer if they are ever needed.
namespace {
using ThemeColors = QHash<QString, QColor>;   // "accent1" and also, through the master's map, "tx1"
// How the paragraphs of one level look: a shape, its layout, its master and the master's own styles each say a part of it
struct Level {
    double points = 0, left = -1, indent = 0;   // left < 0: not said
    int bold = -1, italic = -1;
    QColor color;
    QString align, bullet;                      // bullet: "none", "#" and a kind of number, or the sign itself
    void from(const Level &up)
    {
        if (points <= 0) points = up.points;
        if (left < 0) { left = up.left; indent = up.indent; }
        if (bold < 0) bold = up.bold;
        if (italic < 0) italic = up.italic;
        if (!color.isValid()) color = up.color;
        if (align.isEmpty()) align = up.align;
        if (bullet.isEmpty()) bullet = up.bullet;
    }
};
using Levels = std::array<Level, 9>;
struct Outline { QPainterPath path; bool fill = true, line = true; };   // in parts of the box, 0 to 1
struct Shape {
    QVector<Outline> outlines;       // of a freeform
    bool picture = false, bold = false, noFill = false, noLine = false, flipH = false, flipV = false, flatX = false, flatY = false;
    QRectF box;
    QString text, embed, holder, index, align, geometry;
    QHash<QString, double> adjust;   // of the geometry: "adj" -> value
    double size = 0, lineWidth = 0, rotation = 0;
    QColor color, fill, line, styleText;
    struct Run { int from, size; double points = 0; int bold = -1, italic = -1; bool underline = false; QColor color; };   // what a run says itself
    struct Para { int from, size, level = 0; Level own; double spacing = 0; };   // 1 = single
    QVector<Run> runs;
    QVector<Para> paras;
    double scale = 1, tighter = 0;   // the text was made smaller to fit
    Levels levels;
    QString anchor;
};
struct Sheet { QVector<Shape> shapes; QColor background; QString backgroundImage; QVariantMap transition; Levels title, body; };   // images are relationship ids
constexpr int kMaxShapes = 400;                                                                                // per slide
constexpr int kMaxPoints = 20000;                                                                              // per freeform

// id -> part. byType: the last word of the type ("slideLayout") -> part
QHash<QString, QString> relations(const QHash<QString, QByteArray> &parts, const QString &part, QHash<QString, QString> *byType = nullptr)
{
    QHash<QString, QString> out;
    const QString dir = part.section('/', 0, -2);
    QXmlStreamReader x(parts.value(dir + "/_rels/" + part.section('/', -1) + ".rels"));
    while (!x.atEnd()) {
        if (x.readNext() != QXmlStreamReader::StartElement || x.name() != u"Relationship") continue;
        const auto a = x.attributes();
        if (a.value("TargetMode") == u"External") continue;
        const QString t = a.value("Target").toString(), target = t.startsWith('/') ? t.mid(1) : QDir::cleanPath(dir + "/" + t);
        out.insert(a.value("Id").toString(), target);
        if (byType) byType->insert(a.value("Type").toString().section('/', -1), target);
    }
    return out;
}

bool isColor(QStringView n) { return n == u"srgbClr" || n == u"schemeClr" || n == u"sysClr" || n == u"prstClr"; }

// the colour element that x is at, with the changes in it; leaves x at its end
QColor readColor(QXmlStreamReader &x, const ThemeColors &theme)
{
    const QString val = x.attributes().value("val").toString();
    QColor c = x.name() == u"srgbClr" ? QColor::fromString("#" + val.left(6)) : x.name() == u"schemeClr" ? theme.value(val)
             : x.name() == u"sysClr" ? QColor::fromString("#" + x.attributes().value("lastClr").toString().left(6)) : QColor::fromString(val);
    while (x.readNextStartElement()) {
        const float v = float(std::clamp(x.attributes().value("val").toDouble() / 100000, 0.0, 10.0));
        if (c.isValid()) {
            float h, s, l, a;
            c.getHslF(&h, &s, &l, &a);
            auto light = [&](float to) { c = QColor::fromHslF(std::max(h, 0.f), s, std::clamp(to, 0.f, 1.f), a); };
            if (x.name() == u"alpha") c.setAlphaF(std::min(v, 1.f));
            else if (x.name() == u"lumMod" || x.name() == u"shade") light(l * v);   // shade and tint only come near
            else if (x.name() == u"lumOff") light(l + float(x.attributes().value("val").toDouble() / 100000));
            else if (x.name() == u"tint") light(1 - (1 - l) * std::min(v, 1.f));
        }
        x.skipCurrentElement();
    }
    return c;
}

ThemeColors themeColors(const QByteArray &theme, const QByteArray &master)
{
    ThemeColors out;
    bool in = false;
    for (QXmlStreamReader x(theme); !x.atEnd();) {
        const auto tok = x.readNext();
        if (x.name() == u"clrScheme") { in = tok == QXmlStreamReader::StartElement; if (!in) break; continue; }
        if (!in || tok != QXmlStreamReader::StartElement) continue;
        const QString name = x.name().toString();
        while (x.readNextStartElement()) if (isColor(x.name())) out.insert(name, readColor(x, {})); else x.skipCurrentElement();
    }
    ThemeColors mapped = out;
    for (const auto &[to, from] : {std::pair{"bg1", "lt1"}, {"tx1", "dk1"}, {"bg2", "lt2"}, {"tx2", "dk2"}}) mapped.insert(to, out.value(from));
    for (QXmlStreamReader x(master); !x.atEnd();)
        if (x.readNext() == QXmlStreamReader::StartElement && x.name() == u"clrMap")
            for (const auto &a : x.attributes()) mapped.insert(a.name().toString(), out.value(a.value().toString()));
    return mapped;
}

// The transition element that x is at as one of ours, {} if we have no equal (ECMA-376 part 1, 19.5; [MS-PPTX] 2.2 for the
// newer ones). Leaves x at its end.
QVariantMap readTransition(QXmlStreamReader &x)
{
    static const QHash<QString, const char *> same{{"cut", "cut"}, {"fade", "dissolve"}, {"push", "push"}, {"wipe", "wipe"}, {"cover", "moveIn"},
        {"pull", "reveal"}, {"circle", "iris"}, {"flip", "flip"}, {"prism", "cube"}, {"doors", "doorway"}, {"ripple", "ripple"}};
    static const QHash<QString, QString> dirs{{"", "left"}, {"l", "left"}, {"r", "right"}, {"u", "up"}, {"d", "down"}};   // the way it moves, as ours
    double seconds = 0.5;
    if (const auto spd = x.attributes().value("spd"); spd == u"slow") seconds = 1; else if (spd == u"med") seconds = 0.75;
    for (const auto &a : x.attributes()) if (a.name() == u"dur") seconds = std::clamp(a.value().toDouble() / 1000, 0.0, 60.0);
    QVariantMap out;
    while (x.readNextStartElement()) {
        const auto a = x.attributes();
        const QString n = x.name().toString(), dir = a.value("dir").toString();
        auto on = [&](const char *k) { return isTrue(a.value(QLatin1String(k))); };
        const bool other = on("isContent") || on("isInverted");   // a prism turned into something else
        if (out.isEmpty() && same.contains(n) && dirs.contains(dir) && !other) {
            out = Transitions::make(n == u"fade" && on("thruBlk") ? QStringLiteral("fade") : QString(same[n]), seconds, dirs[dir]);
        }
        x.skipCurrentElement();
    }
    return out;
}

// Signs of the symbol fonts, by the letter they stand on
QString bulletSign(const QString &c)
{
    if (c.isEmpty() || c[0].isSpace()) return QStringLiteral("none");
    static const QHash<char16_t, char16_t> signs{{u'\u00a7', u'\u25aa'}, {u'\u00d8', u'\u27a2'}, {u'\u00fc', u'\u2713'}, {u'\u00b7', u'\u2022'}, {u'q', u'\u2751'}, {u'v', u'\u2756'}, {u'o', u'\u25cb'}};
    const char16_t one = c[0].unicode() >= 0xf000 && c[0].unicode() < 0xf100 ? char16_t(c[0].unicode() - 0xf000) : c[0].unicode();
    return signs.contains(one) ? QString(QChar(signs[one])) : one != c[0].unicode() ? QStringLiteral("\u2022") : c.left(4);
}
// "arabicPeriod" and 3 -> "3."
QString numberSign(const QString &kind, int n)
{
    QString t = QString::number(n);
    if (kind.startsWith("alpha")) { t.clear(); for (int i = n; i > 0; i = (i - 1) / 26) t.prepend(QChar(u'a' + (i - 1) % 26)); }
    else if (kind.startsWith("roman")) {
        static const std::pair<int, const char *> r[] = {{1000, "m"}, {900, "cm"}, {500, "d"}, {400, "cd"}, {100, "c"}, {90, "xc"}, {50, "l"}, {40, "xl"}, {10, "x"}, {9, "ix"}, {5, "v"}, {4, "iv"}, {1, "i"}};
        t.clear();
        for (const auto &[v, s] : r) while (n >= v) { t += s; n -= v; }
    }
    if (kind.contains("Uc")) t = t.toUpper();
    return kind.endsWith("ParenBoth") ? "(" + t + ")" : kind.endsWith("ParenR") ? t + ")" : kind.endsWith("Plain") ? t : t + ".";
}

double percent(QStringView v) { return v.endsWith(u'%') ? v.chopped(1).toDouble() / 100 : v.toDouble() / 100000; }

// a length, a place or an angle; toDouble() also reads "nan" and "inf"
double number(QStringView v, bool *ok = nullptr)
{
    const double d = v.toDouble(ok);
    return std::isfinite(d) ? std::clamp(d, -1e10, 1e10) : 0;
}

// a:custGeom; leaves x at its end. A path with something we cannot follow (a formula for a place) is left out.
QVector<Outline> readOutlines(QXmlStreamReader &x, const QSizeF &box)
{
    QVector<Outline> out;
    int points = 0;
    while (x.readNextStartElement()) {
        if (x.name() != u"pathLst") { x.skipCurrentElement(); continue; }
        while (x.readNextStartElement()) {   // a:path
            const auto a = x.attributes();
            const double w = a.hasAttribute("w") ? number(a.value("w")) : box.width(), h = a.hasAttribute("h") ? number(a.value("h")) : box.height();
            Outline o;
            o.fill = a.value("fill") != u"none";
            o.line = !a.hasAttribute("stroke") || isTrue(a.value("stroke"));
            bool good = true;
            auto part = [](double v, double of) { return of > 0 ? std::clamp(v / of, -100.0, 100.0) : 0.5; };
            while (x.readNextStartElement()) {
                const QString step = x.name().toString();
                const auto s = x.attributes();
                QVector<QPointF> p;
                while (x.readNextStartElement()) {
                    bool okX = false, okY = false;
                    const double px = number(x.attributes().value("x"), &okX), py = number(x.attributes().value("y"), &okY);
                    good = good && okX && okY;
                    if (p.size() < 3) p << QPointF(part(px, w), part(py, h));
                    x.skipCurrentElement();
                }
                if (!good || ++points > kMaxPoints) continue;
                if (step == u"moveTo" && p.size() == 1) o.path.moveTo(p[0]);
                else if (step == u"lnTo" && p.size() == 1) o.path.lineTo(p[0]);
                else if (step == u"quadBezTo" && p.size() == 2) o.path.quadTo(p[0], p[1]);
                else if (step == u"cubicBezTo" && p.size() == 3) o.path.cubicTo(p[0], p[1], p[2]);
                else if (step == u"close") o.path.closeSubpath();
                else good = false;
            }
            if (good && o.path.elementCount() > 1) out << o;
        }
    }
    return out;
}

// What a pPr, a lvl1pPr... or a child of one says about its level
void readLevel(const QXmlStreamAttributes &a, Level &l)
{
    if (a.hasAttribute("algn")) l.align = a.value("algn").toString();
    if (a.hasAttribute("marL")) { l.left = std::clamp(a.value("marL").toDouble(), 0.0, 51206400.0); l.indent = a.value("indent").toDouble(); }
}
bool readBullet(QStringView n, const QXmlStreamAttributes &a, Level &l)
{
    if (n == u"buNone") l.bullet = QStringLiteral("none");
    else if (n == u"buChar") l.bullet = bulletSign(a.value("char").toString());
    else if (n == u"buAutoNum") l.bullet = "#" + a.value("type").toString();
    else if (n == u"buBlip") l.bullet = QStringLiteral("\u2022");
    else return false;
    return true;
}

// a:lstStyle, p:titleStyle, p:bodyStyle; leaves x at its end
Levels readLevels(QXmlStreamReader &x, const ThemeColors &theme)
{
    Levels out;
    while (x.readNextStartElement()) {
        const QString name = x.name().toString();   // lvl1pPr
        const int at = name.startsWith("lvl") && name.endsWith("pPr") ? name.mid(3, 1).toInt() - 1 : -1;
        if (at < 0 || at > 8) { x.skipCurrentElement(); continue; }
        Level &l = out[at];
        readLevel(x.attributes(), l);
        while (x.readNextStartElement()) {
            const auto a = x.attributes();
            if (readBullet(x.name(), a, l) || x.name() != u"defRPr") { x.skipCurrentElement(); continue; }
            l.points = a.value("sz").toDouble() / 100;
            if (a.hasAttribute("b")) l.bold = isTrue(a.value("b"));
            if (a.hasAttribute("i")) l.italic = isTrue(a.value("i"));
            while (x.readNextStartElement()) {
                if (x.name() != u"solidFill") { x.skipCurrentElement(); continue; }
                while (x.readNextStartElement()) if (isColor(x.name())) l.color = readColor(x, theme); else x.skipCurrentElement();
            }
        }
    }
    return out;
}

Sheet readSheet(const QByteArray &xml, const ThemeColors &theme = {})
{
    static const QString relNs = QStringLiteral("http://schemas.openxmlformats.org/officeDocument/2006/relationships");
    struct Group { double sx = 1, sy = 1, dx = 0, dy = 0; QRectF outer, inner; };
    Sheet out;
    QVector<Group> groups{{}};
    Shape s;
    QStringList paras, rows, cells;
    QString para;
    int before = 0;                  // characters of the paragraphs before this one
    Shape::Run run{}; Shape::Para look{};
    QColor styleFill, styleLine, styleText;
    enum { None, Fill, Line, Font } ref = None;   // inside <p:style>
    bool inShape = false, inBackground = false, inRun = false, inLine = false, inText = false, inStyle = false, groupProps = false;
    QXmlStreamReader x(xml);
    while (!x.atEnd()) {
        const auto tok = x.readNext();
        const auto n = x.name();
        if (tok == QXmlStreamReader::StartElement) {
            const auto a = x.attributes();
            if (n == u"sp" || n == u"cxnSp" || n == u"pic" || n == u"graphicFrame") {   // the last: a table, or a chart, which has no text here
                rows.clear(); cells.clear();
                s = {}; s.picture = n == u"pic"; if (n == u"cxnSp") s.geometry = QStringLiteral("line"); inShape = true; paras.clear(); para.clear(); before = 0;
                styleFill = styleLine = styleText = QColor();   // {} would be Qt::color0
            }
            else if (n == u"tcPr" || n == u"tblPr") x.skipCurrentElement();   // borders and fills of cells
            else if (n == u"effectLst" || n == u"effectDag" || n == u"scene3d" || n == u"sp3d" || n == u"extLst") x.skipCurrentElement();   // a shadow has colours too
            else if (n == u"transition") { const QVariantMap t = readTransition(x); if (out.transition.isEmpty()) out.transition = t; }   // else its fallback
            else if (n == u"bg") inBackground = true;
            else if (n == u"grpSp") groups << groups.last();
            else if (n == u"grpSpPr") { groupProps = groups.size() > 1; groups.last().outer = groups.last().inner = {}; }
            else if (n == u"txBody") inText = true;
            else if (n == u"style") inStyle = true;
            else if (inStyle && (n == u"fillRef" || n == u"lnRef")) ref = a.value("idx") == u"0" ? None : n == u"lnRef" ? Line : Fill;
            else if (inStyle && n == u"fontRef") ref = Font;
            else if (n == u"ln") { inLine = true; if (inShape && !inText) s.lineWidth = std::clamp(number(a.value("w")), 0.0, 20116800.0); }
            else if (n == u"noFill" && inShape && !inText) (inLine ? s.noLine : s.noFill) = true;
            else if (n == u"ph") { s.holder = a.value("type").toString(); s.index = a.value("idx").toString(); }
            else if (n == u"xfrm" && inShape) { s.rotation = number(a.value("rot")) / 60000; s.flipH = isTrue(a.value("flipH")); s.flipV = isTrue(a.value("flipV")); }
            else if (n == u"prstGeom" && inShape) s.geometry = a.value("prst").toString();
            else if (n == u"custGeom" && inShape) { s.geometry = QStringLiteral("custom"); s.outlines = readOutlines(x, s.box.size()); }
            else if (n == u"gd" && inShape && a.value("fmla").startsWith(u"val ")) s.adjust.insert(a.value("name").toString(), number(a.value("fmla").mid(4)));
            else if (n == u"off" || n == u"chOff") {
                const QPointF p(number(a.value("x")), number(a.value("y")));
                if (inShape) s.box.moveTopLeft(p);
                else if (groupProps) (n == u"off" ? groups.last().outer : groups.last().inner).moveTopLeft(p);
            } else if ((n == u"ext" || n == u"chExt") && a.hasAttribute("cx")) {
                const QSizeF z(number(a.value("cx")), number(a.value("cy")));
                if (inShape) s.box.setSize(z);
                else if (groupProps) (n == u"ext" ? groups.last().outer : groups.last().inner).setSize(z);
            }
            else if (n == u"blip") { const QString id = a.value(relNs, "embed").toString(); if (inBackground) out.backgroundImage = id; else if (inShape) s.embed = id; }
            else if (n == u"r") { inRun = true; run = {}; }
            else if (n == u"p" && inText) look = {};
            else if (n == u"lstStyle" && inShape) s.levels = readLevels(x, theme);
            else if (n == u"titleStyle") out.title = readLevels(x, theme);
            else if (n == u"bodyStyle") out.body = readLevels(x, theme);
            else if (n == u"bodyPr" && inShape) s.anchor = a.value("anchor").toString();
            else if (inText && !inRun && readBullet(n, a, look.own)) {}
            else if (n == u"normAutofit" && inShape) { if (a.hasAttribute("fontScale")) s.scale = std::clamp(percent(a.value("fontScale")), 0.1, 1.0); s.tighter = std::clamp(percent(a.value("lnSpcReduction")), 0.0, 0.8); }
            else if (n == u"lnSpc" && inText) while (x.readNextStartElement()) { if (x.name() == u"spcPct") look.spacing = percent(x.attributes().value("val")); x.skipCurrentElement(); }
            else if (n == u"highlight") x.skipCurrentElement();   // not the colour of the letters
            else if (n == u"rPr" && inRun) { if (s.size <= 0) { s.size = a.value("sz").toDouble() / 100; s.bold = a.value("b") == u"1"; }
                run.points = a.value("sz").toDouble() / 100; if (a.hasAttribute("b")) run.bold = isTrue(a.value("b")); if (a.hasAttribute("i")) run.italic = isTrue(a.value("i")); run.underline = a.hasAttribute("u") && a.value("u") != u"none"; }
            else if (n == u"pPr") { readLevel(a, look.own); look.level = std::clamp(a.value("lvl").toInt(), 0, 8); if (s.align.isEmpty()) s.align = look.own.align; }
            else if (isColor(n)) {
                const QColor c = readColor(x, theme);
                auto first = [&c](QColor &to) { if (!to.isValid()) to = c; };   // of a gradient, its first colour
                if (inBackground) first(out.background);
                else if (inText) { if (inRun && !inLine) { first(s.color); first(run.color); } }
                else if (inStyle) { if (ref != None) first(ref == Fill ? styleFill : ref == Line ? styleLine : styleText); }
                else if (inShape) first(inLine ? s.line : s.fill);
            }
            else if (n == u"t") {
                run.from = before + int(para.size());
                para += x.readElementText();
                run.size = before + int(para.size()) - run.from;
                if (inRun && run.size) s.runs << run;
            }
            else if (n == u"br") para += '\n';
        } else if (tok == QXmlStreamReader::EndElement) {
            if (n == u"r") inRun = false;
            else if (n == u"ln") inLine = false;
            else if (n == u"bg") inBackground = false;
            else if (n == u"txBody") inText = false;
            else if (n == u"style") { inStyle = false; ref = None; }
            else if (n == u"p" && x.namespaceUri().endsWith(u"drawingml/2006/main")) {
                look.from = before; look.size = int(para.size());
                s.paras << look;
                before += look.size + 1;
                paras << para; para.clear();
            }
            else if (n == u"grpSpPr" && groupProps) {
                groupProps = false;
                Group &g = groups.last();
                const Group up = groups[groups.size() - 2];
                if (g.inner.width() > 0 && g.inner.height() > 0) {
                    const double kx = g.outer.width() / g.inner.width(), ky = g.outer.height() / g.inner.height();
                    g.sx = up.sx * kx; g.sy = up.sy * ky;
                    g.dx = up.dx + up.sx * (g.outer.x() - g.inner.x() * kx); g.dy = up.dy + up.sy * (g.outer.y() - g.inner.y() * ky);
                }
            }
            else if (n == u"grpSp" && groups.size() > 1) groups.removeLast();
            else if (n == u"tc") { cells << paras.join(' ').simplified(); paras.clear(); }
            else if (n == u"tr") { cells.removeAll({}); rows << cells.join("   "); cells.clear(); }
            else if (n == u"sp" || n == u"cxnSp" || n == u"pic" || n == u"graphicFrame") {
                inShape = false;
                const QString all = (n == u"graphicFrame" ? rows : paras).join('\n');
                s.text = all.trimmed();   // ponytail: a table is one text box, a line for each row
                if (n == u"graphicFrame") { s.runs.clear(); s.paras.clear(); }
                const int cut = int(std::find_if_not(all.begin(), all.end(), [](QChar c) { return c.isSpace(); }) - all.begin());
                for (auto &r : s.runs) r.from -= cut;
                for (auto &r : s.paras) r.from -= cut;
                s.styleText = styleText;
                if (!s.fill.isValid()) s.fill = styleFill;
                if (!s.line.isValid()) s.line = styleLine;
                if (!s.color.isValid()) s.color = styleText;
                if (s.noFill) s.fill = QColor();
                if (s.noLine) s.line = QColor();
                const Group &g = groups.last();
                if ((s.geometry == u"line" || s.geometry == u"custom" || s.geometry.contains(u"Connector")) && (s.box.width() > 0 || s.box.height() > 0)) {   // a level line has no height: a thin box around it
                    const double w = std::max(s.box.width(), 6350.0), h = std::max(s.box.height(), 6350.0);
                    s.flatX = s.box.width() <= 0; s.flatY = s.box.height() <= 0;
                    s.box = QRectF(s.box.x() - (s.flatX ? w / 2 : 0), s.box.y() - (s.flatY ? h / 2 : 0), s.flatX ? w : s.box.width(), s.flatY ? h : s.box.height());
                }
                if (s.box.isValid()) s.box = QRectF(g.dx + s.box.x() * g.sx, g.dy + s.box.y() * g.sy, s.box.width() * g.sx, s.box.height() * g.sy);
                for (double v : {s.box.x(), s.box.y(), s.box.width(), s.box.height()}) if (!(std::abs(v) <= 1e10)) { s.box = {}; break; }   // groups in groups
                if (out.shapes.size() < kMaxShapes) out.shapes << s;
            }
        }
    }
    return out;
}

// Lines, and shapes that we have no equal for, as PowerPoint draws them (ECMA-376, presetShapeDefinitions.xml)
QVector<Outline> outlinesOf(const Shape &sh)
{
    const QString &g = sh.geometry;
    if (g == u"custom") return sh.outlines;
    const double w = sh.box.width(), h = sh.box.height(), side = std::min(w, h);
    if (!(side > 0)) return {};
    auto adj = [&](const char *name, double normal) { return std::max(0.0, sh.adjust.value(name, normal)) / 100000; };
    const bool connector = g.startsWith(u"bentConnector") || g.startsWith(u"curvedConnector");
    if (connector || g == u"line" || g == u"straightConnector1") {
        const QPointF a(sh.flatX ? 0.5 : 0, sh.flatY ? 0.5 : 0), b(sh.flatX ? 0.5 : 1, sh.flatY ? 0.5 : 1);
        const double mid = std::clamp(sh.adjust.value("adj1", 50000) / 100000, -100.0, 100.0);
        Outline o{QPainterPath(a), false, true};
        if (g == u"bentConnector2") o.path.lineTo(b.x(), a.y());
        else if (g == u"bentConnector3" && !sh.flatX) { o.path.lineTo(mid, a.y()); o.path.lineTo(mid, b.y()); }
        if (g == u"curvedConnector3" && !sh.flatX) o.path.cubicTo(QPointF(mid, a.y()), QPointF(mid, b.y()), b);
        else o.path.lineTo(b);   // ponytail: connectors with more bends are straight
        return {o};
    }
    QPolygonF p;
    if (g == u"triangle") { if (const double x = std::min(adj("adj", 50000), 1.0); std::abs(x - 0.5) > 0.001) p = {{x, 0}, {1, 1}, {0, 1}}; }
    else if (g == u"parallelogram") { const double x = std::min(adj("adj", 25000) * side / w, 1.0); p = {{0, 1}, {x, 0}, {1, 0}, {1 - x, 1}}; }
    else if (g == u"trapezoid") { const double x = std::min(adj("adj", 25000) * side / w, 0.5); p = {{0, 1}, {x, 0}, {1 - x, 0}, {1, 1}}; }
    else if (g == u"pentagon") p = {{0.5, 0}, {1, 0.382}, {0.809, 1}, {0.191, 1}, {0, 0.382}};
    else if (g == u"hexagon") { const double x = std::min(adj("adj", 25000) * side / w, 0.5); p = {{0, 0.5}, {x, 0}, {1 - x, 0}, {1, 0.5}, {1 - x, 1}, {x, 1}}; }
    else if (g == u"chevron" || g == u"homePlate") {
        const double x = std::min(adj("adj", 50000) * side / w, 1.0);
        p = {{0, 0}, {1 - x, 0}, {1, 0.5}, {1 - x, 1}, {0, 1}};
        if (g == u"chevron") p << QPointF(x, 0.5);
    } else if (g == u"rightArrow" || g == u"leftArrow" || g == u"upArrow" || g == u"downArrow") {
        const bool upright = g == u"upArrow" || g == u"downArrow";
        const double x = 1 - std::min(adj("adj2", 50000) * side / (upright ? h : w), 1.0), y = std::min(adj("adj1", 50000), 1.0) / 2;
        p = {{0, 0.5 - y}, {x, 0.5 - y}, {x, 0}, {1, 0.5}, {x, 1}, {x, 0.5 + y}, {0, 0.5 + y}};
        for (QPointF &q : p) {
            if (g == u"leftArrow" || g == u"upArrow") q.setX(1 - q.x());
            if (upright) q = q.transposed();
        }
    }
    if (p.isEmpty()) return {};
    Outline o;
    o.path.addPolygon(p);
    o.path.closeSubpath();
    return {o};
}

struct Piece { QVector<rv::data::Graphics::Path::BezierPoint> points; bool closed = false; };   // a path of ours is one piece
QVector<Piece> piecesOf(const QPainterPath &path)
{
    QVector<Piece> out;
    auto set = [](rv::data::Graphics::Point *to, const QPainterPath::Element &e) { to->set_x(e.x); to->set_y(e.y); };
    for (int i = 0; i < path.elementCount(); ++i) {
        auto e = path.elementAt(i);
        rv::data::Graphics::Path::BezierPoint pt;
        if (e.isMoveTo()) out << Piece();
        QVector<rv::data::Graphics::Path::BezierPoint> &points = out.last().points;
        const bool curve = e.isCurveTo() && i + 2 < path.elementCount();
        if (curve) {
            set(points.last().mutable_q1(), e);
            points.last().set_curved(true);
            e = path.elementAt(i + 2);
        }
        set(pt.mutable_point(), e);
        *pt.mutable_q0() = *pt.mutable_q1() = pt.point();
        if (curve) { set(pt.mutable_q0(), path.elementAt(i + 1)); pt.set_curved(true); i += 2; }
        points << pt;
    }
    out.removeIf([](const Piece &p) { return p.points.size() < 2; });
    for (Piece &p : out) {
        const auto first = p.points.first().point(), last = p.points.last().point();
        if (p.points.size() < 3 || std::abs(first.x() - last.x()) > 1e-9 || std::abs(first.y() - last.y()) > 1e-9) continue;
        p.closed = true;
        *p.points.first().mutable_q0() = p.points.last().q0();
        if (p.points.last().curved()) p.points.first().set_curved(true);
        p.points.removeLast();
    }
    return out;
}

// All pieces as one to fill, holes too: there and back from the first point to each of the others
Piece joined(const QVector<Piece> &pieces)
{
    if (pieces.size() == 1) return pieces.first();
    Piece all;
    all.closed = true;
    auto corner = [](rv::data::Graphics::Path::BezierPoint p, bool in) { *(in ? p.mutable_q1() : p.mutable_q0()) = p.point(); return p; };
    for (const Piece &p : pieces) {
        all.points << corner(p.points.first(), false) << p.points.mid(1);
        if (p.closed) all.points << corner(p.points.first(), true);
        all.points << corner(corner(pieces.first().points.first(), true), false);
    }
    return all;
}

void setPath(const Piece &p, rv::data::Graphics::Path *to)
{
    to->Clear();
    to->set_closed(p.closed);
    for (const auto &pt : p.points) *to->add_points() = pt;
    to->mutable_shape()->set_type(rv::data::Graphics::Path::Shape::TYPE_CUSTOM);
}

// The closest of our shapes; false if there is none.
bool setGeometry(const Shape &sh, rv::data::Graphics::Path::Shape *to)
{
    using S = rv::data::Graphics::Path::Shape;
    static const QHash<QString, S::Type> names{{"", S::TYPE_RECTANGLE}, {"rect", S::TYPE_RECTANGLE}, {"flowChartProcess", S::TYPE_RECTANGLE}, {"bevel", S::TYPE_RECTANGLE},
        {"plaque", S::TYPE_RECTANGLE}, {"snip1Rect", S::TYPE_RECTANGLE}, {"snip2SameRect", S::TYPE_RECTANGLE}, {"snip2DiagRect", S::TYPE_RECTANGLE},
        {"roundRect", S::TYPE_ROUNDED_RECTANGLE}, {"flowChartAlternateProcess", S::TYPE_ROUNDED_RECTANGLE}, {"flowChartTerminator", S::TYPE_ROUNDED_RECTANGLE},
        {"round1Rect", S::TYPE_ROUNDED_RECTANGLE}, {"round2SameRect", S::TYPE_ROUNDED_RECTANGLE}, {"round2DiagRect", S::TYPE_ROUNDED_RECTANGLE}, {"snipRoundRect", S::TYPE_ROUNDED_RECTANGLE},
        {"ellipse", S::TYPE_ELLIPSE}, {"flowChartConnector", S::TYPE_ELLIPSE}, {"triangle", S::TYPE_ISOSCELES_TRIANGLE}, {"rtTriangle", S::TYPE_RIGHT_TRIANGLE},
        {"diamond", S::TYPE_RHOMBUS}, {"flowChartDecision", S::TYPE_RHOMBUS}, {"leftRightArrow", S::TYPE_DOUBLE_ARROW}};
    static const QHash<QString, int> sides{{"heptagon", 7}, {"octagon", 8}, {"decagon", 10}, {"dodecagon", 12}};
    static const QRegularExpression star("^star(\\d{1,2})$");
    if (const auto m = star.match(sh.geometry); m.hasMatch()) {
        to->set_type(S::TYPE_STAR);
        to->mutable_star()->set_number_points(std::clamp(m.captured(1).toInt(), 3, 64));
        to->mutable_star()->set_inner_radius(sh.geometry == u"star5" ? std::clamp(sh.adjust.value("adj", 19098) / 50000, 0.01, 1.0) : 0.4);
    } else if (const int n = sides.value(sh.geometry)) {
        to->set_type(S::TYPE_POLYGON);
        to->mutable_polygon()->set_number_sides(n);
    } else if (names.contains(sh.geometry)) {
        to->set_type(names[sh.geometry]);
        // both count in halves of the shorter side; theirs goes to 50000
        if (to->type() == S::TYPE_ROUNDED_RECTANGLE)
            to->mutable_rounded_rectangle()->set_roundness(sh.geometry == u"flowChartTerminator" ? 1 : std::clamp(sh.adjust.value("adj", 16667) / 50000, 0.0, 1.0));
    } else return false;
    return true;
}

rv::data::Graphics::Element pictureElement(const QString &file, const QRectF &box, rv::data::Media::ScaleBehavior scale)
{
    auto e = pro::defaultTextElement(QString(), 1920, 1080);
    e.clear_text();
    auto *m = e.mutable_fill()->mutable_media();
    e.mutable_fill()->set_enable(true);
    pro::newUuid(m->mutable_uuid());
    pro::setFileUrl(m->mutable_url(), file);
    m->mutable_image()->mutable_drawing()->set_scale_behavior(scale);
    auto *b = e.mutable_bounds();
    b->mutable_origin()->set_x(box.x()); b->mutable_origin()->set_y(box.y());
    b->mutable_size()->set_width(box.width()); b->mutable_size()->set_height(box.height());
    e.set_name(QFileInfo(file).completeBaseName().toStdString());
    return e;
}
} // namespace

static QString writeEntry(const QString &dir, const QString &name, const QByteArray &data);
static bool isImage(const QString &f);

static QString styleOf(const QString &holder)   // which of the master's styles a placeholder follows
{
    if (holder == u"title" || holder == u"ctrTitle") return QStringLiteral("title");
    return holder == u"dt" || holder == u"ftr" || holder == u"sldNum" || holder == u"hdr" ? QStringLiteral("other") : QStringLiteral("body");
}

bool fromPptx(const QByteArray &data, const QString &name, Presentation &p, const QString &mediaDir, bool backgrounds)
{
    bool ok = false;
    const auto entries = zip::read(data, &ok);
    if (!ok) return false;
    QHash<QString, QByteArray> parts;
    QMap<int, QString> numbered;
    static const QRegularExpression re("^ppt/slides/slide(\\d+)\\.xml$");
    for (const auto &e : entries) {
        parts.insert(e.name, e.data);
        if (auto m = re.match(e.name); m.hasMatch()) numbered.insert(m.captured(1).toInt(), e.name);
    }
    if (numbered.isEmpty()) return false;

    // slide size and order
    QSizeF size(12192000, 6858000);
    QStringList order;
    const auto deck = relations(parts, "ppt/presentation.xml");
    for (QXmlStreamReader x(parts.value("ppt/presentation.xml")); !x.atEnd();) {
        if (x.readNext() != QXmlStreamReader::StartElement) continue;
        const auto a = x.attributes();
        if (x.name() == u"sldSz" && a.value("cx").toDouble() > 0 && a.value("cy").toDouble() > 0) size = QSizeF(a.value("cx").toDouble(), a.value("cy").toDouble());
        if (x.name() == u"sldId")
            if (const QString part = deck.value(a.value(u"http://schemas.openxmlformats.org/officeDocument/2006/relationships", u"id").toString()); parts.contains(part)) order << part;
    }
    if (order.isEmpty()) order = numbered.values();

    // fit the deck into 1920x1080
    const double k = std::min(1920 / size.width(), 1080 / size.height());
    const QPointF shift((1920 - size.width() * k) / 2, (1080 - size.height() * k) / 2);
    auto place = [&](const QRectF &r) { return QRectF(r.x() * k + shift.x(), r.y() * k + shift.y(), r.width() * k, r.height() * k); };
    QHash<QString, QString> written;
    auto image = [&](const QString &part) {
        if (mediaDir.isEmpty() || !parts.contains(part) || !isImage(part)) return QString();
        if (!written.contains(part)) written.insert(part, writeEntry(mediaDir, QFileInfo(part).fileName(), parts.value(part)));
        return written.value(part);
    };

    p = pro::newPresentation(name);
    QHash<QString, Sheet> sheets;
    QHash<QString, ThemeColors> themes;   // by master
    for (const QString &part : std::as_const(order)) {
        // slide, its layout, the layout's master: places of the placeholders and the background come from the first that has them
        QHash<QString, QString> types;
        const auto rels = relations(parts, part, &types);
        const QString notesPart = types.value("notesSlide");
        QStringList chain{part};
        for (const char *up : {"slideLayout", "slideMaster"}) {
            if (!types.contains(up)) break;
            chain << types.value(up);
            types.clear();
            relations(parts, chain.last(), &types);
        }
        if (!themes.contains(chain.last())) themes.insert(chain.last(), themeColors(parts.value(types.value("theme")), parts.value(chain.last())));
        auto sheet = [&](const QString &one) { if (!sheets.contains(one)) sheets.insert(one, readSheet(parts.value(one), themes[chain.last()])); return sheets.value(one); };
        const Sheet s = sheet(part);
        QStringList loose;
        QVector<Shape> shapes;
        for (Shape sh : s.shapes) {
            if (!sh.embed.isEmpty() && (sh.picture || sh.text.isEmpty())) { shapes << sh; continue; }
            if (sh.text.isEmpty() && !sh.fill.isValid() && !sh.line.isValid()) continue;
            if (!(sh.holder.isEmpty() && sh.index.isEmpty())) {   // a placeholder: what it does not say, its layout and master do
                QString kind = sh.holder;
                for (int i = 1; i < chain.size(); ++i) {
                    const Sheet up = sheet(chain[i]);
                    const bool master = i == 2;   // has one of each kind; the numbers there mean something else
                    const auto o = std::find_if(up.shapes.begin(), up.shapes.end(), [&](const Shape &o) {
                        if (o.holder.isEmpty() && o.index.isEmpty()) return false;
                        return master ? styleOf(o.holder) == styleOf(kind) : sh.index.isEmpty() ? o.holder == sh.holder : o.index == sh.index; });
                    const auto by = o != up.shapes.end() || master || sh.holder.isEmpty() ? o : std::find_if(up.shapes.begin(), up.shapes.end(), [&](const Shape &o) { return o.holder == sh.holder; });
                    if (by != up.shapes.end()) {
                        if (!sh.box.isValid()) sh.box = by->box;
                        if (sh.anchor.isEmpty()) sh.anchor = by->anchor;
                        for (int l = 0; l < 9; ++l) sh.levels[l].from(by->levels[l]);
                        if (sh.align.isEmpty()) sh.align = by->align;
                        if (kind.isEmpty()) kind = by->holder;
                    }
                    if (master && styleOf(kind) != u"other") for (int l = 0; l < 9; ++l) sh.levels[l].from((styleOf(kind) == u"title" ? up.title : up.body)[l]);
                }
            }
            if (sh.box.isValid()) shapes << sh; else if (!sh.text.isEmpty()) loose << sh.text;
        }
        Cue *cue = p.mutable_cues(pro::addTextSlide(p, loose.join('\n')));
        auto *slide = pro::mutableSlideOf(cue);
        auto *base = slide->mutable_base_slide();
        if (loose.isEmpty()) base->clear_elements();
        if (!s.transition.isEmpty()) Transitions::fromMap(s.transition, slide->mutable_transition());
        if (!notesPart.isEmpty()) {
            QStringList notes;
            for (const Shape &sh : readSheet(parts.value(notesPart)).shapes) if (sh.holder == u"body" && !sh.text.isEmpty()) notes << sh.text;   // not the page number or the date
            if (!notes.isEmpty()) slide->mutable_notes()->set_rtf_data(pro::defaultTextElement(notes.join('\n')).text().rtf_data());
        }
        google::protobuf::RepeatedPtrField<rv::data::Slide::Element> below;
        bool background = false;
        QColor backgroundColor;
        for (const QString &c : backgrounds ? chain : QStringList()) {
            const Sheet b = sheet(c);
            const QString file = b.backgroundImage.isEmpty() ? QString() : image(relations(parts, c).value(b.backgroundImage));
            if (!file.isEmpty()) *below.Add()->mutable_element() = pictureElement(file, QRectF(0, 0, 1920, 1080), rv::data::Media::SCALE_BEHAVIOR_FILL);
            else if (b.background.isValid()) { pro::setColor(base->mutable_background_color(), backgroundColor = b.background); base->set_draws_background_color(true); }
            else continue;
            background = true;
            break;
        }
        QVector<std::pair<QRectF, QColor>> filled;   // the shapes so far, to see what a text stands on
        for (const Shape &sh : std::as_const(shapes)) {
            const QRectF r = sh.box.isValid() ? place(sh.box) : QRectF(0, 0, 1920, 1080);
            rv::data::Graphics::Element e;
            const bool picture = !sh.embed.isEmpty() && (sh.picture || sh.text.isEmpty());
            struct Layer { Piece path; bool fill, line; };
            QVector<Layer> layers;   // a shape of several pieces: one to fill, and one for the line of each
            for (const Outline &o : outlinesOf(sh)) {
                const auto pieces = piecesOf(o.path);
                const bool fill = picture || (o.fill && sh.fill.isValid()), line = !picture && o.line && sh.line.isValid();
                if (pieces.isEmpty() || (!fill && !line) || below.size() + layers.size() + pieces.size() > kMaxShapes) continue;
                if (fill || pieces.size() == 1) layers.append({joined(pieces), fill, line && pieces.size() == 1});
                if (line && pieces.size() > 1) for (const Piece &one : pieces) layers.append({one, false, true});
            }
            if (picture) {
                const QString file = image(rels.value(sh.embed));
                if (file.isEmpty()) continue;
                e = pictureElement(file, r, rv::data::Media::SCALE_BEHAVIOR_STRETCH);
                if (layers.isEmpty()) setGeometry(sh, e.mutable_path()->mutable_shape());
                else { setPath(layers.first().path, e.mutable_path()); layers.clear(); }
            } else {
                e = pro::defaultTextElement(sh.text, r.width(), r.height());
                e.mutable_bounds()->mutable_origin()->set_x(r.x()); e.mutable_bounds()->mutable_origin()->set_y(r.y());
                e.mutable_bounds()->mutable_size()->set_width(r.width()); e.mutable_bounds()->mutable_size()->set_height(r.height());
                if (!layers.isEmpty() || setGeometry(sh, e.mutable_path()->mutable_shape())) {
                    if (sh.fill.isValid()) {
                        e.mutable_fill()->set_enable(true);
                        pro::setColor(e.mutable_fill()->mutable_color(), sh.fill);
                        if (sh.fill.alphaF() > 0.5) filled.append({r, sh.fill});
                    }
                    if (sh.line.isValid()) {
                        e.mutable_stroke()->set_enable(true);
                        e.mutable_stroke()->set_width((sh.lineWidth > 0 ? sh.lineWidth : 12700) * k);
                        pro::setColor(e.mutable_stroke()->mutable_color(), sh.line);
                    }
                } else if (sh.text.isEmpty()) continue;
            }
            e.set_rotation(sh.rotation);
            if (sh.flipH || sh.flipV) e.set_flipmode(sh.flipH && sh.flipV ? rv::data::Graphics::Element::FLIP_MODE_BOTH : sh.flipH ? rv::data::Graphics::Element::FLIP_MODE_HORIZONTAL : rv::data::Graphics::Element::FLIP_MODE_VERTICAL);
            if (!picture && sh.text.isEmpty()) {
                e.clear_text();
                e.set_name("Shape");
            } else if (!picture) {
                e.clear_flipmode();   // PowerPoint does not mirror letters
                QColor under = backgroundColor;
                for (const auto &[box, fill] : std::as_const(filled)) if (box.contains(r.center())) under = fill;
                QTextDocument doc;
                rtf::setSlideMetrics(&doc);
                rtf::toDocument(QByteArray::fromStdString(e.text().rtf_data()), &doc);
                QTextCursor c(&doc);
                c.select(QTextCursor::Document);
                const bool title = sh.holder.contains("itle") && sh.holder != "subTitle";
                auto format = [&](double points, bool bold, const QColor &color) {
                    QTextCharFormat cf;
                    cf.setFontPointSize((points > 0 ? points : title ? 44 : sh.holder.isEmpty() && sh.index.isEmpty() ? 18 : 28) * 12700 * k * sh.scale);
                    cf.setFontWeight(bold ? QFont::Bold : QFont::Normal);
                    // without a known background the slide is black here: dark text would disappear
                    if (color.isValid() && (background || under.isValid() || color.lightnessF() > 0.35)) cf.setForeground(color);
                    else if (under.isValid() && under.lightnessF() > 0.6) cf.setForeground(QColor(Qt::black));   // and white text on a light shape
                    return cf;
                };
                c.mergeCharFormat(sh.runs.isEmpty() ? format(sh.size, sh.bold, sh.color) : format(0, false, sh.styleText));
                auto side = [&](const QString &a) { QTextBlockFormat bf; bf.setAlignment(a == "ctr" || (a.isEmpty() && title) ? Qt::AlignHCenter : a == "r" ? Qt::AlignRight : Qt::AlignLeft); return bf; };
                c.mergeBlockFormat(side(sh.align));
                const int end = doc.characterCount() - 1;
                auto range = [&](int from, int size) { c.setPosition(std::clamp(from, 0, end)); c.setPosition(std::clamp(from + size, 0, end), QTextCursor::KeepAnchor); };
                std::array<int, 9> counted{};   // numbers used at each level
                for (const auto &para : sh.paras) {
                    if (para.from + para.size < 0 || para.from > end) continue;   // empty lines at the ends are left out
                    Level l = para.own;
                    l.from(sh.levels[para.level]);
                    for (const auto &run : sh.runs) {
                        if (run.from < para.from || run.from > para.from + para.size) continue;
                        range(run.from, run.size);
                        QTextCharFormat cf = format(run.points > 0 ? run.points : l.points, (run.bold < 0 ? l.bold : run.bold) > 0, run.color.isValid() ? run.color : sh.styleText.isValid() ? sh.styleText : l.color);
                        if ((run.italic < 0 ? l.italic : run.italic) > 0) cf.setFontItalic(true);
                        if (run.underline) cf.setFontUnderline(true);
                        if (c.hasSelection()) c.mergeCharFormat(cf);
                    }
                    range(para.from, para.size);
                    QTextBlockFormat bf = side(l.align.isEmpty() ? sh.align : l.align);
                    const double spacing = (para.spacing > 0 ? para.spacing : 1) - sh.tighter;
                    if (std::abs(spacing - 1) > 0.001) bf.setLineHeight(std::clamp(spacing, 0.2, 10.0) * 100, QTextBlockFormat::ProportionalHeight);
                    const bool listed = para.size > 0 && !l.bullet.isEmpty() && l.bullet != u"none", numbers = l.bullet.startsWith('#') && l.bullet.size() > 1;
                    if (listed) bf.setProperty(rtf::ListMark, numbers ? numberSign(l.bullet.mid(1), ++counted[para.level]) : l.bullet);
                    if (para.size > 0) for (int i = para.level + (listed && numbers); i < 9; ++i) counted[i] = 0;
                    const double left = l.left < 0 ? para.level * 457200.0 : l.left;
                    if (const double at = std::max(0.0, listed ? left + l.indent : left) * k; at > 0) bf.setLeftMargin(at);
                    c.mergeBlockFormat(bf);
                }
                e.mutable_text()->set_vertical_alignment(sh.anchor == u"ctr" ? rv::data::Graphics::Text::VERTICAL_ALIGNMENT_MIDDLE : sh.anchor == u"b" ? rv::data::Graphics::Text::VERTICAL_ALIGNMENT_BOTTOM : rv::data::Graphics::Text::VERTICAL_ALIGNMENT_TOP);
                e.mutable_text()->set_rtf_data(rtf::fromDocument(&doc).toStdString());
            }
            if (layers.isEmpty()) *below.Add()->mutable_element() = e;
            for (int i = 0; i < layers.size(); ++i) {
                auto *one = below.Add()->mutable_element();
                *one = e;
                setPath(layers[i].path, one->mutable_path());
                if (!layers[i].fill) one->mutable_fill()->set_enable(false);
                if (!layers[i].line) one->mutable_stroke()->set_enable(false);
                if (i + 1 < layers.size()) { one->clear_text(); pro::newUuid(one->mutable_uuid()); }   // the text is above all
            }
        }
        for (const auto &e : base->elements()) *below.Add() = e;
        base->mutable_elements()->Swap(&below);
    }
    return true;
}

// ---------------------------------------------------------------- bundles

static bool isImage(const QString &f)
{
    static const QStringList image = {"png", "jpg", "jpeg", "gif", "bmp", "tif", "tiff", "webp", "heic", "heif", "tga"};
    return image.contains(QFileInfo(f).suffix().toLower());
}
static bool isMedia(const QString &f)
{
    return isImage(f) || AppController::isVideoFile(f) || AppController::isAudioFile(f);
}
static bool isPro(const QString &f) { return f.endsWith(".pro", Qt::CaseInsensitive); }
static void note(QStringList &l, const QString &s) { if (!l.contains(s)) l << s; }

// The canonical file to pack for u, or "" plus an entry in the report when it must stay out.
static QString exportable(const URL &u, const QStringList &dirs, bool (*allowed)(const QString &), const ExportOptions &o, ExportReport &rep)
{
    const QString found = pro::resolveUrl(u, dirs);
    if (found.isEmpty()) {
        const QString n = urlPath(u);
        if (!n.isEmpty()) note(rep.missing, n);
        return {};
    }
    const QString f = QFileInfo(found).canonicalFilePath();
    if (f.isEmpty() || !QFileInfo(f).isFile() || !allowed(f)) { note(rep.rejected, found); return {}; }
    const bool inside = std::any_of(o.roots.begin(), o.roots.end(), [&](const QString &r) {
        const QString root = QFileInfo(r).canonicalFilePath();
        return !root.isEmpty() && f.startsWith(root.endsWith('/') ? root : root + '/');
    });
    if (!inside) note(rep.outside, f);
    return inside || o.includeOutside ? f : QString();
}

QByteArray exportBundle(const Presentation &src, const QString &proName, const QStringList &mediaDirs, const ExportOptions &opts, ExportReport *report)
{
    ExportReport local, &rep = report ? *report : local;
    Presentation p = src;
    QList<zip::Entry> entries;
    QHash<QString, QString> nameOf; // local file -> entry name
    forEachUrl(p, [&](URL &u) {
        const QString f = exportable(u, mediaDirs, isMedia, opts, rep);
        if (f.isEmpty()) return;
        QString n = nameOf.value(f);
        if (n.isEmpty()) {
            QFile in(f);
            if (!in.open(QIODevice::ReadOnly)) { note(rep.rejected, f); return; }
            n = QFileInfo(f).fileName();
            QStringList taken = nameOf.values();
            for (int i = 2; taken.contains(n); ++i) n = QString("%1 %2.%3").arg(QFileInfo(f).completeBaseName()).arg(i).arg(QFileInfo(f).suffix());
            nameOf.insert(f, n);
            entries << zip::Entry{n, in.readAll()};
        }
        u.Clear();
        u.set_absolute_string(n.toStdString());
        u.set_platform(URL::PLATFORM_MACOS);
        u.mutable_local()->set_root(URL::LocalRelativePath::ROOT_CURRENT_RESOURCE);
        u.mutable_local()->set_path(n.toStdString());
    });
    entries << zip::Entry{proName + ".pro", QByteArray::fromStdString(p.SerializeAsString())};
    return zip::write(entries, true);
}

// Writes an archive entry below dir, refusing names that escape it. A file that is there and differs stays: something else uses it.
static QString writeEntry(const QString &dir, const QString &name, const QByteArray &data)
{
    const QString clean = QDir::cleanPath(QString(name).replace('\\', '/').replace(':', '_'));
    if (clean.startsWith("..") || clean.startsWith('/') || clean.isEmpty()) return {};
    const QFileInfo wanted(QDir(dir).filePath(clean));
    QString path = wanted.filePath();
    for (int i = 2; QFileInfo::exists(path); ++i) {
        QFile there(path);
        if (there.size() == data.size() && there.open(QIODevice::ReadOnly) && there.readAll() == data) return path;
        path = wanted.dir().filePath(QString("%1 %2.%3").arg(wanted.completeBaseName()).arg(i).arg(wanted.suffix()));
    }
    QDir().mkpath(wanted.absolutePath());
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return {};
    f.write(data);
    return f.commit() ? path : QString();
}

bool importBundle(const QByteArray &data, const QString &mediaDir, Presentation &out, QString *proName)
{
    bool ok = false;
    const auto entries = zip::read(data, &ok);
    if (!ok) return false;
    const zip::Entry *pro = nullptr;
    for (const auto &e : entries)
        if (e.name.endsWith(".pro", Qt::CaseInsensitive) && !e.name.startsWith("__MACOSX")) { pro = &e; break; }
    if (!pro || !pro::parsePresentation(pro->data, out)) return false;
    if (proName) *proName = QFileInfo(pro->name).completeBaseName();
    QHash<QString, QString> written; // entry name and file name -> local path
    for (const auto &e : entries) {
        if (&e == pro || e.name.startsWith("__MACOSX")) continue;
        const QString path = writeEntry(mediaDir, e.name, e.data);
        if (path.isEmpty()) continue;
        written.insert(e.name, path);
        written.insert(QFileInfo(e.name).fileName(), path);
    }
    forEachUrl(out, [&](URL &u) {
        QString path = urlPath(u).replace('\\', '/');
        QString hit = written.value(path, written.value(path.mid(1), written.value(QFileInfo(path).fileName())));
        if (!hit.isEmpty()) pro::setFileUrl(&u, hit);
    });
    return true;
}

// ---------------------------------------------------------------- playlists

static void walkItems(rv::data::Playlist &pl, const std::function<void(rv::data::PlaylistItem &)> &fn)
{
    // children are a oneof: never call mutable_* on the branch that is not set
    if (pl.has_items()) for (auto &it : *pl.mutable_items()->mutable_items()) fn(it);
    if (pl.has_playlists()) for (auto &c : *pl.mutable_playlists()->mutable_playlists()) walkItems(c, fn);
}

QByteArray exportPlaylist(const rv::data::Playlist &src, const QStringList &libraryDirs, const QStringList &mediaDirs, const ExportOptions &opts, ExportReport *report)
{
    ExportReport local, &rep = report ? *report : local;
    rv::data::Playlist root;
    pro::newUuid(root.mutable_uuid());
    root.set_name("PLAYLIST");
    root.set_type(rv::data::Playlist::TYPE_PLAYLIST);
    *root.mutable_playlists()->add_playlists() = src;

    QList<zip::Entry> pros, media;
    QHash<QString, QString> proEntry; // doc path -> entry
    QSet<QString> mediaDone;
    auto addMedia = [&](google::protobuf::Message &m) {
        forEachUrl(m, [&](URL &u) {
            const QString f = exportable(u, mediaDirs, isMedia, opts, rep);
            if (f.isEmpty()) return;
            QString n = QDir::cleanPath(QDir::fromNativeSeparators(pro::resolveUrl(u, mediaDirs)));   // as the link says it: the file behind may have another path
            while (n.startsWith('/')) n.remove(0, 1);
            if (mediaDone.contains(n)) return;
            QFile in(f);
            if (!in.open(QIODevice::ReadOnly)) { note(rep.rejected, f); return; }
            mediaDone.insert(n);
            media << zip::Entry{n, in.readAll()};
        });
    };
    walkItems(root, [&](rv::data::PlaylistItem &it) {
        if (it.has_cue()) addMedia(*it.mutable_cue());
        if (!it.has_presentation()) return;
        auto *dp = it.mutable_presentation()->mutable_document_path();
        const QString f = exportable(*dp, libraryDirs, isPro, opts, rep);
        if (f.isEmpty()) return;
        QString n = proEntry.value(f);
        if (n.isEmpty()) {
            Presentation p;
            QFile in(f);
            if (!in.open(QIODevice::ReadOnly) || !pro::loadPresentation(f, p)) { note(rep.rejected, f); return; }
            n = QFileInfo(f).fileName();
            for (int i = 2; std::any_of(pros.begin(), pros.end(), [&](const zip::Entry &e) { return e.name == n; }); ++i)
                n = QString("%1 %2.pro").arg(QFileInfo(f).completeBaseName()).arg(i);
            proEntry.insert(f, n);
            pros << zip::Entry{n, in.readAll()};
            addMedia(p);
        }
        const std::string abs = QUrl::fromLocalFile(f).toString().toStdString();
        dp->Clear();
        dp->set_absolute_string(abs);
        dp->set_platform(URL::PLATFORM_MACOS);
        dp->mutable_local()->set_root(URL::LocalRelativePath::ROOT_SHOW);
        dp->mutable_local()->set_path(n.toStdString());
    });
    QList<zip::Entry> all{zip::Entry{"data", QByteArray::fromStdString(root.SerializeAsString())}};
    all << pros << media;
    return zip::write(all, false);
}

// The song in the library that is the one being imported, "" if none. original: as it is in the file, before its links were changed.
static QString sameSong(const QString &dir, const QString &name, const std::string &original, const std::string &imported)
{
    QString path = QDir(dir).filePath(safeName(name) + ".pro");
    for (int i = 2; QFileInfo::exists(path); ++i) {
        Presentation p;
        if (pro::loadPresentation(path, p)) {
            const std::string there = p.SerializeAsString();
            if (there == imported) return path;
            bool found = there == original;   // with its own links, on the computer that it comes from
            if (found) forEachUrl(p, [&](URL &u) { if (!urlPath(u).isEmpty() && pro::resolveUrl(u).isEmpty()) found = false; });
            if (found) return path;
        }
        path = QDir(dir).filePath(QString("%1 %2.pro").arg(safeName(name)).arg(i));
    }
    return {};
}

bool importPlaylist(const QByteArray &data, const QString &libraryDir, const QString &mediaDir,
                    QList<rv::data::Playlist> &out, QStringList *written, const std::function<void(const QString &)> &makeRoom)
{
    bool ok = false;
    const auto entries = zip::read(data, &ok);
    if (!ok) return false;
    rv::data::Playlist root;
    const zip::Entry *dataEntry = nullptr;
    for (const auto &e : entries)
        if (e.name == "data") dataEntry = &e;
    if (!dataEntry) return false;
    // ProPresenter writes a bare rv.data.Playlist; accept a PlaylistDocument as well
    const bool asPlaylist = root.ParseFromArray(dataEntry->data.constData(), int(dataEntry->data.size()));
    if (!asPlaylist || (root.playlists().playlists_size() == 0 && root.items().items_size() == 0)) {
        rv::data::PlaylistDocument doc;
        if (!doc.ParseFromArray(dataEntry->data.constData(), int(dataEntry->data.size())) || !doc.has_root_node()) return false;
        root = doc.root_node();
    }

    QHash<QString, QString> media, docs; // original path / file name -> written path
    for (const auto &e : entries) {
        if (&e == dataEntry || e.name.startsWith("__MACOSX")) continue;
        if (e.name.endsWith(".pro", Qt::CaseInsensitive) && !e.name.contains('/')) continue;
        const QString path = writeEntry(mediaDir, e.name, e.data);
        if (path.isEmpty()) continue;
        media.insert(e.name, path);
        media.insert(QFileInfo(e.name).fileName(), path);
    }
    // by the whole path; by name only when that is not in the file
    auto place = [&](google::protobuf::Message &m) {
        forEachUrl(m, [&](URL &u) {
            QString path = urlPath(u).replace('\\', '/');
            while (path.startsWith('/')) path.remove(0, 1);
            const QString hit = media.value(path, media.value(QFileInfo(path).fileName()));
            if (!hit.isEmpty()) pro::setFileUrl(&u, hit);
        });
    };
    for (const auto &e : entries) {
        if (!e.name.endsWith(".pro", Qt::CaseInsensitive) || e.name.contains('/')) continue;
        Presentation p;
        if (!pro::parsePresentation(e.data, p)) continue;
        const std::string original = p.SerializeAsString();
        place(p);
        const QString name = QFileInfo(e.name).completeBaseName();
        if (const QString same = sameSong(libraryDir, name, original, p.SerializeAsString()); !same.isEmpty()) { docs.insert(e.name, same); continue; }
        if (makeRoom) makeRoom(name);
        const QString dst = uniqueFile(libraryDir, name, "pro");
        if (!pro::savePresentation(dst, p)) continue;
        docs.insert(e.name, dst);
        if (written) *written << dst;
    }
    walkItems(root, [&](rv::data::PlaylistItem &it) {
        if (it.has_presentation()) {
            const URL &u = it.presentation().document_path();   // our local path names the entry; the absolute one is the file's old place
            const QString hit = docs.value(QString::fromStdString(u.local().path()), docs.value(urlFileName(u)));
            if (!hit.isEmpty()) pro::setFileUrl(it.mutable_presentation()->mutable_document_path(), hit);
        }
        if (it.has_cue()) place(*it.mutable_cue());
    });
    if (root.playlists().playlists_size()) for (const auto &c : root.playlists().playlists()) out << c;
    else out << root;
    return true;
}

// ---------------------------------------------------------------- ProPresenter 6 library and playlists

// The playlist format is not published. Names and values are those of python-propresenter (MIT), see docs/GAPS.md.
namespace {
constexpr qint64 kMaxPro6 = 64 << 20;   // of one document or playlist file
constexpr int kMaxNesting = 64;         // in messages, as they are saved: protobuf reads no file with more than 100 inside each other

QString tr6(const char *s) { return LibraryOps::tr(s); }
QString fold(const QString &s) { return s.normalized(QString::NormalizationForm_C).toLower(); }
bool isPro6(const QString &f) { return f.endsWith(".pro6", Qt::CaseInsensitive); }

QByteArray readSmall(const QString &file)
{
    QFile f(file);
    return f.size() <= kMaxPro6 && f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

// Files by name. Of several with the same one, the one whose folders agree most with the path that is looked for.
class Files {
public:
    void add(const QString &file, const QString &to) { m_all[key(file)].append({fold(file), to}); }
    QString find(QString path) const
    {
        path = fold(path.replace('\\', '/'));
        QString best;
        int most = -1;
        for (const auto &[file, to] : m_all.value(key(path))) {
            const auto a = file.split('/'), b = path.split('/');
            int same = 0;
            while (same + 1 < a.size() && same + 1 < b.size() && a[a.size() - 2 - same] == b[b.size() - 2 - same]) ++same;
            if (same > most) { most = same; best = to; }
        }
        return best;
    }
private:
    static QString key(const QString &path) { return fold(path.section('/', -1)); }
    QHash<QString, QList<QPair<QString, QString>>> m_all;
};

// Reads one .pro6pl. The links of its items are the paths as the file has them.
class Pro6Playlists {
public:
    int smart = 0;   // that follow a folder
    bool read(const QByteArray &xml, const QString &name, rv::data::Playlist::PlaylistArray *to)
    {
        QXmlStreamReader x(xml);
        if (!x.readNextStartElement() || x.name() != u"RVPlaylistDocument") return false;
        rv::data::Playlist root;
        root.set_name(name.toStdString());
        content(x, root, 0);
        if (x.hasError()) return false;
        if (root.has_playlists()) to->mutable_playlists()->MergeFrom(root.playlists().playlists());
        else if (root.items().items_size()) *to->add_playlists() = root;
        return true;
    }
private:
    QSet<QString> m_ids;
    void id(rv::data::UUID *u, const QString &s)
    {
        const QUuid given(s);
        const QString own = given.toString(QUuid::WithoutBraces).toUpper();
        if (given.isNull() || m_ids.contains(own)) return pro::newUuid(u);
        m_ids << own;
        u->set_string(own.toStdString());
    }
    // what is in a node, wherever it is; x is at the node's start and is left at its end
    void content(QXmlStreamReader &x, rv::data::Playlist &out, int depth)
    {
        rv::data::Playlist::PlaylistArray nodes;
        rv::data::Playlist::PlaylistItems items;
        fill(x, nodes, items, depth);
        if (nodes.playlists_size() && items.items_size()) {   // ours has one or the other
            rv::data::Playlist own;
            pro::newUuid(own.mutable_uuid());
            own.set_name(out.name());
            own.set_type(rv::data::Playlist::TYPE_PLAYLIST);
            own.mutable_items()->Swap(&items);
            *nodes.add_playlists() = own;
        }
        const bool folder = nodes.playlists_size() || (out.type() == rv::data::Playlist::TYPE_GROUP && !items.items_size());
        out.set_type(folder ? rv::data::Playlist::TYPE_GROUP : rv::data::Playlist::TYPE_PLAYLIST);
        if (!out.has_uuid()) pro::newUuid(out.mutable_uuid());
        if (folder) { out.set_expanded(true); out.mutable_playlists()->Swap(&nodes); }
        else out.mutable_items()->Swap(&items);
    }
    void fill(QXmlStreamReader &x, rv::data::Playlist::PlaylistArray &nodes, rv::data::Playlist::PlaylistItems &items, int depth)
    {
        while (x.readNextStartElement()) {
            const auto a = x.attributes();
            const QString n = x.name().toString(), name = a.value("displayName").toString().trimmed();
            if (depth >= kMaxNesting) x.skipCurrentElement();
            else if ((n == u"array" && a.value("rvXMLIvarName") == u"children")
                     || (n == u"RVPlaylistNode" && depth == 0 && a.value("type") == u"0")) fill(x, nodes, items, depth + 1);   // type 0: the root, a folder nobody sees
            else if (n == u"RVPlaylistNode") {
                auto *p = nodes.add_playlists();
                id(p->mutable_uuid(), a.value("UUID").toString());
                p->set_name(name.toStdString());
                if (a.value("type") == u"2") p->set_type(rv::data::Playlist::TYPE_GROUP);
                smart += !a.value("smartDirectoryURL").isEmpty();
                content(x, *p, depth + 2);   // the folder and its list
            } else if (n == u"RVDocumentCue") {
                auto *it = items.add_items();
                id(it->mutable_uuid(), a.value("UUID").toString());
                it->set_name((isPro6(name) ? name.chopped(5) : name).toStdString());
                it->mutable_presentation()->mutable_document_path()->set_absolute_string(a.value("filePath").toString().toStdString());
                if (const QUuid arr(a.value("selectedArrangementID").toString()); !arr.isNull())
                    it->mutable_presentation()->mutable_arrangement()->set_string(arr.toString(QUuid::WithoutBraces).toUpper().toStdString());
                x.skipCurrentElement();
            } else if (n == u"RVHeaderCue") {
                auto *it = items.add_items();
                id(it->mutable_uuid(), a.value("UUID").toString());
                it->set_name(name.toStdString());
                const QColor c = rgba(a.value("color").toString());
                pro::setColor(it->mutable_header()->mutable_color(), c.isValid() ? c : QColor(228, 228, 228));
                x.skipCurrentElement();
            } else if (n == u"RVMediaCue" || n == u"RVAudioCue") {
                const QString uuid = a.value("UUID").toString();
                QString source;
                while (x.readNextStartElement()) {
                    if (source.isEmpty() && x.name().startsWith(u"RV") && x.name().endsWith(u"Element")) source = x.attributes().value("source").toString();
                    x.skipCurrentElement();
                }
                const QString file = QUrl::fromPercentEncoding(source.toUtf8()).replace('\\', '/');
                if (!AppController::isMediaFile(file)) continue;
                auto *it = items.add_items();
                id(it->mutable_uuid(), uuid);
                it->set_name((name.isEmpty() ? QFileInfo(file).completeBaseName() : name).toStdString());
                auto *c = it->mutable_cue();
                pro::newUuid(c->mutable_uuid());
                c->set_name(it->name());
                c->set_isenabled(true);
                auto *act = c->add_actions();
                *act = mediacue::plain(file);
                if (AppController::isAudioFile(file)) {
                    act->mutable_media()->clear_layer_type();
                    act->mutable_media()->mutable_element()->clear_image();
                    act->mutable_media()->mutable_audio()->set_audio_type(rv::data::Action::MediaType::Audio::MEDIA_ACTION_AUDIO_TYPE_TUNE);
                }
                act->set_name(it->name());
                forEachUrl(*c, [&](URL &u) { setForeignFile(&u, source); });
            } else x.skipCurrentElement();   // "events", "deletions", "tags" and what we do not know
        }
    }
};
} // namespace

Pro6Import importPro6(const QString &path, const QString &libraryDir, const QString &mediaDir, const std::atomic_bool &cancel,
                      const std::function<void(double, const QString &)> &progress)
{
    Pro6Import r;
    const QFileInfo picked(path);
    QString folder = picked.absoluteFilePath();
    QTemporaryDir unpacked;
    const bool archive = picked.suffix().compare("pro6plx", Qt::CaseInsensitive) == 0, single = !archive && !picked.isDir();
    auto tell = [&](double at, const QString &text) { if (progress) progress(at, text); };

    if (archive) {
        tell(0, tr6("Unpacking %1").arg(picked.fileName()));
        QFile in(folder);
        bool ok = in.open(QIODevice::ReadOnly);
        QList<zip::Entry> entries;
        if (ok) entries = zip::read(in.readAll(), &ok);
        if (!ok || !unpacked.isValid()) { r.error = tr6("%1 cannot be read.").arg(picked.fileName()); return r; }
        for (const auto &e : std::as_const(entries)) {
            if (cancel) { r.cancelled = true; return r; }
            QString name = e.name;
            while (name.startsWith('/') || name.startsWith('\\')) name.remove(0, 1);
            if (name.isEmpty() || name.endsWith('/')) continue;   // a folder
            if (writeEntry(unpacked.path(), name, e.data).isEmpty()) r.skipped << tr6("%1: could not be unpacked").arg(e.name);
        }
        entries.clear();
        folder = unpacked.path();
    }

    // what there is
    QStringList documents, lists;
    Files media;
    if (single) {
        if (picked.suffix().compare("pro6pl", Qt::CaseInsensitive) != 0 || !picked.isFile()) { r.error = tr6("%1 is not a ProPresenter 6 playlist.").arg(picked.fileName()); return r; }
        lists << folder;
    } else {
        tell(0, tr6("Looking for documents"));
        for (QDirIterator it(folder, QDir::Files | QDir::NoSymLinks, QDirIterator::Subdirectories); it.hasNext();) {
            const QString f = it.next(), n = it.fileName();
            if (cancel) { r.cancelled = true; return r; }
            if (n.startsWith('.') || f.contains("/__MACOSX/")) continue;
            const bool list = n.endsWith(".pro6pl", Qt::CaseInsensitive);
            if (!list && !isPro6(n)) { if (AppController::isMediaFile(n)) media.add(f, f); continue; }
            // the folder of the program's settings keeps its props, mask and bins as if they were documents
            static const QStringList own{"props.pro6", "mask.pro6", "media.pro6pl", "audio.pro6pl"};
            if (own.contains(n.toLower()) && QFileInfo(it.fileInfo().dir().filePath("Preferences")).isDir()) { r.skipped << tr6("%1: a settings file of ProPresenter").arg(n); continue; }
            (list ? lists : documents) << f;
        }
        documents.sort(Qt::CaseInsensitive);
        lists.sort(Qt::CaseInsensitive);
        if (documents.isEmpty() && lists.isEmpty()) { r.error = tr6("There are no ProPresenter 6 documents or playlists in %1.").arg(picked.fileName()); return r; }
    }

    // playlists, not linked yet
    auto *root = r.playlists.mutable_root_node();
    pro::newUuid(root->mutable_uuid());
    root->set_name("PLAYLIST");
    root->set_type(rv::data::Playlist::TYPE_ROOT);
    root->mutable_playlists();
    Pro6Playlists reader;
    for (const QString &f : std::as_const(lists)) {
        rv::data::Playlist::PlaylistArray found;
        const QFileInfo fi(f);
        const QString name = archive && fi.completeBaseName() == u"data" ? picked.completeBaseName() : fi.completeBaseName();
        if (!reader.read(readSmall(f), name, &found)) { r.skipped << tr6("%1: not a playlist that can be read").arg(fi.fileName()); continue; }
        if (lists.size() == 1) *root->mutable_playlists() = found;
        else if (found.playlists_size()) {   // a folder for each file
            auto *p = root->mutable_playlists()->add_playlists();
            pro::newUuid(p->mutable_uuid());
            p->set_name(name.toStdString());
            p->set_type(rv::data::Playlist::TYPE_GROUP);
            p->set_expanded(true);
            *p->mutable_playlists() = found;
        }
    }
    if (single && !root->playlists().playlists_size()) { r.error = r.skipped.isEmpty() ? tr6("%1 is empty.").arg(picked.fileName()) : r.skipped.first(); return r; }

    // the document that an item names: "%2FUsers%2Fme%2FDocuments%2FProPresenter6%2FSong.pro6", or the same not encoded
    auto spellings = [](const URL &u) { const QString s = QString::fromStdString(u.absolute_string()); return QStringList{QUrl::fromPercentEncoding(s.toUtf8()).replace('\\', '/'), QString(s).replace('\\', '/')}; };
    const QStringList libraries{libraryDir, QFileInfo(libraryDir).path()};
    QHash<QString, QString> inLibrary;
    auto existing = [&](const QString &name) {
        if (!inLibrary.contains(name)) {
            URL u;
            pro::setFileUrl(&u, QDir(libraryDir).filePath(name));
            inLibrary.insert(name, pro::resolveUrl(u, libraries));
        }
        return inLibrary.value(name);
    };
    auto proName = [](const QString &file) { return pp22::cleanName(QFileInfo(file).completeBaseName()) + ".pro"; };
    if (single)
        walkItems(*root, [&](rv::data::PlaylistItem &it) {
            if (!it.has_presentation()) return;
            for (const QString &s : spellings(it.presentation().document_path())) {
                const QFileInfo beside(picked.absoluteDir().filePath(s.section('/', -1)));
                if (!isPro6(beside.fileName()) || !beside.isFile() || beside.isSymLink() || documents.contains(beside.filePath()) || !existing(proName(beside.fileName())).isEmpty()) continue;
                documents << beside.filePath();
            }
        });

    // media that came along is copied when something uses it
    QHash<QString, QString> placed;
    auto place = [&](google::protobuf::Message &m) {
        forEachUrl(m, [&](URL &u) {
            const QString name = urlPath(u).replace('\\', '/');
            if (cancel || name.isEmpty() || !AppController::isMediaFile(name)) return;
            const QString from = media.find(name);
            if (from.isEmpty()) {
                if (const QString n = QFileInfo(name).fileName(); !r.missing.contains(n) && pro::resolveUrl(u).isEmpty()) r.missing << n;
                return;
            }
            if (!placed.contains(from)) {
                // ponytail: a copy is not stopped half way; do it in pieces if somebody waits for a long video
                const QFileInfo fi(from);
                const QString base = pp22::cleanName(fi.completeBaseName());
                QString to = QDir(mediaDir).filePath(base + "." + fi.suffix());
                if (!QFileInfo::exists(to) || !sameContent(from, to)) {
                    to = uniqueFile(mediaDir, base, fi.suffix());
                    if (!QDir().mkpath(mediaDir) || !QFile::copy(from, to)) { r.skipped << tr6("%1: could not be copied").arg(fi.fileName()); to.clear(); }
                    else ++r.media;
                }
                placed.insert(from, to);
            }
            if (!placed[from].isEmpty()) pro::setFileUrl(&u, placed[from]);
        });
    };

    Files made;
    QHash<QString, QHash<QString, std::string>> arrangements;   // of a written document: id -> name
    auto arrangementsOf = [](const Presentation &p) { QHash<QString, std::string> out; for (const auto &a : p.arrangements()) out.insert(pro::uuid(a.uuid()), a.name()); return out; };
    for (int i = 0; i < documents.size() && !cancel; ++i) {
        const QFileInfo fi(documents[i]);
        tell(double(i) / double(documents.size()), tr6("Reading %1").arg(fi.fileName()));
        Presentation p;
        if (fi.size() > kMaxPro6) { r.skipped << tr6("%1: too large").arg(fi.fileName()); continue; }
        if (!fromPro6(readSmall(documents[i]), fi.completeBaseName(), p)) { r.skipped << tr6("%1: not a document that can be read").arg(fi.fileName()); continue; }
        place(p);
        const QString to = uniqueFile(libraryDir, pp22::cleanName(fi.completeBaseName()), "pro");
        p.set_name(QFileInfo(to).completeBaseName().toStdString());
        if (!QDir().mkpath(libraryDir) || !pro::savePresentation(to, p)) { r.skipped << tr6("%1: could not be written").arg(fi.fileName()); continue; }
        r.written << to;
        made.add(documents[i], to);
        arrangements.insert(to, arrangementsOf(p));
    }

    if (!cancel)
        walkItems(*root, [&](rv::data::PlaylistItem &it) {
            if (it.has_cue()) place(*it.mutable_cue());
            if (!it.has_presentation()) return;
            auto *link = it.mutable_presentation();
            const QStringList names = spellings(link->document_path());
            QString doc;
            for (const QString &s : names) if (doc.isEmpty()) doc = made.find(s);
            for (const QString &s : names) if (doc.isEmpty()) doc = existing(proName(s));
            if (doc.isEmpty()) {
                const QString line = tr6("%1: in a playlist, but the document was not found").arg(names.first().section('/', -1));
                if (!r.skipped.contains(line)) r.skipped << line;
                // found by itself once a document with this name is in the library
                pro::setFileUrl(link->mutable_document_path(), QDir(libraryDir).filePath(proName(names.first())));
                return;
            }
            pro::setFileUrl(link->mutable_document_path(), doc);
            if (!link->has_arrangement()) return;
            if (!arrangements.contains(doc)) { Presentation p; pro::loadPresentation(doc, p); arrangements.insert(doc, arrangementsOf(p)); }
            const auto &known = arrangements[doc];
            if (const auto a = known.find(pro::uuid(link->arrangement())); a != known.end()) link->set_arrangement_name(*a);
            else link->clear_arrangement();
        });
    if (reader.smart) r.skipped << tr6("Playlists that follow a folder: %1. They were imported as they were, and no longer follow it.").arg(reader.smart);
    r.cancelled = cancel;
    if (cancel) r.playlists.Clear();
    tell(1, {});
    return r;
}

} // namespace imp

// ======================================================================== LibraryOps (QML)

static AppController *app() { return AppController::instance(); }
static QColor prefColor(const QString &g) { return Prefs::instance()->groupColor(g); }
static void commit(const QString &path) { DocStore::instance()->touch(path); DocStore::instance()->save(path); }

// Settings > Import > Overwrite: the presentation being replaced goes to the trash. If that fails it stays and the
// imported one gets a number, as without the setting.
void LibraryOps::makeRoom(const QString &name)
{
    if (!Prefs::instance()->value("import/overwrite").toBool()) return;
    const QString old = QDir(app()->libraryDir()).filePath(imp::safeName(name) + ".pro");
    if (QFileInfo(old).isFile() && pro::trash(old)) DocStore::instance()->reload(old);
}

QString LibraryOps::finishImport(Presentation &p, const QString &name)
{
    makeRoom(name);
    const QString path = imp::uniqueFile(app()->libraryDir(), name, "pro");
    p.set_name(QFileInfo(path).completeBaseName().toStdString());
    if (!pro::savePresentation(path, p)) return {};
    return path;
}

QString LibraryOps::importText(const QString &name, const QString &text)
{
    Presentation p = imp::fromText(name, text, prefColor);
    QString path = finishImport(p, name);
    app()->refreshLibrary();
    return path;
}

QStringList LibraryOps::importFiles(const QVariantList &files, bool addToPlaylist, bool backgrounds, int at)
{
    QStringList made, failed;
    const QString mediaRoot = QDir(app()->proRoot()).filePath("Media/Imported");
    for (const QVariant &v : files) {
        const QString f = AppController::toLocalFile(v.toString());
        const QFileInfo fi(f);
        const QString ext = fi.suffix().toLower(), base = fi.completeBaseName();
        if (ext == "pro6pl" || ext == "pro6plx") {
            const std::atomic_bool never = false;
            const auto r = imp::importPro6(f, app()->libraryDir(), QDir(mediaRoot).filePath(base), never);
            if (!r.error.isEmpty()) { failed << fi.fileName(); continue; }
            pp22::Documents d;
            d.library = r.playlists;
            pp22::add(d);
            made << r.written;
            failed << r.skipped;
            continue;
        }
        QFile in(f);
        if (!in.open(QIODevice::ReadOnly)) { failed << fi.fileName(); continue; }
        const QByteArray data = in.readAll();
        Presentation p;
        QString path;
        if (ext == "pro") { if (pro::loadPresentation(f, p) && fi.absolutePath() != QFileInfo(app()->libraryDir()).absoluteFilePath()) makeRoom(base); path = app()->importFile(f); }
        else if (ext == "pro6" || ext == "pro5" || ext == "pro4") { if (imp::fromPro6(data, base, p)) path = finishImport(p, base); }
        else if (ext == "txt" || ext == "text" || ext == "lyrics") { 
            QStringList groups;
            for (const QVariant &g : Prefs::instance()->groups()) groups << g.toMap()["name"].toString();
            const QString text = imp::decodeText(data);
            // nothing in it, or not text at all
            const auto odd = std::count_if(text.begin(), text.end(), [](QChar c) { return c.unicode() < 32 && !c.isSpace(); });
            if (!text.trimmed().isEmpty() && !text.contains(QChar(0)) && odd * 20 <= text.size()) p = imp::fromSongText(base, text, groups, prefColor);
            if (p.cues_size()) path = finishImport(p, base); }
        else if (ext == "pptx") { if (imp::fromPptx(data, base, p, QDir(mediaRoot).filePath(base), backgrounds)) path = finishImport(p, base); }
        else if (ext == "probundle") {
            QString name;
            if (imp::importBundle(data, QDir(mediaRoot).filePath(base), p, &name)) path = finishImport(p, name.isEmpty() ? base : name);
        } else if (ext == "proplaylist") {
            if (!data.startsWith("PK")) { if (!app()->importPlaylistFile(f)) failed << fi.fileName(); continue; }
            QList<rv::data::Playlist> pls;
            QStringList written;
            if (!imp::importPlaylist(data, app()->libraryDir(), QDir(mediaRoot).filePath(base), pls, &written, makeRoom)) { failed << fi.fileName(); continue; }
            pp22::Documents d;
            for (const auto &pl : pls) *d.library.mutable_root_node()->mutable_playlists()->add_playlists() = pl;
            pp22::add(d);
            made << written;
            continue;
        }
        if (path.isEmpty()) { failed << fi.fileName(); continue; }
        made << path;
        if (addToPlaylist && !app()->currentPlaylist().isEmpty()) app()->addToPlaylist(path, at < 0 ? -1 : at++);
    }
    app()->refreshLibrary();
    if (!failed.isEmpty()) {
        Notifications::instance()->post("import", tr("Import failed: %1").arg(failed.join(", ")));
        emit importFailed(failed);
    }
    return made;
}

bool LibraryOps::exportPresentation(const QString &path, const QString &dest)
{
    auto *p = DocStore::instance()->get(path);
    return p && pro::savePresentation(AppController::toLocalFile(dest), *p);
}

static imp::ExportOptions exportOptions(const QString &outside)
{
    const QDir root(app()->proRoot());
    return {QStringList{root.filePath("Libraries"), root.filePath("Media")} + DocStore::instance()->mediaDirs(), outside == "include"};
}

static QVariantMap finishExport(const QByteArray &data, const imp::ExportReport &rep, const QString &dest, const QString &outside)
{
    const bool confirm = outside == "ask" && !rep.outside.isEmpty();
    bool ok = false;
    if (!confirm && !data.isEmpty()) {
        QSaveFile f(AppController::toLocalFile(dest));
        ok = f.open(QIODevice::WriteOnly) && f.write(data) == data.size() && f.commit();
    }
    return {{"ok", ok}, {"confirm", confirm}, {"outside", rep.outside}, {"rejected", rep.rejected}, {"missing", rep.missing}};
}

QVariantMap LibraryOps::exportBundle(const QString &path, const QString &dest, const QString &outside)
{
    auto *p = DocStore::instance()->get(path);
    imp::ExportReport rep;
    const QByteArray data = p ? imp::exportBundle(*p, QFileInfo(path).completeBaseName(), DocStore::instance()->mediaDirs(), exportOptions(outside), &rep) : QByteArray();
    return finishExport(data, rep, dest, outside);
}

bool LibraryOps::exportText(const QString &path, const QString &dest)
{
    auto *p = DocStore::instance()->get(path);
    if (!p) return false;
    QSaveFile f(AppController::toLocalFile(dest));
    return f.open(QIODevice::WriteOnly) && f.write(imp::reflowText(*p).toUtf8() + '\n') >= 0 && f.commit();
}

QVariantMap LibraryOps::exportPlaylist(const QString &uuid, const QString &dest, const QString &outside)
{
    auto *pl = app()->playlistNode(uuid);
    const QStringList libs{app()->libraryDir(), QDir(app()->proRoot()).filePath("Libraries")};
    imp::ExportReport rep;
    const QByteArray data = pl ? imp::exportPlaylist(*pl, libs, DocStore::instance()->mediaDirs(), exportOptions(outside), &rep) : QByteArray();
    return finishExport(data, rep, dest, outside);
}

int LibraryOps::exportLibrary(const QString &library, const QString &destDir)
{
    const QString src = app()->libraryDir(library), dst = QDir(AppController::toLocalFile(destDir)).filePath(library);
    if (QDir::cleanPath(src) == QDir::cleanPath(dst)) { Notifications::instance()->post("export", tr("%1 was not exported: that folder is the library itself.").arg(library)); return 0; }
    QDir().mkpath(dst);
    int n = 0;
    QStringList failed;
    for (const QFileInfo &fi : QDir(src).entryInfoList({"*.pro"}, QDir::Files)) {
        const QString path = fi.absoluteFilePath();
        if (DocStore::instance()->isDirty(path)) DocStore::instance()->save(path);
        QFile in(path);
        QSaveFile out(QDir(dst).filePath(fi.fileName()));   // takes the place of an earlier export, whole or not at all
        bool ok = in.open(QIODevice::ReadOnly) && out.open(QIODevice::WriteOnly);
        if (ok) { const QByteArray data = in.readAll(); ok = in.error() == QFile::NoError && out.write(data) == data.size() && out.commit(); }
        if (ok) ++n; else failed << fi.completeBaseName();
    }
    if (!failed.isEmpty()) Notifications::instance()->post("export", tr("Export of %1 is not complete. Not written: %2").arg(library, failed.join(", ")));
    return n;
}

QUrl LibraryOps::saveUrl(const QString &path, const QString &extension)
{
    return QUrl::fromLocalFile(QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)).filePath(QFileInfo(path).completeBaseName() + "." + extension));
}

// ---------------------------------------------------------------- arrangements

QVariantList LibraryOps::arrangements(const QString &path)
{
    QVariantList out;
    if (auto *p = DocStore::instance()->get(path))
        for (const auto &a : p->arrangements()) out << QVariantMap{{"uuid", pro::uuid(a.uuid())}, {"name", QString::fromStdString(a.name())}};
    return out;
}

QVariantList LibraryOps::arrangementGroups(const QString &path, const QString &arrangement)
{
    QVariantList out;
    auto *p = DocStore::instance()->get(path);
    if (!p) return out;
    QHash<QString, const rv::data::Group *> byId;
    for (const auto &g : p->cue_groups()) byId.insert(pro::uuid(g.group().uuid()), &g.group());
    auto add = [&](const QString &id) {
        if (auto *g = byId.value(id)) out << QVariantMap{{"uuid", id}, {"name", QString::fromStdString(g->name())}, {"color", pro::color(g->color(), true)}};
    };
    if (arrangement.isEmpty()) { for (const auto &g : p->cue_groups()) add(pro::uuid(g.group().uuid())); return out; }
    for (const auto &a : p->arrangements())
        if (pro::uuid(a.uuid()) == arrangement.toUpper())
            for (const auto &id : a.group_identifiers()) add(pro::uuid(id));
    return out;
}

static Presentation::Arrangement *findArr(Presentation *p, const QString &id)
{
    for (auto &a : *p->mutable_arrangements())
        if (pro::uuid(a.uuid()) == id.toUpper()) return &a;
    return nullptr;
}

QString LibraryOps::newArrangement(const QString &path, const QString &name, bool fromMaster)
{
    auto *p = DocStore::instance()->get(path);
    if (!p) return {};
    auto *a = p->add_arrangements();
    pro::newUuid(a->mutable_uuid());
    a->set_name(name.toStdString());
    if (fromMaster)
        for (const auto &g : p->cue_groups()) *a->add_group_identifiers() = g.group().uuid();
    *p->mutable_selected_arrangement() = a->uuid();
    commit(path);
    return pro::uuid(a->uuid());
}

QString LibraryOps::duplicateArrangement(const QString &path, const QString &arrangement)
{
    auto *p = DocStore::instance()->get(path);
    auto *src = p ? findArr(p, arrangement) : nullptr;
    if (!src) return {};
    Presentation::Arrangement copy = *src;
    pro::newUuid(copy.mutable_uuid());
    copy.set_name(copy.name() + " " + tr("copy").toStdString());
    *p->add_arrangements() = copy;
    commit(path);
    return pro::uuid(copy.uuid());
}

void LibraryOps::renameArrangement(const QString &path, const QString &arrangement, const QString &name)
{
    auto *p = DocStore::instance()->get(path);
    if (auto *a = p && !name.trimmed().isEmpty() ? findArr(p, arrangement) : nullptr) { a->set_name(name.toStdString()); commit(path); app()->arrangementRenamed(path, arrangement, name); }
}

void LibraryOps::deleteArrangement(const QString &path, const QString &arrangement)
{
    auto *p = DocStore::instance()->get(path);
    if (!p) return;
    for (int i = 0; i < p->arrangements_size(); ++i)
        if (pro::uuid(p->arrangements(i).uuid()) == arrangement.toUpper()) {
            p->mutable_arrangements()->DeleteSubrange(i, 1);
            if (pro::uuid(p->selected_arrangement()) == arrangement.toUpper()) p->clear_selected_arrangement();
            commit(path);
            return;
        }
}

void LibraryOps::setArrangementGroups(const QString &path, const QString &arrangement, const QStringList &groups)
{
    auto *p = DocStore::instance()->get(path);
    auto *a = p ? findArr(p, arrangement) : nullptr;
    if (!a) return;
    a->clear_group_identifiers();
    for (const QString &g : groups) a->add_group_identifiers()->set_string(g.toUpper().toStdString());
    commit(path);
}

// ---------------------------------------------------------------- library / playlist extras

QVariantMap LibraryOps::docInfo(const QString &path)
{
    struct Info { QDateTime mtime; QVariantMap map; };
    static QHash<QString, Info> cache;
    const QFileInfo fi(path);
    auto it = cache.find(path);
    if (it != cache.end() && it->mtime == fi.lastModified()) return it->map;
    Presentation p;
    QVariantMap m{{"modified", fi.lastModified()}};
    if (pro::loadPresentation(path, p)) {
        m["category"] = QString::fromStdString(p.category());
        if (p.last_date_used().seconds() > 0) m["lastUsed"] = QDateTime::fromSecsSinceEpoch(p.last_date_used().seconds());
        for (const auto &a : p.arrangements())
            if (pro::uuid(a.uuid()) == pro::uuid(p.selected_arrangement())) m["arrangement"] = QString::fromStdString(a.name());
        m["slides"] = p.cues_size();
    }
    cache.insert(path, {fi.lastModified(), m});
    return m;
}

bool LibraryOps::renameLibrary(const QString &from, const QString &wanted)
{
    if (wanted.trimmed().isEmpty()) return false;
    const QString to = pp22::cleanName(wanted);
    if (to == from) return true;
    if (QFileInfo::exists(app()->libraryDir(to))) return false;
    if (!QDir().rename(app()->libraryDir(from), app()->libraryDir(to))) return false;
    app()->folderRenamed(app()->libraryDir(from), app()->libraryDir(to));
    if (app()->currentLibrary() == from) app()->setCurrentLibrary(to);
    emit app()->librariesChanged();
    return true;
}

bool LibraryOps::deleteLibrary(const QString &name)
{
    if (app()->libraries().size() <= 1) return false;
    const QString dir = app()->libraryDir(name);
    QStringList songs;
    for (QDirIterator it(dir, {"*.pro"}, QDir::Files, QDirIterator::Subdirectories); it.hasNext();) songs << it.next();
    if (!pro::trash(dir)) return false; // never delete permanently: the caller shows the error
    for (const QString &f : std::as_const(songs)) DocStore::instance()->forget(f);
    if (songs.contains(app()->selectedPath())) app()->setSelectedPath({});
    if (app()->currentLibrary() == name) app()->setCurrentLibrary(app()->libraries().value(0));
    emit app()->librariesChanged();
    emit app()->playlistsChanged();   // items of it are marked as missing
    return true;
}

void LibraryOps::reveal(const QString &path)
{
    const QFileInfo fi(AppController::toLocalFile(path));
    QDesktopServices::openUrl(QUrl::fromLocalFile(fi.isDir() ? fi.absoluteFilePath() : fi.absolutePath()));
}

static rv::data::Playlist *parentOf(rv::data::Playlist *n, const QString &uuid, int *index)
{
    if (!n->has_playlists()) return nullptr;
    auto *arr = n->mutable_playlists()->mutable_playlists();
    for (int i = 0; i < arr->size(); ++i) {
        if (pro::uuid(arr->Get(i).uuid()) == uuid.toUpper()) { *index = i; return n; }
        if (auto *f = parentOf(arr->Mutable(i), uuid, index)) return f;
    }
    return nullptr;
}

void imp::renew(rv::data::Playlist &pl)
{
    pro::newUuid(pl.mutable_uuid());
    if (pl.has_items()) for (auto &it : *pl.mutable_items()->mutable_items()) pro::newUuid(it.mutable_uuid());
    if (pl.has_playlists()) for (auto &c : *pl.mutable_playlists()->mutable_playlists()) renew(c);
}

QString LibraryOps::duplicatePlaylist(const QString &uuid)
{
    int i = -1;
    auto *parent = parentOf(app()->playlistDocument().mutable_root_node(), uuid, &i);
    if (!parent) return {};
    auto *arr = parent->mutable_playlists()->mutable_playlists();
    rv::data::Playlist copy = arr->Get(i);
    imp::renew(copy);
    copy.set_name(copy.name() + " " + tr("copy").toStdString());
    *arr->Add() = copy;
    for (int k = arr->size() - 1; k > i + 1; --k) arr->SwapElements(k, k - 1);
    app()->commitPlaylists();
    return pro::uuid(copy.uuid());
}

bool LibraryOps::movePlaylist(const QString &uuid, const QString &newParent, const QString &nextTo, bool after)
{
    auto *root = app()->playlistDocument().mutable_root_node();
    int i = -1;
    auto *parent = parentOf(root, uuid, &i);
    if (!parent) return false;
    rv::data::Playlist moving = parent->playlists().playlists(i);
    if (!nextTo.isEmpty()) {
        int at = -1;
        if (nextTo.toUpper() == uuid.toUpper() || parentOf(&moving, nextTo, &at) || !parentOf(root, nextTo, &at)) return false;
        parent->mutable_playlists()->mutable_playlists()->DeleteSubrange(i, 1);
        auto *dst = parentOf(root, nextTo, &at);
        auto *list = dst->mutable_playlists()->mutable_playlists();
        *list->Add() = moving;
        for (int k = list->size() - 1; k > at + after; --k) list->SwapElements(k, k - 1);
        app()->commitPlaylists();
        return true;
    }
    // refuse moving a folder into itself or a descendant
    int dummy;
    if (!newParent.isEmpty() && (newParent.toUpper() == uuid.toUpper() || parentOf(&moving, newParent, &dummy))) return false;
    parent->mutable_playlists()->mutable_playlists()->DeleteSubrange(i, 1);
    auto *dst = newParent.isEmpty() ? root : app()->playlistNode(newParent);
    if (!dst || dst->type() == rv::data::Playlist::TYPE_PLAYLIST) dst = root;
    *dst->mutable_playlists()->add_playlists() = moving;
    app()->commitPlaylists();
    return true;
}

void LibraryOps::setItemDestination(int index, bool announcements)
{
    auto *pl = app()->playlistNode(app()->currentPlaylist());
    if (!pl || index < 0 || index >= pl->items().items_size() || !pl->items().items(index).has_presentation()) return;
    pl->mutable_items()->mutable_items(index)->mutable_presentation()->set_content_destination(
        announcements ? rv::data::Action::CONTENT_DESTINATION_ANNOUNCEMENTS : rv::data::Action::CONTENT_DESTINATION_GLOBAL);
    app()->commitPlaylists();
}

static QString templateDir() { return QDir(app()->proRoot()).filePath("Templates/Playlists"); }

bool LibraryOps::saveAsPlaylistTemplate(const QString &uuid)
{
    auto *pl = app()->playlistNode(uuid);
    if (!pl) return false;
    QDir().mkpath(templateDir());
    QSaveFile f(imp::uniqueFile(templateDir(), QString::fromStdString(pl->name()), "plt"));
    return f.open(QIODevice::WriteOnly) && f.write(QByteArray::fromStdString(pl->SerializeAsString())) >= 0 && f.commit();
}

QStringList LibraryOps::playlistTemplates()
{
    QStringList out;
    for (const QFileInfo &fi : QDir(templateDir()).entryInfoList({"*.plt"}, QDir::Files, QDir::Name)) out << fi.completeBaseName();
    return out;
}

bool LibraryOps::deletePlaylistTemplate(const QString &templateName)
{
    return playlistTemplates().contains(templateName) && pro::trash(QDir(templateDir()).filePath(templateName + ".plt"));
}

QString LibraryOps::newPlaylistFromTemplate(const QString &templateName)
{
    QFile f(QDir(templateDir()).filePath(templateName + ".plt"));
    rv::data::Playlist pl;
    if (!f.open(QIODevice::ReadOnly) || !pl.ParseFromString(f.readAll().toStdString())) return {};
    imp::renew(pl);
    QSet<QString> taken;
    for (const QVariant &p : app()->playlists()) taken << p.toMap()["name"].toString();
    const QString name = QString::fromStdString(pl.name());
    for (int i = 2; taken.contains(QString::fromStdString(pl.name())); ++i) pl.set_name(QString("%1 %2").arg(name).arg(i).toStdString());
    *app()->playlistDocument().mutable_root_node()->mutable_playlists()->add_playlists() = pl;
    app()->commitPlaylists();
    return pro::uuid(pl.uuid());
}
