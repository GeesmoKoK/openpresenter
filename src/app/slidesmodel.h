#pragma once
#include <QAbstractListModel>
#include <QQmlEngine>
#include "prodoc.h"

// Slides of one presentation in play order (arrangement aware), for the slide grid.
class SlidesModel : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY pathChanged)
    Q_PROPERTY(QString arrangement READ arrangement WRITE setArrangement NOTIFY arrangementChanged)
    // set for a playlist item: "-" (Master) or an arrangement, shown instead of the document's; "" outside playlists
    Q_PROPERTY(QString itemArrangement READ itemArrangement WRITE setItemArrangement NOTIFY itemArrangementChanged)
    Q_PROPERTY(QVariantList arrangements READ arrangements NOTIFY contentChanged)
    Q_PROPERTY(QVariantList groups READ groups NOTIFY contentChanged)
    Q_PROPERTY(int count READ count NOTIFY contentChanged)
public:
    enum Roles { CueRole = Qt::UserRole + 1, NumberRole, GroupRole, GroupColorRole, LabelRole, LabelColorRole,
                 HotKeyRole, TextRole, EnabledRole, NotesRole, GroupIdRole, ActionsRole, AdvanceRole, MediaRole, MissingRole };
    explicit SlidesModel(QObject *parent = nullptr);
    int rowCount(const QModelIndex & = {}) const override { return m_rows.size(); }
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString path() const { return m_path; }
    void setPath(const QString &p);
    QString arrangement() const { return m_arrangement; }   // "" = Master
    QString itemArrangement() const { return m_item; }
    void setItemArrangement(const QString &a);
    void setArrangement(const QString &a);
    QVariantList arrangements() const;
    QVariantList groups() const;
    int count() const { return m_rows.size(); }
    Q_INVOKABLE int cueAt(int row) const { return row >= 0 && row < m_rows.size() ? m_rows[row].cueIndex : -1; }
    Q_INVOKABLE QString ownHotKey(int cue) const { const int r = rowOfCue(cue); return r < 0 ? QString() : m_rows[r].hotKey; }
    Q_INVOKABLE int rowOfCue(int cue) const;
    Q_INVOKABLE QVariantList followed(const QVariantList &rows) const;   // in contentChanged: where the slides of these rows are now, without those that are gone
    Q_INVOKABLE QVariantMap get(int row) const;   // every role of one row, by role name

signals:
    void pathChanged();
    void arrangementChanged();
    void itemArrangementChanged();
    void contentChanged();

private:
    void rebuild();
    QString m_path, m_arrangement, m_item;
    QVector<pro::SlideRef> m_rows;
    QVector<QString> m_groupIds;
    QStringList m_ids, m_before;   // cue uuids in play order, now and before the last change
};
