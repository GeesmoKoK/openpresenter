#pragma once
#include <QColor>
#include <QString>
#include <QVector>
#include "presentation.pb.h"
#include "propresenter.pb.h"

// Helpers around ProPresenter's protobuf documents. The protobuf messages are the
// in-memory model, so unknown/unsupported fields survive a load -> save round trip.
namespace pro {

bool loadPresentation(const QString &path, rv::data::Presentation &out);
bool parsePresentation(const QByteArray &data, rv::data::Presentation &out);   // any version up to 22
void adoptNewLists(rv::data::Presentation &p);
bool savePresentation(const QString &path, const rv::data::Presentation &doc);
// to the trash, never for good. False when it is still there: Qt may only have copied it (read-only folder)
bool trash(const QString &path);
bool loadPlaylist(const QString &path, rv::data::PlaylistDocument &out);
bool savePlaylist(const QString &path, const rv::data::PlaylistDocument &doc);

QString uuid(const rv::data::UUID &u);
void newUuid(rv::data::UUID *u);
QColor color(const rv::data::Color &c, bool ignoreAlpha = false);
void setColor(rv::data::Color *c, const QColor &q);

struct SlideRef {
    int cueIndex = -1;
    QString groupName;
    QColor groupColor;
    QString label;
    QColor labelColor;
    QString hotKey;
};
// Slides in playback order: selected (or given) arrangement, else group order, else cue order.
QVector<SlideRef> slidesInOrder(const rv::data::Presentation &p, const QString &arrangementUuid = {});
QStringList idsInOrder(const rv::data::Presentation &p, const QString &arrangementUuid = {});   // the same as cue uuids

// A place in the play order: a row or, when its slide was taken out, the gap before that row (-1: before everything).
struct Place { int row = -1; bool there = false; };
// Where the place of slide `id` is after an edit that turned the order `before` into `after`. A slide may be in it several times.
Place follow(const QStringList &before, Place at, const QString &id, const QStringList &after);

// The slide carried by a cue (its first ACTION_TYPE_PRESENTATION_SLIDE action), or nullptr.
const rv::data::PresentationSlide *slideOf(const rv::data::Cue &cue);
rv::data::PresentationSlide *mutableSlideOf(rv::data::Cue *cue);
// Media (background) actions of a cue.
QVector<const rv::data::Action *> mediaActions(const rv::data::Cue &cue);

// Local path for a ProPresenter URL. Falls back to searching by file name in mediaDirs
// so documents made on another machine still find their media.
QString resolveUrl(const rv::data::URL &url, const QStringList &mediaDirs = {});
QString storedPath(const rv::data::URL &url);   // where it says the file is, there or not
void setFileUrl(rv::data::URL *url, const QString &localPath);

QString slideText(const rv::data::Slide &s);

rv::data::Presentation newPresentation(const QString &name);
// Appends a cue with one text slide; returns the cue index.
int addTextSlide(rv::data::Presentation &p, const QString &text, const QString &groupUuid = {});
rv::data::Graphics::Element defaultTextElement(const QString &text, double w = 1920, double h = 1080);

} // namespace pro
