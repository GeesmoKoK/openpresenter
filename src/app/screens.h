#pragma once
#include <QObject>
#include <QQmlEngine>
#include <QQuickPaintedItem>
#include <QSize>
#include <QTimer>
#include <QVariantList>
#include <functional>
#include "docstore.h"
#include "proworkspace.pb.h"

// Output system (SPEC §1.6, §2.5, §4.1–4.6, §4.26): audience/stage screens and their outputs,
// looks, masks, stage-layout mappings, stage-only destination, announcements layer, test patterns.
// Persisted ProPresenter-compatible as rv.data.ProPresenterWorkspace in <config>/Workspace/ProPresenterWorkspace.
class Screens : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(int revision READ revision NOTIFY changed)          // bumps on any config change (use in bindings)
    Q_PROPERTY(QVariantList screens READ screens NOTIFY changed)
    Q_PROPERTY(QVariantList displays READ displays NOTIFY displaysChanged)
    Q_PROPERTY(QVariantList outputWindows READ outputWindows NOTIFY outputWindowsChanged)
    Q_PROPERTY(QVariantList looks READ looks NOTIFY changed)
    Q_PROPERTY(QString liveLook READ liveLook NOTIFY changed)       // uuid of the look the live look was made from
    Q_PROPERTY(QString liveLookName READ liveLookName NOTIFY changed)
    Q_PROPERTY(double liveLookDuration READ liveLookDuration NOTIFY changed)
    Q_PROPERTY(QVariantList masks READ masks NOTIFY changed)
    Q_PROPERTY(bool audienceEnabled READ audienceEnabled WRITE setAudienceEnabled NOTIFY outputWindowsChanged)
    Q_PROPERTY(bool stageEnabled READ stageEnabled WRITE setStageEnabled NOTIFY outputWindowsChanged)
    Q_PROPERTY(bool stageOnly READ stageOnly WRITE setStageOnly NOTIFY audienceChanged)
    Q_PROPERTY(QString audiencePath READ audiencePath NOTIFY audienceChanged)
    Q_PROPERTY(int audienceSlide READ audienceSlide NOTIFY audienceChanged)          // what to show, for a SlideView (see Pin); -1 = nothing
    Q_PROPERTY(QString announcementPath READ announcementPath NOTIFY announcementsChanged)
    Q_PROPERTY(int announcementSlide READ announcementSlide NOTIFY announcementsChanged)
    Q_PROPERTY(int announcementRow READ announcementRow NOTIFY announcementsChanged)
    Q_PROPERTY(QString announcementItem READ announcementItem NOTIFY announcementsChanged)
    Q_PROPERTY(QVariantMap testPattern READ testPattern WRITE setTestPattern NOTIFY testPatternChanged)
    Q_PROPERTY(QVariantMap layerSources READ layerSources NOTIFY layerSourcesChanged)
    Q_PROPERTY(bool identify MEMBER m_identify NOTIFY identifyChanged)
public:
    static Screens *instance();
    static Screens *create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(instance(), QJSEngine::CppOwnership); return instance(); }
    // Testing / custom location. Empty = <AppConfigLocation>/Workspace.
    static QString configDir();

    int revision() const { return m_rev; }
    QVariantList screens() const;
    QVariantList displays() const;
    QVariantList outputWindows() const;
    QVariantList looks() const;
    QString liveLook() const;
    QString liveLookName() const { return QString::fromStdString(m_ws.live_audience_look().name()); }
    double liveLookDuration() const { return m_ws.live_audience_look().transition_duration(); }
    QVariantList masks() const;
    bool audienceEnabled() const { return m_audienceOn; }
    void setAudienceEnabled(bool on);
    bool stageEnabled() const { return m_stageOn; }
    void setStageEnabled(bool on);
    bool stageOnly() const { return m_stageOnly; }
    void setStageOnly(bool on);
    QString audiencePath() const { return m_audPath; }
    int audienceSlide() const { return m_audSlide ? m_audSlide->id : -1; }
    int audienceCue() const { return m_audSlide ? m_audSlide->index : -1; }     // index in the document, -1 also when that slide was deleted
    QString announcementPath() const { return m_ann.path; }
    int announcementSlide() const { return m_ann.id(); }
    int announcementCue() const { return m_ann.cue(); }
    QString announcementItem() const { return m_annItem; }     // playlist item it was started with
    int announcementRow() const { return m_ann.row(); }
    QVariantMap testPattern() const { return m_testPattern; }
    void setTestPattern(const QVariantMap &m) { m_testPattern = m; emit testPatternChanged(); }
    QVariantMap layerSources() const { return m_layerSources; }

    // ---- screens (type: "audience" | "stage"; arrangement: "single" | "mirror" | "grouped" | "edgeblend")
    Q_INVOKABLE QString addScreen(const QString &type, const QString &arrangement = "single", const QString &display = {}, const QString &name = {});
    Q_INVOKABLE void removeScreen(const QString &uuid);
    Q_INVOKABLE QVariantMap screen(const QString &uuid) const;
    Q_INVOKABLE QVariantList screensOfType(const QString &type, bool enabledOnly = true) const;
    Q_INVOKABLE QString firstScreen(const QString &type) const;
    Q_INVOKABLE QSize canvasSize(const QString &uuid) const;
    // keys: name, color, colorEnabled, enabled, rows, columns, count (outputs for mirror/edge blend)
    Q_INVOKABLE void setScreen(const QString &uuid, const QString &key, const QVariant &value);
    // keys: display, name, width, height, refresh, x, y, renderFormat, videoDelay, hdrNits, keyMode, blend,
    // alphaMode, alphaDisplay, gamma, blackLevel, red, green, blue, brightness, contrast, rotation,
    // aspectLocked, cornerPin, tlx tly trx try blx bly brx bry (unit corner offsets), placeholder
    Q_INVOKABLE void setOutput(const QString &uuid, int index, const QString &key, const QVariant &value);
    // edge blend i (between output i and i+1): width (overlap px), radius, intensity, mode, blackLevel
    Q_INVOKABLE void setEdgeBlend(const QString &uuid, int index, const QString &key, const QVariant &value);

    // ---- looks. lookUuid "live" edits the live look.
    Q_INVOKABLE QString addLook(const QString &name = {}, const QString &copyFrom = {});
    Q_INVOKABLE void removeLook(const QString &uuid);
    Q_INVOKABLE void renameLook(const QString &uuid, const QString &name);
    Q_INVOKABLE void setLookDuration(const QString &uuid, double seconds);
    // keys: slide, media, liveVideo, announcements, props, messages (bool), mask (uuid), theme ("file#slide" of the alternate theme, or "")
    Q_INVOKABLE QVariantMap lookLayers(const QString &lookUuid, const QString &screenUuid) const;
    Q_INVOKABLE void setLookLayer(const QString &lookUuid, const QString &screenUuid, const QString &key, const QVariant &value);
    std::function<void(const QString &)> themeUsers(const QString &file);   // call it with the new file: the Looks that use the theme follow
    Q_INVOKABLE void makeLookLive(const QString &uuid);
    // What a screen shows right now: lookLayers("live") + color (screen color or transparent).
    Q_INVOKABLE QVariantMap liveLayers(const QString &screenUuid) const;

    // ---- masks (preset: letterbox | pillarbox | frame | top | bottom | blank)
    Q_INVOKABLE QString addMask(const QString &name, const QString &preset = "frame", double amount = 0.1);
    Q_INVOKABLE void removeMask(const QString &uuid);
    Q_INVOKABLE void renameMask(const QString &uuid, const QString &name);
    Q_INVOKABLE QVariantMap maskPreset(const QString &uuid) const;   // {preset, amount} its shapes come from; preset "" = drawn by hand
    Q_INVOKABLE void setMaskPreset(const QString &uuid, const QString &preset, double amount);
    // Opens the mask as a one-slide document for the slide editor and returns its path; edits flow back into the mask.
    Q_INVOKABLE QString editMask(const QString &uuid);
    const rv::data::ProMask *mask(const QString &uuid) const;

    // ---- stage layout per stage screen (layout uuid; empty = first layout)
    Q_INVOKABLE QString stageLayout(const QString &screenUuid) const;
    Q_INVOKABLE void setStageLayout(const QString &screenUuid, const QString &layoutUuid);

    // ---- announcements layer (presentations whose destination is Announcements)
    Q_INVOKABLE bool isAnnouncement(const QString &path) const;
    Q_INVOKABLE void setDestination(const QString &path, bool announcements, int item = -1);   // item: of the open playlist, only that one
    Q_INVOKABLE void triggerAnnouncement(const QString &path, int cue, const QString &itemUuid = {}, const QString &arrangement = {}, int row = -1);
    Q_INVOKABLE bool nextAnnouncement() { return stepAnnouncement(1); }   // false: it was the last slide
    Q_INVOKABLE void previousAnnouncement() { stepAnnouncement(-1); }
    bool goToAnnouncement(int row);   // of the announcement on air
    void advanceAnnouncement();   // Go To Next of the live announcement is due
    Q_INVOKABLE void clearAnnouncements();

    // ---- misc
    Q_INVOKABLE void showTestPattern(bool on) { m_testPattern["active"] = on; emit testPatternChanged(); }
    Q_INVOKABLE void setLayerSource(const QString &layer, const QUrl &qmlUrl);
    Q_INVOKABLE QString mediaScaling(const QString &file) const;   // fit | fill | stretch | blur
    Q_INVOKABLE void setMediaScaling(const QString &file, const QString &mode); // file empty = default
    Q_INVOKABLE void toggleWindowedOutput(const QString &screenUuid);
    // UI hook: windows "screens" | "looks" | "stageEditor" | "testPatterns" | "masks" | "transitions:slide" | "transitions:media"
    Q_INVOKABLE void openWindow(const QString &name) { emit windowRequested(name); }
    Q_INVOKABLE bool save() const;
    Q_INVOKABLE void reload();

    const rv::data::ProPresenterWorkspace &workspace() const { return m_ws; }
    // Edits a part of the workspace other modules own (video inputs, capture settings), saves and notifies.
    void editWorkspace(const std::function<void(rv::data::ProPresenterWorkspace &)> &edit) { edit(m_ws); edited(); }

signals:
    void changed();
    void displaysChanged();
    void outputWindowsChanged();
    void audienceChanged();
    void announcementsChanged();
    void testPatternChanged();
    void layerSourcesChanged();
    void identifyChanged();
    void windowRequested(const QString &name);

private:
    explicit Screens(QObject *parent = nullptr);
    void edited(bool outputs = false);
    void ensureDefaults();
    rv::data::ProPresenterScreen *find(const QString &uuid);
    const rv::data::ProPresenterScreen *find(const QString &uuid) const;
    rv::data::ProAudienceLook *findLook(const QString &uuid);
    const rv::data::ProAudienceLook *findLook(const QString &uuid) const;
    void syncAudience();
    bool stepAnnouncement(int delta);
    void fireAnnouncement(int cue, int row);
    void runExternal(const QString &type, const QVariantMap &params); // Actions::externalAction

    rv::data::ProPresenterWorkspace m_ws;
    int m_rev = 0;
    QString m_editMask;
    bool m_audienceOn = false, m_stageOn = false, // off until switched on: a first launch must not cover the operator display
         m_stageOnly = false, m_identify = false;
    QString m_audPath, m_annItem;   // m_annItem: playlist item it was started with
    PinRef m_audSlide;
    OnAir m_ann;
    QVariantMap m_testPattern, m_layerSources;
    QStringList m_windowed;
    QTimer m_annTimer;
};

// Paints a mask (ProMask.base_slide) over the output: black shapes block, the rest stays visible (SPEC §4.5).
class MaskView : public QQuickPaintedItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString mask MEMBER m_mask NOTIFY maskChanged)
public:
    explicit MaskView(QQuickItem *parent = nullptr);
    void paint(QPainter *p) override;
signals:
    void maskChanged();
private:
    QString m_mask;
};
