#pragma once
#include <QByteArray>
#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QQmlEngine>
#include <QTcpServer>
#include <optional>

class QTcpSocket;

// HTTP remote control (SPEC §4.25): the /v1 REST paths and a small web page at "/".
// Off by default and only on 127.0.0.1. Other computers can connect only with "LAN access" on AND a password set; once
// there is a password every request needs it. Answers never hold file paths or the contents of documents, only names,
// states and the text of the live and next slides.
class NetworkApi : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool running READ running NOTIFY changed)
    Q_PROPERTY(bool lan READ lan NOTIFY changed)           // reachable from other computers
    Q_PROPERTY(bool hasPassword READ hasPassword NOTIFY changed)
    Q_PROPERTY(QString url READ url NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
public:
    static NetworkApi *instance();
    static NetworkApi *create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(instance(), QJSEngine::CppOwnership); return instance(); }

    bool running() const { return m_server.isListening(); }
    bool lan() const { return running() && m_server.serverAddress() != QHostAddress(QHostAddress::LocalHost); }
    bool hasPassword() const;
    QString url() const;
    QString error() const { return m_error; }
    Q_INVOKABLE void setPassword(const QString &text);     // stored as a salted hash; empty removes it

    struct Reply { int status = 200; QByteArray body, type = "application/json"; };
    // One complete request, head and body. Public for the tests.
    Reply handle(const QByteArray &head, const QByteArray &body);

    static constexpr int kMaxHead = 16 * 1024, kMaxBody = 64 * 1024, kMaxClients = 32, kTimeout = 10000;

signals:
    void changed();

private:
    explicit NetworkApi(QObject *parent = nullptr);
    void apply();
    void accept();
    void read(QTcpSocket *s);
    void send(QTcpSocket *s, const Reply &r);
    bool authorized(const QByteArray &header);
    Reply route(const QByteArray &method, const QStringList &path, const QByteArray &body);

    QHash<QTcpSocket *, QByteArray> m_in;
    QByteArray m_goodAuth;   // the last Authorization header that was right, so that the slow hash runs once
    QElapsedTimer m_lastWrong;
    QString m_error;
    QTcpServer m_server;     // last: its sockets go first and still use m_in
};
