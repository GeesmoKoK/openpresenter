#pragma once
#include <QObject>
#include <QQmlEngine>
#include <QColor>

// Slide-level edits on a document (add, duplicate, delete, group, enable). Saves after each edit.
class SlideOps : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
public:
    explicit SlideOps(QObject *parent = nullptr) : QObject(parent) {}
    Q_INVOKABLE int addSlide(const QString &path, const QString &text, int afterCue = -1);
    Q_INVOKABLE int duplicateSlide(const QString &path, int cue);
    Q_INVOKABLE void deleteSlide(const QString &path, int cue);
    Q_INVOKABLE void setGroup(const QString &path, int cue, const QString &groupUuid);
    Q_INVOKABLE QString newGroup(const QString &path, int cue, const QString &name, const QColor &color = QColor("#3E90DF"));
    Q_INVOKABLE void toggleEnabled(const QString &path, int cue);
    Q_INVOKABLE void copyText(const QString &path, int cue);
    Q_INVOKABLE void setText(const QString &path, int cue, const QString &text);
    Q_INVOKABLE void setLabel(const QString &path, int cue, const QString &label, const QColor &color);
};
