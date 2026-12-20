#pragma once
#include <QQuickPaintedItem>
#include <QColor>

// Paints one slide of a document (DocStore path + cue index), scaled to the item.
// Used by thumbnails, previews and the output windows.
class SlideView : public QQuickPaintedItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY changed)
    Q_PROPERTY(int cue READ cue WRITE setCue NOTIFY changed)
    Q_PROPERTY(bool textOnly MEMBER m_textOnly NOTIFY changed)
    Q_PROPERTY(bool transparent MEMBER m_transparent NOTIFY changed)       // no black fill (output overlay)
    Q_PROPERTY(bool showBackground MEMBER m_showBackground NOTIFY changed) // presentation/slide background colours
    Q_PROPERTY(QColor textColor MEMBER m_textColor NOTIFY changed)
public:
    explicit SlideView(QQuickItem *parent = nullptr);
    void paint(QPainter *p) override;
    QString path() const { return m_path; }
    void setPath(const QString &p) { if (p != m_path) { m_path = p; emit changed(); } }
    int cue() const { return m_cue; }
    void setCue(int c) { if (c != m_cue) { m_cue = c; emit changed(); } }

signals:
    void changed();

private:
    QString m_path;
    int m_cue = -1;
    bool m_textOnly = false, m_transparent = false, m_showBackground = true;
    QColor m_textColor;
};
