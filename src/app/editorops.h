#pragma once
#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QQuickPaintedItem>
#include <QSet>
#include <QTimer>
#include <QVariantMap>
#include <functional>
#include "prodoc.h"

#include <QQuickTextDocument>
class QTextDocument;

// Presentation Editor state + every edit it can make (SPEC §3.2). One editor at a time, so the
// state (document, slide, selection) lives here and inspector fields bind to props[key].
// Every edit snapshots the document for undo, mutates the protobuf in place and autosaves.
class EditorOps : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY targetChanged)
    Q_PROPERTY(int cue READ cue WRITE setCue NOTIFY targetChanged)
    Q_PROPERTY(QVariantList selection READ selection WRITE setSelection NOTIFY selectionChanged)
    Q_PROPERTY(QVariantList elements READ elements NOTIFY elementsChanged)
    Q_PROPERTY(QVariantMap props READ props NOTIFY propsChanged)
    Q_PROPERTY(QSizeF slideSize READ slideSize NOTIFY elementsChanged)
    Q_PROPERTY(int editingIndex READ editingIndex NOTIFY editingChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY undoChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY undoChanged)
    Q_PROPERTY(bool canPaste READ canPaste NOTIFY clipboardChanged)
    Q_PROPERTY(qreal dpi READ dpi CONSTANT)
public:
    static EditorOps *instance();
    static EditorOps *create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(instance(), QJSEngine::CppOwnership); return instance(); }

    QString path() const { return m_path; }
    void setPath(const QString &p);
    int cue() const { return m_cue; }
    void setCue(int c);
    QVariantList selection() const { return m_sel; }
    void setSelection(const QVariantList &s);
    QVariantList elements() const { return m_elements; }
    QVariantMap props() const { return m_props; }
    QSizeF slideSize() const;
    int editingIndex() const { return m_editIndex; }
    bool canUndo() const { return lastOf(m_undo) >= 0; }
    bool canRedo() const { return lastOf(m_redo) >= 0; }
    bool canPaste() const { return !m_clip.isEmpty(); }
    qreal dpi() const;

    // keys: element keys apply to the selection; "slide.*" to the slide; "pres.*" to the presentation
    Q_INVOKABLE void setProp(const QString &key, const QVariant &value);
    Q_INVOKABLE QVariantMap textStyle() const;             // of the selection; setProp("textStyle", map) applies it as one undo step
    Q_INVOKABLE static double textShift(QQuickTextDocument *doc);
    Q_INVOKABLE static void pasteText(QQuickTextDocument *doc, int start, int end);
    Q_INVOKABLE void pastePlain();                         // while typing: clipboard text in the style at the cursor
    Q_INVOKABLE void beginGesture() { m_lastMerge.clear(); m_gesture = true; }   // until endGesture all is one step, however long it takes
    Q_INVOKABLE void endGesture() { m_gesture = false; }
    Q_INVOKABLE double textFit(QQuickTextDocument *doc) const;   // how much the text being edited is scaled in its box
    Q_INVOKABLE double quickFit(QQuickTextDocument *doc, const QString &path, const QVariantMap &text) const;
    Q_INVOKABLE void setGeometry(int index, double x, double y, double w, double h);
    Q_INVOKABLE void setRotation(int index, double deg);
    Q_INVOKABLE void nudge(double dx, double dy);
    Q_INVOKABLE int insert(const QString &kind, const QVariant &arg = {}); // text | shape (arg=type) | media (file) | web (url) | videoInput | ticker
    Q_INVOKABLE void removeSelected();
    Q_INVOKABLE void duplicateSelected();
    Q_INVOKABLE void copySelected();
    Q_INVOKABLE void cutSelected() { copySelected(); removeSelected(); }
    Q_INVOKABLE void paste();
    Q_INVOKABLE void selectAll();
    Q_INVOKABLE void arrange(const QString &op);           // front | forward | backward | back
    Q_INVOKABLE void moveElement(int from, int to);
    Q_INVOKABLE void align(const QString &op);             // left hcenter right top vcenter bottom distH distV
    Q_INVOKABLE void setElementFlag(int index, const QString &key, const QVariant &v); // object list toggles
    Q_INVOKABLE void fitTextHeight(int index);
    Q_INVOKABLE void moveBuild(int from, int to);
    Q_INVOKABLE void addGuide(bool vertical, double location);
    Q_INVOKABLE void removeGuide(int i);
    Q_INVOKABLE void undo(const QString &path = {}) { restore(m_undo, m_redo, path); }   // of that document, else of the one being edited
    Q_INVOKABLE void redo(const QString &path = {}) { restore(m_redo, m_undo, path); }
    // on-canvas rich text editing
    Q_INVOKABLE void beginText(QQuickTextDocument *doc, int index);
    Q_INVOKABLE void endText(bool commit = true);
    // UI audit hooks: OPENPRESENTER_EDIT_SELECT=<index>, OPENPRESENTER_EDIT_TAB=<n>, OPENPRESENTER_EDIT_TEXT=1, OPENPRESENTER_EDIT_CMD=<command,…>
    Q_INVOKABLE QString env(const QString &name) const;   // OPENPRESENTER_X also reads the old AMBON_X
    Q_INVOKABLE void setTextSelection(int start, int end);
    // wrap SlideOps calls made from the editor so adding/deleting slides is one undo step
    // Toolbar ▸ Text (SPEC §1.2 #2): style every text element of these cues (all cues when empty) as one undo step;
    // keys as in props()/setProp: font.family font.size bold italic underline color align tstroke.* tshadow.*
    Q_INVOKABLE int formatSlides(const QString &path, const QVariantList &cues, const QVariantMap &style);
    Q_INVOKABLE QVariantMap slideTextStyle(const QString &path, int cue) const;   // props of the first text element
    // (path: the document, when it is not the one in the editor). Always pair them with try/finally: nothing is saved in between.
    Q_INVOKABLE void beginSlideOp(const QString &path = {});
    Q_INVOKABLE void endSlideOp();
    // Quick Edit: the texts of one slide in TextEdits of their own. quickTexts: props() + {uuid, cueUuid} of each text element.
    Q_INVOKABLE QVariantList quickTexts(const QString &path, int cue) const;
    Q_INVOKABLE QString quickLoad(QQuickTextDocument *doc, const QString &path, const QVariantMap &text) const;   // the baseline for quickSave
    Q_INVOKABLE bool quickSave(const QString &path, const QVariantList &texts);   // [{uuid, cueUuid, doc, baseline}]: the changed ones, as one undo step
    // one undoable, autosaved edit of any document; edits with the same merge key in quick succession are one undo step
    void editDocument(const QString &path, const QString &merge, const std::function<void(rv::data::Presentation &)> &fn);

    // shared with tests: applies one text-format key to a cursor range
    static bool applyTextFormat(QTextDocument *doc, int start, int end, const QString &key, const QVariant &v);
    // shared with the Stage Editor: the inspector values of one element of any slide, and one change to them
    static QVariantMap elementProps(const rv::data::Slide::Element &se);
    static void setElementProp(rv::data::Slide &s, rv::data::Slide::Element &se, const QString &key, const QVariant &v);

signals:
    void targetChanged();
    void selectionChanged();
    void elementsChanged();
    void propsChanged();
    void editingChanged();
    void undoChanged();
    void clipboardChanged();
    void slideEdited(const QString &path); // immediate (thumbnails follow after autosave)

private:
    // private on purpose: a public default constructor makes QML build its own second instance instead of calling create()
    explicit EditorOps(QObject *parent = nullptr);
    bool eventFilter(QObject *o, QEvent *e) override;
    rv::data::Presentation *doc() const;
    rv::data::PresentationSlide *pslide() const;
    rv::data::Slide *slide() const;
    QList<int> selIdx() const;
    void snap(const QString &merge = {});
    void changedElsewhere(const QString &path);
    static std::string stateOf(const QString &path);
    void edited();
    void refresh();
    struct Snap { QString path; int cue; std::string data; };
    struct SlideOp { QString path; std::string state; QVector<Snap> redo; };
    void flush();
    qsizetype lastOf(const QVector<Snap> &l, const QString &path = {}) const;
    void restore(QVector<Snap> &from, QVector<Snap> &to, const QString &path);
    void setSlideProp(const QString &key, const QVariant &v);
    void setPresProp(const QString &key, const QVariant &v);
    int addElement(const rv::data::Graphics::Element &e);

    QString m_path;
    int m_cue = -1;
    QVariantList m_sel, m_elements;
    QVariantMap m_props;
    QVector<Snap> m_undo, m_redo;
    QList<SlideOp> m_ops;   // begun and not ended yet: what the document was
    QHash<QString, std::string> m_known;   // documents with a history or in view, as they were after the last change
    QString m_lastMerge;
    bool m_gesture = false;
    qint64 m_lastTime = 0;
    QSet<QString> m_pending;
    QTimer m_saveTimer;
    QList<std::string> m_clip; // serialized Slide.Element
    QPointer<QQuickTextDocument> m_editDoc;
    std::string m_editBaseline;
    bool m_own = false; // the current DocStore change comes from this editor
    int m_editIndex = -1, m_selStart = 0, m_selEnd = 0;
};

// The slide being edited, without the element whose text is open in the on-canvas editor.
class EditorSlideView : public QQuickPaintedItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(int skip MEMBER m_skip NOTIFY changed)
public:
    explicit EditorSlideView(QQuickItem *parent = nullptr);
    void paint(QPainter *p) override;
signals:
    void changed();
private:
    int m_skip = -1;
};
