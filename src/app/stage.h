#pragma once
#include <QElapsedTimer>
#include <QObject>
#include <QQmlEngine>
#include <QQuickPaintedItem>
#include <QTimer>
#include <QVariantList>
#include "stage.pb.h"

// Stage layouts (SPEC §4.10). A layout is a slide whose elements carry data links (current/next
// slide, notes, clock, timers, stage message, video countdown...). Stored ProPresenter-compatible
// as rv.data.Stage.Document in <config>/Workspace/Stage.
class StageLayouts : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QVariantList layouts READ layouts NOTIFY changed)
    Q_PROPERTY(int revision READ revision NOTIFY changed)
    Q_PROPERTY(QVariantList presets READ presets CONSTANT)
    Q_PROPERTY(QVariantList objectKinds READ objectKinds CONSTANT)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY changed)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY changed)
public:
    static StageLayouts *instance();
    static StageLayouts *create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(instance(), QJSEngine::CppOwnership); return instance(); }
    rv::data::Stage::Document &document() { return m_doc; }   // raw access for imports, followed by commitDocument()
    void commitDocument() { edited(); }

    QVariantList layouts() const;
    int revision() const { return m_rev; }
    QVariantList presets() const;
    QVariantList objectKinds() const;

    Q_INVOKABLE QString addLayout(const QString &preset = "blank", const QString &name = {});
    Q_INVOKABLE QString duplicateLayout(const QString &uuid);
    Q_INVOKABLE void removeLayout(const QString &uuid);
    Q_INVOKABLE void renameLayout(const QString &uuid, const QString &name);
    Q_INVOKABLE QString layoutName(const QString &uuid) const;
    // Layout shown on a stage screen: its mapping, else the first layout.
    Q_INVOKABLE QString layoutFor(const QString &screenUuid) const;
    Q_INVOKABLE QVariantList elements(const QString &layoutUuid) const;
    Q_INVOKABLE int addObject(const QString &layoutUuid, const QString &kind);
    Q_INVOKABLE void removeElement(const QString &layoutUuid, int index);
    Q_INVOKABLE void raiseElement(const QString &layoutUuid, int index, bool toFront);
    // keys: x y w h name text fontSize flash flashColor timer triggers format timerFormat.<unit> screen; the look: setElementProp
    Q_INVOKABLE void setElement(const QString &layoutUuid, int index, const QString &key, const QVariant &value);
    Q_INVOKABLE void setBackground(const QString &layoutUuid, const QColor &c);
    // the inspector of the Edit mode on a stage object: same keys as EditorOps::props / setProp. {} = no such object
    Q_INVOKABLE QVariantMap elementProps(const QString &layoutUuid, int index) const;
    Q_INVOKABLE void setElementProp(const QString &layoutUuid, int index, const QString &key, const QVariant &value);
    Q_INVOKABLE void undo() { restore(m_undo, m_redo); }
    Q_INVOKABLE void redo() { restore(m_redo, m_undo); }
    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }

    const rv::data::Stage::Layout *layout(const QString &uuid) const;
    rv::data::Stage::Layout *layout(const QString &uuid);
    const rv::data::Stage::Document &document() const { return m_doc; }
    bool save() const;
    void reload();
    // Kind of a stage element, derived from its data links ("slideText", "clock", ..., "text", "shape").
    static QString kindOf(const rv::data::Slide::Element &e);
    Q_INVOKABLE bool showsMessage(const QString &screenUuid) const;   // its layout has a place for the stage message

    // Linked text, for slides as well as stage layouts.
    struct Extra { int element; QRectF r; QString kind; int cue; };                      // objects painted by the caller
    static bool linked(const rv::data::Slide &s);
    static void resolve(rv::data::Slide *s, bool flash = false, bool sample = false, QVector<Extra> *extras = nullptr);
    static void link(rv::data::Slide::Element *e, const QString &kind);      // replaces the data link; "" removes it
    // Text of a "Text File" object, or why it is not shown. Layouts come from anywhere: only text files (.txt .csv .json .xml,
    // 64 KiB) under the library, the media folders or a folder the operator picked in the editor on this computer are read.
    static QString feedText(const QString &file, bool *ok = nullptr);
    static bool setLinkOption(rv::data::Slide::Element *e, const QString &key, const QVariant &v); // timer, triggers, format, timerFormat.<unit>, those of linkOptions
    // the other choices of a linked object, for LinkOptions.qml: [{key, label, value, values, names}]; without names it is a text
    static QVariantList linkOptions(const rv::data::Slide::Element &e);
    static QVariantMap timerFormat(const rv::data::Slide::Element &e);   // timermath::formatMap of a timer or countdown

signals:
    void changed();
    void restored(const QString &layout);   // undo or redo changed this one

private:
    explicit StageLayouts(QObject *parent = nullptr);
    void edited(const QString &merge = {});   // edits with the same key in quick succession are one undo step
    void restore(QVector<std::string> &from, QVector<std::string> &to);
    rv::data::Stage::Document m_doc;
    QVector<std::string> m_undo, m_redo;      // whole documents: they are small
    std::string m_saved;                      // the document as of the last edit
    QString m_lastMerge;
    QElapsedTimer m_lastEdit;
    int m_rev = 0;
};

// Paints a stage layout with live data. Screen Preview objects are left to QML (StageDisplay).
class StageView : public QQuickPaintedItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString layout MEMBER m_layout NOTIFY layoutChanged)
    Q_PROPERTY(bool editing MEMBER m_editing NOTIFY layoutChanged)   // sample text for empty data links
    Q_PROPERTY(QRectF contentRect READ contentRect NOTIFY geometryUpdated) // layout area inside the item (letterboxed)
public:
    explicit StageView(QQuickItem *parent = nullptr);
    void paint(QPainter *p) override;
    QRectF contentRect() const;
signals:
    void layoutChanged();
    void geometryUpdated();
protected:
    void geometryChange(const QRectF &n, const QRectF &o) override { QQuickPaintedItem::geometryChange(n, o); emit geometryUpdated(); }
private:
    QString m_layout;
    bool m_editing = false, m_phase = false;
    QTimer m_tick;
};
