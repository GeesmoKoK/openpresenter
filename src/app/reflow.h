#pragma once
#include <QAbstractListModel>
#include <QColor>
#include <QQmlEngine>
#include "prodoc.h"

// Reflow mode (SPEC §3.3): one block of text per slide. The text is that of the slide's first text element.
namespace reflow {
// Both keep every format and chord of the text. at/the result count characters of the slide's plain text.
// Splits the slide at a cursor position; a line break next to the cursor becomes the slide break. The new slide has the
// look, elements and transition of the first one; actions, notes, label and hot key stay with the first. -1 = no text element.
int split(rv::data::Presentation &p, int cue, int at);
// Adds the text of `cue` to slide `into` and removes `cue`; `into` keeps its own data and gets the notes and the kinds of
// action it lacks. Returns the position where the added text starts, -1 if one of them has no text element.
int merge(rv::data::Presentation &p, int into, int cue);
}

// The blocks in document order (groups in the order of the file, whatever arrangement is selected). Changes of the
// document arrive as row changes, not as a reset, so the block being typed in stays alive. Edits go through EditorOps' undo.
class ReflowModel : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY pathChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
public:
    enum Roles { CueRole = Qt::UserRole + 1, TextRole, HasTextRole, GroupRole, GroupColorRole, LabelRole, LabelColorRole };
    explicit ReflowModel(QObject *parent = nullptr);
    int rowCount(const QModelIndex & = {}) const override { return m_rows.size(); }
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString path() const { return m_path; }
    void setPath(const QString &p);
    int count() const { return m_rows.size(); }
    Q_INVOKABLE int cueAt(int row) const { return row >= 0 && row < m_rows.size() ? m_rows[row].ref.cueIndex : -1; }
    Q_INVOKABLE QString uuidAt(int row) const { return row >= 0 && row < m_rows.size() ? m_rows[row].uuid : QString(); }
    Q_INVOKABLE QString groupAt(int row) const { return row >= 0 && row < m_rows.size() ? m_rows[row].ref.groupName : QString(); }
    Q_INVOKABLE int rowOf(const QString &uuid) const;
    Q_INVOKABLE void setText(int row, const QString &text);
    Q_INVOKABLE bool split(int row, int at);   // the second half is row + 1
    Q_INVOKABLE int merge(int row);            // with the row before it; returns the cursor position there, or -1

signals:
    void pathChanged();
    void countChanged();

private:
    struct Row { QString uuid; pro::SlideRef ref; bool hasText = false; std::string rtf; };   // text is parsed when a block is shown
    void sync();
    QString m_path;
    QVector<Row> m_rows;
};
