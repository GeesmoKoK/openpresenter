#pragma once
#include <QQuickPaintedItem>
#include <QColor>
#include <QElapsedTimer>
#include <QTimer>
#include "renderer.h"

// Plays the builds of the live slides (SPEC §3.2.4): one shared clock, so preview and outputs stay in step.
// next() is asked before moving to the following slide. Slides go by their Pin number, which an edit of the document does not change.
class Builds : public QObject {
    Q_OBJECT
public:
    static Builds *instance();
    void start(const QString &path, int cue);          // slide triggered: back to step 0
    bool next(const QString &path, int cue);           // plays the next click's builds; false = none left
    bool previous(const QString &path, int cue);
    // state of every element with builds, right now; false = this slide is not being played
    bool frame(const QString &path, int cue, QHash<int, render::ElementAnim> *out) const;
signals:
    void changed(const QString &path);
private:
    explicit Builds(QObject *parent = nullptr);
    struct Play { QString path; int cue; int step; double offset; QElapsedTimer clock; QVector<QVector<render::BuildEvent>> steps; };
    int find(const QString &path, int cue) const;
    void run(Play &p, bool animate);
    static double lengthOf(const Play &p);
    // newest first; older slides are kept while the slide transition still shows them
    QList<Play> m_plays;
    QTimer m_tick;
};

// Paints one slide of a document (DocStore path + cue index or Pin number), scaled to the item.
// Used by thumbnails, previews and the output windows.
class SlideView : public QQuickPaintedItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY changed)
    Q_PROPERTY(int cue READ cue WRITE setCue NOTIFY changed)
    Q_PROPERTY(bool textOnly MEMBER m_textOnly NOTIFY changed)
    Q_PROPERTY(bool hideText MEMBER m_hideText NOTIFY changed)             // Quick Edit draws the text itself
    Q_PROPERTY(bool transparent MEMBER m_transparent NOTIFY changed)       // no black fill (output overlay)
    Q_PROPERTY(bool showBackground MEMBER m_showBackground NOTIFY changed) // presentation/slide background colours
    Q_PROPERTY(bool live MEMBER m_live NOTIFY changed)                     // on air: builds play instead of showing the finished slide
    Q_PROPERTY(QString theme MEMBER m_theme NOTIFY changed)                // "theme file#slide": drawn restyled by it (alternate theme of a Look)
    Q_PROPERTY(QColor textColor MEMBER m_textColor NOTIFY changed)
public:
    explicit SlideView(QQuickItem *parent = nullptr);
    ~SlideView() override;
    void paint(QPainter *p) override;
    QString path() const { return m_path; }
    void setPath(const QString &p) { if (p != m_path) { m_path = p; emit changed(); } }
    int cue() const { return m_cue; }
    void setCue(int c) { if (c != m_cue) { m_cue = c; emit changed(); } }

signals:
    void changed();

private:
    QString m_path, m_theme;
    int m_cue = -1;
    bool m_textOnly = false, m_hideText = false, m_transparent = false, m_showBackground = true, m_live = false;
    QColor m_textColor;
    QElapsedTimer m_air;   // since the slide came on, for moving text
    QTimer m_links;   // linked text (clock, timers...) has to be looked up again
    QTimer m_media;   // path and cue change one after the other: look for videos once both are set
};
