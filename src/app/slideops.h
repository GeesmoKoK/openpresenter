#pragma once
#include <QObject>
#include <QQmlEngine>
#include <QColor>
#include <QVariantMap>
#include "cue.pb.h"

// Slide-level edits on a document (add, duplicate, delete, group, enable). Saves after each edit.
class SlideOps : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
public:
    explicit SlideOps(QObject *parent = nullptr) : QObject(parent) {}
    Q_INVOKABLE int addSlide(const QString &path, const QString &text, int afterCue = -1);
    Q_INVOKABLE int duplicateSlide(const QString &path, int cue);
    Q_INVOKABLE QVariantList duplicateSlides(const QString &path, const QVariantList &cues);   // copies after the last one
    // Rows of the view (its arrangement; "-" = Master) before (side -1) or after (1) row `to`; returns the moved cues.
    Q_INVOKABLE QVariantList moveSlides(const QString &path, const QVariantList &rows, int to, int side, const QString &arrangement);
    Q_INVOKABLE void deleteSlide(const QString &path, int cue);
    Q_INVOKABLE void deleteSlides(const QString &path, QVariantList cues);
    // Group ▸ {name, color, hotKey, uuid}: from this slide to the end of its group
    Q_INVOKABLE void assignGroup(const QString &path, int cue, const QVariantMap &group);
    Q_INVOKABLE void toggleEnabled(const QString &path, int cue);
    Q_INVOKABLE void setEnabled(const QString &path, int cue, bool on);
    Q_INVOKABLE void copyText(const QString &path, const QVariantList &cues);
    Q_INVOKABLE void setText(const QString &path, int cue, const QString &text);
    // a copy of the cue with its own ids, next to refCue (in its group) or, with -1, at the end; the new cue
    static int insertCue(const QString &path, rv::data::Cue cue, int refCue, bool before = false);
    static rv::data::Cue mediaCue(const rv::data::Action &media);   // an empty slide with that media
    // slide clipboard of Show mode; cut = copySlides + deleteSlides
    Q_INVOKABLE void copySlides(const QString &path, const QVariantList &cues);
    Q_INVOKABLE bool canPaste() const;
    Q_INVOKABLE QVariantList pasteSlides(const QString &path, int afterCue);   // the new cues
    Q_INVOKABLE void setHotKey(const QString &path, int cue, const QString &key);   // "A", "F8"...; "" = none
    // CCLI Editor: {title, author, artist, publisher, album, year, song, display}
    Q_INVOKABLE QVariantMap ccli(const QString &path) const;
    Q_INVOKABLE void setCcli(const QString &path, const QVariantMap &m);
    Q_INVOKABLE void setLabel(const QString &path, int cue, const QString &label, const QColor &color);
};
