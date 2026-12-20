#include <QCommandLineParser>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>
#include <QFileInfo>
#include "appcontroller.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    app.setOrganizationName("Ambon");
    app.setApplicationName("Ambon");
    QQuickStyle::setStyle("Basic");

    // Automation hooks used by tests and the UI audit loop.
    QCommandLineParser cli;
    cli.addHelpOption();
    QCommandLineOption open("open", "Select a .pro document.", "file");
    QCommandLineOption mode("mode", "show|edit|reflow|bible", "mode");
    QCommandLineOption trigger("trigger", "Trigger slide row N of the selected document.", "row");
    QCommandLineOption shot("screenshot", "Save a screenshot of the main window and quit.", "png");
    QCommandLineOption size("size", "Window size WxH.", "size", "1920x1080");
    cli.addOptions({open, mode, trigger, shot, size});
    cli.process(app);

    QQmlApplicationEngine engine;
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("Ambon", "Main");
    if (engine.rootObjects().isEmpty()) return 1;
    auto *win = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    auto *ctl = AppController::instance();

    if (cli.isSet(open)) ctl->setSelectedPath(QFileInfo(cli.value(open)).absoluteFilePath());
    if (cli.isSet(mode)) win->setProperty("mode", cli.value(mode));
    if (cli.isSet(trigger)) {
        int row = cli.value(trigger).toInt();
        QTimer::singleShot(100, ctl, [ctl, row] { for (int i = 0; i <= row; ++i) ctl->next(); });
    }
    if (cli.isSet(shot)) {
        QStringList wh = cli.value(size).split('x');
        win->resize(wh.value(0).toInt(), wh.value(1).toInt());
        QString file = cli.value(shot);
        QTimer::singleShot(2500, win, [win, file] {
            win->grabWindow().save(file);
            QCoreApplication::quit();
        });
    }
    return app.exec();
}
