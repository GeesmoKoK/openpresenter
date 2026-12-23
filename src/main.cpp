#include <QCommandLineParser>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlExpression>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>
#include <QFileInfo>
#include "appcontroller.h"
#include "actions.h"
#include "networkapi.h"
#include "screens.h"
#include "settings.h"
#include "updates.h"

// The QML module lives in a static library: reference its registration so the linker keeps it.
extern void qml_register_types_OpenPresenter();

int main(int argc, char *argv[])
{
#ifdef Q_OS_LINUX
    // Qt 6.10's PipeWire backend can segfault while listing audio devices at startup (race in
    // QAudioDeviceMonitor, ~1 in 60 launches). pipewire-pulse serves the same devices safely.
    if (!qEnvironmentVariableIsSet("QT_AUDIO_BACKEND")) qputenv("QT_AUDIO_BACKEND", "pulseaudio");
#endif
    [[maybe_unused]] volatile auto keepTypes = &qml_register_types_OpenPresenter;
    QGuiApplication app(argc, argv);
    app.setOrganizationName("OpenPresenter");
    app.setApplicationName("OpenPresenter");
    app.setApplicationVersion(OPENPRESENTER_VERSION);
    app.setDesktopFileName("openpresenter");
    app.setWindowIcon(QIcon(":/openpresenter/icon.png"));
    Prefs::migrateSettings();   // settings of the app's former name, copied once
    QQuickStyle::setStyle("Basic");
    for (const char *f : {"Segoe UI Variable", "Segoe UI", "Noto Sans"})   // one typeface for the whole interface; none of them (macOS): the system's own
        if (QFontDatabase::hasFamily(f)) { QFont ui = QGuiApplication::font(); ui.setFamily(f); QGuiApplication::setFont(ui); break; }

    // Automation hooks used by tests and the UI audit loop.
    QCommandLineParser cli;
    cli.addHelpOption();
    cli.addVersionOption();
    QCommandLineOption open("open", "Select a .pro document.", "file");
    QCommandLineOption mode("mode", "show|edit|reflow|bible", "mode");
    QCommandLineOption trigger("trigger", "Trigger slide row N of the selected document.", "row");
    QCommandLineOption shot("screenshot", "Save a screenshot of the main window and quit.", "png");
    QCommandLineOption size("size", "Window size WxH.", "size", "1920x1080");
    QCommandLineOption showTab("show-tab", "Show Controls tab: audio|stage|timers|messages|props|macros.", "tab");
    QCommandLineOption demo("demo-controls", "Create sample timers/messages/props/macros and show one of each.");
    QCommandLineOption toolWindow("open-window", "Output tool window: screens|looks|stageEditor|testPatterns|masks|transitions:slide.", "name");
    QCommandLineOption windowed("windowed", "Open the first audience and stage screens as windowed outputs.");
    QCommandLineOption shotWindow("shot-window", "Take the screenshot of the window whose title contains this text.", "title");
    QCommandLineOption eval("eval", "Run a QML expression in the main window before the screenshot.", "js");
    cli.addOptions({eval, open, mode, trigger, shot, size, showTab, demo, toolWindow, windowed, shotWindow});
    cli.process(app);
    app.setProperty("noDisplayOutputs", cli.isSet(shot));

    QQmlApplicationEngine engine;
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("OpenPresenter", "Main");
    if (engine.rootObjects().isEmpty()) return 1;
    auto *win = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    auto *ctl = AppController::instance();
    Actions::instance(); // action engine + show-controls modules
    NetworkApi::instance();      // off unless enabled in Settings > Network
    Prefs::instance()->syncInBackground();
    if (!cli.isSet(shot)) QTimer::singleShot(3000, Updates::instance(), [] { Updates::instance()->checkAtStartup(); });
    if (!cli.isSet(shot) && Prefs::instance()->value("screens/enableAtLaunch").toBool()) {
        Screens::instance()->setAudienceEnabled(true);
        Screens::instance()->setStageEnabled(true);
    }
    if (cli.isSet(showTab))
        if (auto *sc = win->findChild<QObject *>("showControls"))
            sc->setProperty("current", QStringList{"audio", "stage", "timers", "messages", "props", "macros"}.indexOf(cli.value(showTab)));
    if (cli.isSet(demo)) QTimer::singleShot(200, ctl, [] { Actions::instance()->demo(); });

    if (cli.isSet(open)) ctl->setSelectedPath(QFileInfo(cli.value(open)).absoluteFilePath());
    if (cli.isSet(mode)) win->setProperty("mode", cli.value(mode));
    if (cli.isSet(trigger)) {
        int row = cli.value(trigger).toInt();
        QTimer::singleShot(100, ctl, [ctl, row] { for (int i = 0; i <= row; ++i) ctl->next(); });
    }
    if (cli.isSet(toolWindow)) QTimer::singleShot(200, win, [n = cli.value(toolWindow)] { Screens::instance()->openWindow(n); });
    if (cli.isSet(eval)) QTimer::singleShot(900, win, [win, js = cli.value(eval)] {
        QQmlExpression e(qmlContext(win), win, js);
        e.evaluate();
        if (e.hasError()) qWarning() << e.error();
    });
    if (cli.isSet(windowed))
        for (const QString &t : {QString("audience"), QString("stage")})
            if (auto *s = Screens::instance(); !s->screen(s->firstScreen(t)).value("windowed").toBool()) s->toggleWindowedOutput(s->firstScreen(t));
    if (cli.isSet(shot)) {
        QStringList wh = cli.value(size).split('x');
        win->resize(wh.value(0).toInt(), wh.value(1).toInt());
        QString file = cli.value(shot);
        QTimer::singleShot(2500, win, [win, file, title = cli.value(shotWindow)] {
            QQuickWindow *target = win;
            if (!title.isEmpty())
                for (QWindow *w : QGuiApplication::allWindows())
                    if (auto *q = qobject_cast<QQuickWindow *>(w); q && q != win && q->title().contains(title)) target = q;
            target->grabWindow().save(file);
            QCoreApplication::quit();
        });
    }
    return app.exec();
}
