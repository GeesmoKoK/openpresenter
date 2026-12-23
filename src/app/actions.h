#pragma once
#include <QElapsedTimer>
#include <QObject>
#include <QQmlEngine>
#include <QTimer>
#include <QVariantMap>
#include "action.pb.h"
#include "cue.pb.h"
#include "docstore.h"

// Runtime action engine (SPEC §4.17) + Go To Next auto-advance (§3.1.4).
// Every enabled action of a triggered cue runs after its own delay_time. Actions whose target
// system belongs to another module are emitted as externalAction(type, params) — see actionTypes().
//
// QML map form of an action: {type, name, enabled, delay, uuid, raw (base64 of the original
// protobuf, so fields the editor does not show survive)} + type parameters (see toMap()).
class Actions : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(double autoAdvanceRemaining READ autoAdvanceRemaining NOTIFY autoAdvanceChanged) // seconds, -1 = none
    Q_PROPERTY(double autoAdvanceTotal READ autoAdvanceTotal NOTIFY autoAdvanceChanged)
public:
    static Actions *instance();
    static Actions *create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(instance(), QJSEngine::CppOwnership); return instance(); }

    static QVariantMap toMap(const rv::data::Action &a);
    static rv::data::Action fromMap(const QVariantMap &m);
    Q_INVOKABLE static QString describe(const QVariantMap &m);
    static void notFound(const QVariantMap &action);   // tells the operator that what it is about is gone
    // what a Library Playlist action starts: {playlist, index, item, kind} (no index: nothing to start), or a Presentation action: {path}; {} = not found
    static QVariantMap startOf(const QVariantMap &m);
    Q_INVOKABLE static QVariantList actionTypes();          // palette: [{type, name, category}]
    Q_INVOKABLE static QVariantList midiDevices();
    Q_INVOKABLE void addToSlide(const QString &path, int cue, const QVariantMap &action);
    // the action with that uuid, or the first that reads the same (another slide of a selection)
    Q_INVOKABLE void removeFromSlide(const QString &path, int cue, const QVariantMap &action);
    Q_INVOKABLE static QVariantMap newAction(const QString &type);

    Q_INVOKABLE void runMap(const QVariantMap &m) { run(fromMap(m)); }
    Q_INVOKABLE void runMaps(const QVariantList &list, bool announcement = false);
    void cancelWaiting() { if (!m_acting) ++m_cleared; }   // delayed actions that have not run yet
    Q_INVOKABLE void clearTarget(int target, bool announcements = false);
    Q_INVOKABLE void cancelAutoAdvance();
    bool busy() const { return m_busy > 0; }   // inside an action: what it triggers is not the operator (timeline recording)
    Q_INVOKABLE void showTab(const QString &tab) { emit tabRequested(tab); } // View ▸ Timers/Messages/... selects a Show Controls tab
    Q_INVOKABLE void demo();   // sample show-controls content (screenshots / first run)

    // actions attached to a slide (everything but the slide content itself) and its Go To Next timer
    Q_INVOKABLE QVariantList slideActions(const QString &path, int cue) const;
    Q_INVOKABLE void setSlideActions(const QString &path, int cue, const QVariantList &actions);
    Q_INVOKABLE QVariantMap goToNext(const QString &path, int cue) const;   // {seconds, loop, random}
    Q_INVOKABLE void setGoToNext(const QString &path, int cue, double seconds, const QString &target, bool afterMedia = false); // next | first | random; 0 s = off; afterMedia: when the slide's video or audio ends

    // `announcement`: of a slide on the announcements layer. Its media, transport and clear actions stay on that layer.
    void run(const rv::data::Action &a, bool announcement = false);   // honours delay_time
    void runNow(const rv::data::Action &a, bool announcement = false);
    void runList(const google::protobuf::RepeatedPtrField<rv::data::Action> &list, bool skipSlides = false, bool announcement = false);
    void runCue(const QString &path, int cue, bool announcement = false);

    // Go To Next: seconds until auto-advance for a cue (0 = none), and the cue index it targets.
    static double autoAdvanceSeconds(const rv::data::Cue &cue, double slideShowDuration);
    static int autoAdvanceTarget(const QVector<int> &order, const QVector<bool> &enabled, int current, rv::data::Cue::CompletionTargetType type, int explicitCue = -1);

    // {cue, row} that follows what is on air when its time is over; cue -1 = none, row -1 = its first row
    static std::pair<int, int> advanceTarget(const OnAir &live);

    double autoAdvanceRemaining() const;
    double autoAdvanceTotal() const { return m_advanceTotal; }

signals:
    // type: look, mask, stageLayout, slideDestination, videoInput, audioInput, mediaBinPlaylist,
    // capture, background, announcementsPresentation, announcementsClear,
    // videoStream, externalPresentation, multiScreen, unknown. params = toMap(action).
    void externalAction(const QString &type, const QVariantMap &params);
    void actionRun(const QVariantMap &params);
    void autoAdvanceChanged();
    void tabRequested(const QString &tab);

private:
    explicit Actions(QObject *parent = nullptr);
    void advance();            // Go To Next is due
    static bool waitsFor(const QString &path, int cue, const QString &file, bool audio);
    void onMediaEnded(const QString &file, bool audio);
    void scheduleAdvance(const QString &path, int cue);
    bool m_acting = false;    // running an action: what that clears does not cancel its neighbours
    int m_cleared = 0, m_slideCleared = 0, m_mediaCleared = 0, m_audioCleared = 0;   // counts; actions still waiting from before the operator cleared do not run
    bool m_ofSlide = false;   // running the actions of a slide, or what those start
    int m_busy = 0;
    int m_depth = 0;   // guard: macros, playlists and presentations that start themselves
    QTimer m_advance, m_advanceTick;
    QElapsedTimer m_advanceClock;
    double m_advanceTotal = 0;
    QString m_advancePath;
    int m_advanceSlide = -1;   // Pin number
};
