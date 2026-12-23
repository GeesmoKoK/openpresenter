#pragma once
#include <QDateTime>
#include <QHash>
#include <QObject>
#include <QQmlEngine>
#include <QVariantList>

// Quick Search (SPEC §1.3, Ctrl+F): presentation names and slide text across every library.
class QuickSearch : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
public:
    explicit QuickSearch(QObject *parent = nullptr) : QObject(parent) {}
    // [{path, name, library, snippet, nameMatch}] — name matches first
    Q_INVOKABLE QVariantList search(const QString &query, int limit = 100);
    static QVariantList searchDirs(const QStringList &libraryDirs, const QString &query, int limit);

private:
    struct Doc { QDateTime mtime; QString name, text, foldedName, folded; };
    static QHash<QString, Doc> &cache();
};
