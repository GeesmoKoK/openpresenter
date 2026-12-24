#include "networkapi.h"
#include "notifications.h"
#include "appcontroller.h"
#include "audiobin.h"
#include "cleargroups.h"
#include "docstore.h"
#include "livevideo.h"
#include "macros.h"
#include "mediaengine.h"
#include "mediaplaylists.h"
#include "messages.h"
#include "prodoc.h"
#include "props.h"
#include "screens.h"
#include "settings.h"
#include "stage.h"
#include "timers.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QHostInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkInterface>
#include <QPasswordDigestor>
#include <QRandomGenerator>
#include <QTcpSocket>
#include <QTimer>
#include <QUrl>
#include <QUuid>
#include <cmath>

using Reply = NetworkApi::Reply;

static const char kPage[] = R"HTML(<!DOCTYPE html><html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>OpenPresenter</title><style>
body{background:#1c1c1e;color:#eee;font:16px system-ui,sans-serif;margin:0 auto;max-width:900px;padding:12px}
button{background:#3a3a3c;color:#eee;border:0;border-radius:8px;padding:12px 16px;margin:4px;font:inherit}button:active{background:#3d8ef7}
.on{background:#3d8ef7}#clear button{background:#8c2f33}#slides button{width:calc(50% - 8px);text-align:left;vertical-align:top}small{display:block;overflow:hidden;text-overflow:ellipsis;white-space:nowrap;min-height:1.3em}.big button{font-size:1.4em;width:46%}h2{font-size:.8em;color:#999;margin:18px 4px 4px;text-transform:uppercase}
.slide{white-space:pre-wrap;background:#000;border-radius:8px;padding:14px;margin:4px;min-height:2.6em;text-align:center}#next{opacity:.6}#err{color:#ff8080}
</style></head><body><div id="err" role="alert"></div><div class="slide" id="now"></div><div class="slide" id="next"></div>
<div class="big"><button data-u="trigger/previous">Previous</button><button data-u="trigger/next">Next</button></div>
<div id="clear"></div><h2>Presentation</h2><div id="slides"></div><h2>Macros</h2><div id="macros"></div><h2>Props</h2><div id="props"></div><h2>Messages</h2><div id="messages"></div><h2>Timers</h2><div id="timers"></div><h2>Looks</h2><div id="looks"></div>
<script>
const $=i=>document.getElementById(i),err=t=>$('err').textContent=t||'';
const api=async(u,o)=>{const r=await fetch('/v1/'+u,{...o,headers:{'X-OpenPresenter-Request':'1'}});if(!r.ok)throw new Error(r.status);return r.status==204?null:r.json()};
const go=u=>api(u).then(load).catch(e=>err('Not done ('+e.message+')'));
const btn=(p,t,u,on)=>{const b=document.createElement('button');b.textContent=t;b.className=on?'on':'';b.onclick=()=>go(u);p.append(b)};
document.querySelectorAll('[data-u]').forEach(b=>b.onclick=()=>go(b.dataset.u));
for(const l of['slide','media','props','messages','announcements','audio','video_input'])btn($('clear'),'Clear '+l.replace('_',' '),'clear/layer/'+l);
const last={};const fill=(id,l,f)=>{const s=JSON.stringify(l);if(last[id]===s)return;last[id]=s;$(id).replaceChildren();l.forEach(x=>f($(id),x))};
async function load(){try{
const s=await api('status/slide');$('now').textContent=s.current.text;$('next').textContent=s.next.text;
const a=await api('presentation/focused'),i=await api('presentation/slide_index');let n=0;
const live=i.presentation_index&&a.presentation&&i.presentation_index.presentation_id.uuid==a.presentation.id.uuid?i.presentation_index.index:-1;
fill('slides',a.presentation?a.presentation.groups.flatMap(g=>g.slides.map(x=>({t:(n+1)+' '+(x.label||g.name),w:x.text.trim().split('\n')[0],u:'presentation/'+a.presentation.id.uuid+'/'+n+'/trigger',on:n++==live}))):[],(p,x)=>{btn(p,x.t,x.u,x.on);const w=document.createElement('small');w.textContent=x.w;p.lastChild.append(w)});
fill('macros',await api('macros'),(p,x)=>btn(p,x.id.name,'macro/'+x.id.uuid+'/trigger'));
fill('props',await api('props'),(p,x)=>btn(p,x.id.name,'prop/'+x.id.uuid+(x.is_active?'/clear':'/trigger'),x.is_active));
fill('messages',await api('messages'),(p,x)=>btn(p,x.id.name,'message/'+x.id.uuid+(x.is_active?'/clear':'/trigger'),x.is_active));
const ts=await api('timers/current');fill('timers',ts.map(x=>({i:x.id,r:x.state!='stopped'})),(p,x)=>{btn(p,'','timer/'+x.i.uuid+(x.r?'/stop':'/start'),x.r);btn(p,'Reset','timer/'+x.i.uuid+'/reset')});
ts.forEach((x,i)=>$('timers').children[2*i].textContent=x.id.name+' '+x.time);
const c=await api('look/current');fill('looks',(await api('looks')).map(x=>({x,on:x.id.uuid==c.id.uuid})),(p,l)=>btn(p,l.x.id.name,'look/'+l.x.id.uuid+'/trigger',l.on));err()}catch(e){err('No connection ('+e.message+')')}}
(async function loop(){await load();setTimeout(loop,1000)})();
</script></body></html>)HTML";

// ---------------------------------------------------------------- server

NetworkApi *NetworkApi::instance()
{
    static NetworkApi *self = new NetworkApi(qApp);
    return self;
}

NetworkApi::NetworkApi(QObject *parent) : QObject(parent)
{
    connect(&m_server, &QTcpServer::newConnection, this, &NetworkApi::accept);
    connect(Prefs::instance(), &Prefs::changed, this, [this](const QString &k) { if (k.isEmpty() || k.startsWith("network/")) apply(); });
    apply();
}

bool NetworkApi::hasPassword() const { return !Prefs::instance()->value("network/passwordHash").toString().isEmpty(); }

QString NetworkApi::url() const
{
    if (!running()) return {};
    QString host = "127.0.0.1";
    if (lan())
        for (const QHostAddress &a : QNetworkInterface::allAddresses())
            if (a.protocol() == QAbstractSocket::IPv4Protocol && !a.isLoopback() && !a.isLinkLocal()) { host = a.toString(); break; }
    return QString("http://%1:%2/").arg(host).arg(m_server.serverPort());
}

void NetworkApi::apply()
{
    m_goodAuth.clear();
    m_server.close();
    for (QTcpSocket *s : m_in.keys()) s->abort();
    m_error.clear();
    auto *p = Prefs::instance();
    if (p->value("network/enabled").toBool()) {
        // no password, no LAN: the one place that decides who can connect
        const bool open = p->value("network/lan").toBool() && hasPassword();
        if (!m_server.listen(open ? QHostAddress(QHostAddress::AnyIPv4) : QHostAddress(QHostAddress::LocalHost), quint16(std::clamp(p->value("network/port", 50001).toInt(), 0, 65535))))
        { m_error = m_server.errorString(); Notifications::instance()->post("network", tr("Network control could not start: %1").arg(m_error)); }
    }
    emit changed();
}

static QByteArray hashOf(const QByteArray &password, const QByteArray &salt)
{
    return QPasswordDigestor::deriveKeyPbkdf2(QCryptographicHash::Sha256, password, salt, 20000, 32);
}

static bool sameBytes(const QByteArray &a, const QByteArray &b)
{
    int d = a.size() ^ b.size();
    for (int i = 0; i < std::min(a.size(), b.size()); ++i) d |= a[i] ^ b[i];
    return d == 0;
}

void NetworkApi::setPassword(const QString &text)
{
    QByteArray salt(16, 0);
    QRandomGenerator::system()->fillRange(reinterpret_cast<quint32 *>(salt.data()), 4);
    Prefs::instance()->setValue("network/passwordHash", text.isEmpty() ? QString() : QString::fromLatin1(salt.toHex() + ':' + hashOf(text.toUtf8(), salt).toHex()));
}

bool NetworkApi::authorized(const QByteArray &header)
{
    if (!hasPassword()) return !lan();
    if (!header.startsWith("Basic ")) return false;
    if (!m_goodAuth.isEmpty() && sameBytes(header, m_goodAuth)) return true;
    if (m_lastWrong.isValid() && m_lastWrong.elapsed() < 300) return false;   // guesses must not keep the show waiting for hashes
    const QByteArray pair = QByteArray::fromBase64(header.mid(6).trimmed());   // any user name
    const QList<QByteArray> stored = Prefs::instance()->value("network/passwordHash").toString().toLatin1().split(':');
    if (!pair.contains(':') || stored.size() != 2 || stored[1].isEmpty()) return false;
    if (!sameBytes(hashOf(pair.mid(pair.indexOf(':') + 1), QByteArray::fromHex(stored[0])), QByteArray::fromHex(stored[1]))) { m_lastWrong.start(); return false; }
    m_goodAuth = header;
    return true;
}

void NetworkApi::accept()
{
    while (QTcpSocket *s = m_server.nextPendingConnection()) {
        connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
        connect(s, &QObject::destroyed, this, [this, s] { m_in.remove(s); });
        if (m_in.size() >= kMaxClients) { s->abort(); continue; }
        m_in.insert(s, {});
        s->setReadBufferSize(kMaxHead + kMaxBody);
        connect(s, &QTcpSocket::readyRead, this, [this, s] { read(s); });
        QTimer::singleShot(kTimeout, s, [s] { s->abort(); });   // one request per connection
    }
}

// Value of a header, or null. Two different values of the same header make the request invalid.
static std::optional<QByteArray> header(const QByteArray &head, const QByteArray &name)
{
    std::optional<QByteArray> out;
    const auto lines = head.split('\n');
    for (int i = 1; i < lines.size(); ++i) {
        const int c = lines[i].indexOf(':');
        if (c > 0 && lines[i].left(c).toLower() == name) { if (out) return QByteArray("\n"); out = lines[i].mid(c + 1).trimmed(); }
    }
    return out;
}

static Reply fail(int status, const QByteArray &text) { return {status, QJsonDocument(QJsonObject{{"error", QString::fromLatin1(text)}}).toJson(QJsonDocument::Compact)}; }

void NetworkApi::read(QTcpSocket *s)
{
    if (!m_in.contains(s) || s->property("done").toBool()) { s->readAll(); return; }
    QByteArray &in = m_in[s];
    in += s->readAll();
    const int end = in.indexOf("\r\n\r\n");
    if (end > kMaxHead || (end < 0 && in.size() > kMaxHead)) { send(s, fail(431, "headers too large")); return; }
    if (end < 0) return;
    const QByteArray head = in.left(end);
    const auto len = header(head, "content-length");
    bool ok = true;
    const qlonglong size = len ? len->toLongLong(&ok) : 0;
    if (!ok || size < 0 || header(head, "transfer-encoding")) { send(s, fail(400, "a Content-Length is needed")); return; }
    if (size > kMaxBody) { send(s, fail(413, "body too large")); return; }
    if (in.size() < end + 4 + size) return;
    const Reply r = handle(head, in.mid(end + 4, size));
    s->setProperty("done", true);
    if (r.status == 401) QTimer::singleShot(1000, s, [this, s, r] { send(s, r); });   // slows down guessing
    else send(s, r);
}

void NetworkApi::send(QTcpSocket *s, const Reply &r)
{
    static const QHash<int, QByteArray> text{{200, "OK"}, {204, "No Content"}, {400, "Bad Request"}, {401, "Unauthorized"}, {403, "Forbidden"}, {404, "Not Found"},
                                             {405, "Method Not Allowed"}, {413, "Content Too Large"}, {431, "Request Header Fields Too Large"}};
    s->setProperty("done", true);
    QByteArray out = "HTTP/1.1 " + QByteArray::number(r.status) + ' ' + text.value(r.status) + "\r\nConnection: close\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\n"
                     "Content-Security-Policy: default-src 'none'; style-src 'unsafe-inline'; script-src 'unsafe-inline'; connect-src 'self'\r\n";
    if (r.status == 401) out += "WWW-Authenticate: Basic realm=\"OpenPresenter\", charset=\"UTF-8\"\r\n";
    if (r.status != 204) out += "Content-Type: " + r.type + "; charset=utf-8\r\nContent-Length: " + QByteArray::number(r.body.size()) + "\r\n";
    s->write(out + "\r\n" + r.body);
    s->disconnectFromHost();
}

Reply NetworkApi::handle(const QByteArray &head, const QByteArray &body)
{
    const QList<QByteArray> line = head.left(head.indexOf('\r') < 0 ? head.size() : head.indexOf('\r')).split(' ');
    if (line.size() != 3 || !line[1].startsWith('/') || !line[2].startsWith("HTTP/1.")) return fail(400, "bad request");
    // A web page open in a browser on this computer could otherwise send commands: its requests carry another origin,
    // or (DNS rebinding) a host name that is not ours.
    const QByteArray host = header(head, "host").value_or(QByteArray());
    const QString name = QUrl("http://" + QString::fromLatin1(host)).host().toLower(), me = QHostInfo::localHostName().toLower();
    if (QHostAddress(name).isNull() && name != "localhost" && name != me && name != me + ".local") return fail(403, "unknown host");
    if (const auto o = header(head, "origin"); o && *o != "http://" + host) return fail(403, "other origin");
    if (const auto o = header(head, "sec-fetch-site"); o && *o != "same-origin" && *o != "none") return fail(403, "other origin");
    if (!authorized(header(head, "authorization").value_or(QByteArray()))) return fail(401, "password needed");

    QStringList path;
    for (const QByteArray &p : line[1].left(line[1].indexOf('?') < 0 ? line[1].size() : line[1].indexOf('?')).split('/'))
        if (!p.isEmpty()) path << QUrl::fromPercentEncoding(p);
    if (path.isEmpty()) return line[0] == "GET" ? Reply{200, kPage, "text/html"} : fail(405, "GET only");
    if (path == QStringList{"version"}) return {200, QJsonDocument(QJsonObject{{"name", Prefs::instance()->value("network/name", "OpenPresenter").toString()}, {"platform", QSysInfo::productType()}, {"host_description", "OpenPresenter " + Prefs::instance()->version()}, {"api_version", "v1"}}).toJson(QJsonDocument::Compact)};
    if (path.takeFirst() != "v1" || path.isEmpty()) return fail(404, "not found");
    // Commands need a header that a page of another site cannot add without a CORS preflight, which is never answered:
    // otherwise <img src="http://127.0.0.1:50001/v1/trigger/next"> on any web page would run them. With a password, a client
    // that is clearly not a browser (no Origin, no Sec-Fetch-Site) may leave it out. Read-only GETs need nothing more.
    static const QSet<QString> verbs{"trigger", "clear", "next", "previous", "start", "stop", "reset", "play", "pause", "go_to_end",
                                     "skip_backward", "skip_forward", "increment", "find_my_mouse", "layout"};
    bool changes = line[0] != "GET";
    for (const QString &s : path) changes = changes || verbs.contains(s);
    const bool browser = header(head, "origin") || header(head, "sec-fetch-site");
    if (changes && header(head, "x-openpresenter-request") != QByteArray("1") && header(head, "x-ambon-request") != QByteArray("1") /* pre-rename header, accepted for one release */ && (!hasPassword() || browser)) return fail(403, "commands need the header X-OpenPresenter-Request: 1");
    return route(line[0], path, body);
}

// ---------------------------------------------------------------- routes

static Reply json(const QJsonValue &v)
{
    if (v.isArray()) return {200, QJsonDocument(v.toArray()).toJson(QJsonDocument::Compact)};
    if (v.isObject()) return {200, QJsonDocument(v.toObject()).toJson(QJsonDocument::Compact)};
    const QByteArray one = QJsonDocument(QJsonArray{v}).toJson(QJsonDocument::Compact);   // plain value
    return {200, one.mid(1, one.size() - 2)};
}
static const Reply kDone{204, {}};

static QJsonObject idOf(const QVariantMap &m, int index) { return {{"uuid", m["uuid"].toString()}, {"name", m.contains("title") ? m["title"].toString() : m["name"].toString()}, {"index", index}}; }

// {id} in a path: uuid, else name, else position
static int find(const QVariantList &l, const QString &id)
{
    for (int i = 0; i < l.size(); ++i) if (l[i].toMap()["uuid"].toString().compare(id, Qt::CaseInsensitive) == 0) return i;
    for (int i = 0; i < l.size(); ++i) if (idOf(l[i].toMap(), i)["name"].toString() == id) return i;
    bool ok = false;
    const int n = id.toInt(&ok);
    return ok && n >= 0 && n < l.size() ? n : -1;
}

template <class F> static QJsonArray each(const QVariantList &l, F f)
{
    QJsonArray a;
    for (int i = 0; i < l.size(); ++i) a << f(l[i].toMap(), i);
    return a;
}
static QJsonArray ids(const QVariantList &l) { return each(l, [](const QVariantMap &m, int i) { return QJsonObject{{"id", idOf(m, i)}}; }); }

// Presentations are known outside by a name-based uuid: stable, tells nothing about the path, and copies of a file differ.
static QString presentationId(const QString &path)
{
    static const QUuid ns("{6f1f2a52-5f0e-4f0b-9d3c-7d1f3b0a4c11}");
    return QUuid::createUuidV5(ns, QDir(AppController::instance()->proRoot()).relativeFilePath(path)).toString(QUuid::WithoutBraces).toUpper();
}

static QVariantList presentations(const QString &library)
{
    QStringList files;
    for (QDirIterator it(AppController::instance()->libraryDir(library), {"*.pro"}, QDir::Files, QDirIterator::Subdirectories); it.hasNext();) files << it.next();
    std::sort(files.begin(), files.end(), [](const QString &a, const QString &b) { return QString::localeAwareCompare(a, b) < 0; });
    QVariantList out;
    for (const QString &f : files) out << QVariantMap{{"uuid", presentationId(f)}, {"name", QFileInfo(f).completeBaseName()}, {"path", f}};
    return out;
}

static QString presentationPath(const QString &id)
{
    auto *app = AppController::instance();
    if (id == "active") return app->livePath();
    if (id == "focused") return app->selectedPath();
    for (const QString &p : {app->selectedPath(), app->livePath()}) if (!p.isEmpty() && presentationId(p).compare(id, Qt::CaseInsensitive) == 0) return p;
    for (const QString &l : app->libraries())
        for (const auto &v : presentations(l)) if (v.toMap()["uuid"].toString().compare(id, Qt::CaseInsensitive) == 0) return v.toMap()["path"].toString();
    return {};
}

static QJsonObject presentationJson(const QString &path)
{
    const auto *doc = DocStore::instance()->get(path);
    if (!doc) return {};
    const auto rows = pro::slidesInOrder(*doc, AppController::instance()->arrangementOf(path));
    QJsonArray groups, slides;
    for (int i = 0; i < rows.size(); ++i) {
        const auto &cue = doc->cues(rows[i].cueIndex);
        const auto *s = pro::slideOf(cue);
        slides << QJsonObject{{"enabled", cue.isenabled()}, {"label", rows[i].label}, {"text", s ? pro::slideText(s->base_slide()) : QString()}};
        if (i + 1 < rows.size() && rows[i + 1].groupName == rows[i].groupName) continue;
        const QColor c = rows[i].groupColor;
        groups << QJsonObject{{"name", rows[i].groupName}, {"color", QJsonObject{{"red", c.redF()}, {"green", c.greenF()}, {"blue", c.blueF()}, {"alpha", c.alphaF()}}}, {"slides", slides}};
        slides = {};
    }
    return {{"id", QJsonObject{{"uuid", presentationId(path)}, {"name", DocStore::instance()->name(path)}, {"index", 0}}}, {"groups", groups}, {"total_cues", rows.size()}};
}

// item: of the playlist it is taken from, when that is not the one that is selected
static Reply trigger(const QString &path, int row, const QVariantMap &item = {})
{
    const auto *doc = path.isEmpty() ? nullptr : DocStore::instance()->get(path);
    auto *app = AppController::instance();
    const auto rows = doc ? pro::slidesInOrder(*doc, item.isEmpty() ? app->arrangementOf(path) : item["arrangement"].toString()) : QVector<pro::SlideRef>();
    if (row < 0 || row >= rows.size()) return fail(404, "no such slide");
    const int cue = rows[row].cueIndex;
    if (!item.isEmpty()) app->triggerAs(path, cue, row, item["uuid"].toString(), item["arrangement"].toString());
    else if (app->selectedPath() == path) app->trigger(path, cue, row);
    else if (app->editing()) {   // what is being written stays open
        if (app->livePath() == path) app->triggerLive(cue, row);
        else app->triggerAs(path, cue, row, {}, {});
    }
    else {
        const bool live = app->livePath() == path;   // stays the same occurrence in the playlist
        app->setSelectedPath(path);
        if (live) app->triggerLive(cue, row);
        else app->trigger(path, cue, row);
    }
    return kDone;
}

static int number(const QString &s) { bool ok = false; const int n = s.toInt(&ok); return ok ? n : -1; }
static QString clockText(const QString &uuid) { return Timers::instance()->text(uuid); }

Reply NetworkApi::route(const QByteArray &method, const QStringList &p, const QByteArray &body)
{
    auto *app = AppController::instance();
    auto *scr = Screens::instance();
    const bool get = method == "GET", put = method == "PUT", post = method == "POST", del = method == "DELETE";
    if (!get && !put && !post && !del) return fail(405, "method not allowed");
    const QString a = p.value(0), b = p.value(1), c = p.value(2), d = p.value(3), e = p.value(4);
    const int n = p.size();
    QJsonParseError bad;
    const QJsonValue in = QJsonDocument::fromJson("[" + (body.trimmed().isEmpty() ? QByteArray("null") : body) + "]", &bad).array().at(0);
    if (bad.error != QJsonParseError::NoError) return fail(400, "the body is not JSON");
    const Reply missing = fail(404, "not found");

    if (get && a == "trigger" && n == 2) {
        if (b == "next") app->next();
        else if (b == "previous") app->previous();
        else return missing;
        return kDone;
    }
    if (get && a == "trigger" && n == 3) {
        if (b == "media" && (c == "next" || c == "previous")) MediaPlaylists::instance()->step(c == "next" ? 1 : -1);
        else if (b == "audio" && c == "next") AudioPlaylists::instance()->next();
        else return missing;
        return kDone;
    }
    if (get && a == "find_my_mouse" && n == 1) { scr->openWindow("findMouse"); return kDone; }

    if (get && a == "clear") {
        if (b == "layer" && n == 3) {
            static const QHash<QString, QString> layers{{"props", "props"}, {"messages", "messages"}, {"announcements", "announcements"}, {"video_input", "livevideo"}};
            if (c == "slide") app->clearSlide();
            else if (c == "media") app->clearMedia();
            else if (c == "audio" || c == "music") app->clearAudio();
            else if (layers.contains(c)) emit app->clearRequested(layers[c]);
            else return missing;
            return kDone;
        }
        const QVariantList groups = ClearGroups::instance()->list();
        if (b == "groups" && n == 2) return json(ids(groups));
        if (const int i = find(groups, c); b == "group" && n == 4 && d == "trigger" && i >= 0) { ClearGroups::instance()->trigger(groups[i].toMap()["uuid"].toString()); return kDone; }
        return missing;
    }

    if (get && a == "libraries" && n == 1) {
        QVariantList l;
        for (const QString &s : app->libraries()) l << QVariantMap{{"uuid", presentationId(app->libraryDir(s))}, {"name", s}};
        return json(each(l, idOf));
    }
    if (get && a == "library" && n >= 2) {
        QVariantList l;
        for (const QString &s : app->libraries()) l << QVariantMap{{"uuid", presentationId(app->libraryDir(s))}, {"name", s}};
        const int i = find(l, b);
        if (i < 0) return missing;
        const QVariantList docs = presentations(l[i].toMap()["name"].toString());
        if (n == 2) return json(QJsonObject{{"update_type", "all"}, {"items", each(docs, idOf)}});
        const int k = find(docs, c);
        if (k < 0 || p.last() != "trigger" || n > 5) return missing;
        return n == 4 || n == 5 ? trigger(docs[k].toMap()["path"].toString(), n == 5 ? number(d) : 0) : missing;
    }

    if (get && a == "presentation") {
        if (b == "slide_index" && n == 2) {
            if (app->livePath().isEmpty() || app->liveRow() < 0) return json(QJsonObject{{"presentation_index", QJsonValue()}});
            return json(QJsonObject{{"presentation_index", QJsonObject{{"index", app->liveRow()}, {"presentation_id", presentationJson(app->livePath())["id"]}}}});
        }
        const QString path = presentationPath(b);
        if (n == 2 && path.isEmpty() && (b == "active" || b == "focused")) return json(QJsonObject{{"presentation", QJsonValue()}});
        if (path.isEmpty()) return missing;
        if (n == 2) return json(QJsonObject{{"presentation", presentationJson(path)}});
        if (n == 3 && c == "trigger") return trigger(path, 0);
        if (n == 4 && d == "trigger" && (c == "next" || c == "previous")) {   // inside the presentation, never on to another
            auto *scr = Screens::instance();
            if (path == scr->announcementPath() && scr->announcementSlide() >= 0 && (b == "focused" ? app->movesAnnouncement() : path != app->livePath())) { if (c == "next") scr->nextAnnouncement(); else scr->previousAnnouncement(); return kDone; }
            if (path == app->livePath()) { if (c == "next") app->next(true); else app->previous(true); return kDone; }
            return c == "next" ? trigger(path, 0) : missing;
        }
        if (n == 4 && d == "trigger") return trigger(path, number(c));
        return missing;
    }

    if (get && a == "announcement") {   // the one on air
        auto *scr = Screens::instance();
        const QString path = scr->announcementSlide() >= 0 ? scr->announcementPath() : QString();
        if (b == "slide_index" && n == 2) {
            if (path.isEmpty()) return json(QJsonObject{{"announcement_index", QJsonValue()}});
            return json(QJsonObject{{"announcement_index", QJsonObject{{"index", scr->announcementRow()}, {"presentation_id", presentationJson(path)["id"]}}}});
        }
        if (b != "active") return missing;
        if (n == 2) return json(QJsonObject{{"announcement", path.isEmpty() ? QJsonValue() : QJsonValue(presentationJson(path))}});
        if (path.isEmpty()) return missing;
        if (n == 3 && c == "trigger") return scr->goToAnnouncement(0) ? kDone : missing;
        if (n != 4 || d != "trigger") return missing;
        if (c == "next") { scr->nextAnnouncement(); return kDone; }
        if (c == "previous") { scr->previousAnnouncement(); return kDone; }
        return scr->goToAnnouncement(number(c)) ? kDone : missing;
    }

    if (get && a == "playlists" && n == 1)
        return json(each(app->playlists(), [](const QVariantMap &m, int i) { return QJsonObject{{"id", idOf(m, i)}, {"field_type", m["folder"].toBool() ? "group" : "playlist"}, {"depth", m["depth"].toInt()}}; }));
    if (get && a == "playlist" && n >= 2) {
        const QVariantList l = app->playlists();
        const int i = find(l, b);
        if (i < 0 || l[i].toMap()["folder"].toBool()) return missing;
        const QString uuid = l[i].toMap()["uuid"].toString();
        if (n == 2) {
            return json(QJsonObject{{"id", idOf(l[i].toMap(), i)}, {"items", each(app->itemsOf(uuid), [](const QVariantMap &m, int k) { return QJsonObject{{"id", idOf(m, k)}, {"type", m["kind"].toString() == "cue" ? "media" : m["kind"].toString()}}; })}});
        }
        if (p.last() != "trigger" || n > 4) return missing;
        const QVariantList items = app->itemsOf(uuid);
        int k = n == 4 ? number(c) : 0;
        if (n == 3) while (k < items.size() && items[k].toMap()["kind"] != "presentation" && items[k].toMap()["kind"] != "cue") ++k;
        if (k < 0 || k >= items.size()) return missing;
        const QVariantMap m = items[k].toMap();
        if (m["missing"].toBool()) return missing;
        if (m["kind"] != "cue" && m["kind"] != "presentation") return missing;
        if (app->editing()) {
            if (m["kind"] == "presentation") return trigger(m["path"].toString(), 0, m);
            app->runMedia(uuid, k);
            return kDone;
        }
        if (app->currentPlaylist() != uuid) app->setCurrentPlaylist(uuid);
        if (m["kind"] == "cue") { app->triggerItem(k); return kDone; }
        app->setSelectedItem(k);
        return trigger(m["path"].toString(), 0);
    }

    if (a == "timers" || a == "timer") {
        auto *t = Timers::instance();
        const QVariantList l = t->list();
        if (get && a == "timers" && n == 1)
            return json(each(l, [](const QVariantMap &m, int i) { return QJsonObject{{"id", idOf(m, i)}, {"allows_overrun", m["overrun"].toBool()}, {"type", m["type"].toString()}}; }));
        if (get && a == "timers" && n == 2 && b == "current")
            return json(each(l, [t](const QVariantMap &m, int i) { const QString u = m["uuid"].toString(); return QJsonObject{{"id", idOf(m, i)}, {"time", clockText(u)}, {"state", !t->isRunning(u) ? "stopped" : t->isExpired(u) ? "overran" : "running"}}; }));
        auto op = [t](const QString &u, const QString &what) { if (what == "start") t->start(u); else if (what == "stop") t->stop(u); else if (what == "reset") t->reset(u); else return false; return true; };
        if (get && a == "timers" && n == 2) { for (const auto &v : l) if (!op(v.toMap()["uuid"].toString(), b)) return missing; return kDone; }
        const int i = a == "timer" ? find(l, b) : -1;
        if (!get || i < 0) return missing;
        const QString u = l[i].toMap()["uuid"].toString();
        if (n == 3) return op(u, c) ? kDone : missing;
        bool ok = false;
        const double s = d.toDouble(&ok);
        if (n != 4 || c != "increment" || !ok || !std::isfinite(s) || std::abs(s) > 86400) return missing;
        t->increment(u, s);
        return kDone;
    }

    if (a == "messages" || a == "message") {
        auto *msg = Messages::instance();
        const QVariantList l = msg->list();
        if (get && a == "messages" && n == 1)
            return json(each(l, [](const QVariantMap &m, int i) {
                return QJsonObject{{"id", idOf(m, i)}, {"message", m["text"].toString()}, {"tokens", each(m["tokens"].toList(), [](const QVariantMap &t, int) { return QJsonObject{{"name", t["name"].toString()}, {"type", t["kind"].toString()}, {"value", t["value"].toString()}}; })}, {"is_active", m["active"].toBool()}}; }));
        const int i = a == "message" ? find(l, b) : -1;
        if (i < 0 || n != 3) return missing;
        const QString u = l[i].toMap()["uuid"].toString();
        if (c == "clear" && get) { msg->hide(u); return kDone; }
        if (c != "trigger" || !(get || post)) return missing;
        for (const auto &v : l[i].toMap()["tokens"].toList())   // [{name, text: {text}}], only tokens the message has
            for (const auto &w : in.toArray())
                if (w.toObject()["name"].toString() == v.toMap()["name"].toString() && w.toObject()["text"].isObject())
                    msg->setTokenValue(u, v.toMap()["name"].toString(), w.toObject()["text"].toObject()["text"].toString());
        msg->show(u);
        return kDone;
    }

    if (get && (a == "props" || a == "prop")) {
        auto *o = Props::instance();
        const QVariantList l = o->allProps();
        if (a == "props" && n == 1) return json(each(l, [o](const QVariantMap &m, int i) { return QJsonObject{{"id", idOf(m, i)}, {"is_active", o->isActive(m["uuid"].toString())}}; }));
        const int i = a == "prop" && n == 3 ? find(l, b) : -1;
        if (i < 0 || (c != "trigger" && c != "clear")) return missing;
        c == "trigger" ? o->show(l[i].toMap()["uuid"].toString()) : o->hide(l[i].toMap()["uuid"].toString());
        return kDone;
    }

    if (get && (a == "macros" || a == "macro")) {
        const QVariantList l = Macros::instance()->allMacros();
        if (a == "macros" && n == 1) return json(ids(l));
        const int i = a == "macro" && n == 3 && c == "trigger" ? find(l, b) : -1;
        if (i < 0) return missing;
        Macros::instance()->trigger(l[i].toMap()["uuid"].toString());
        return kDone;
    }

    if (get && (a == "looks" || a == "look")) {
        const QVariantList l = scr->looks();
        if (a == "looks" && n == 1) return json(ids(l));
        if (a == "look" && n == 2 && b == "current") return json(QJsonObject{{"id", QJsonObject{{"uuid", scr->liveLook()}, {"name", scr->liveLookName()}, {"index", std::max(0, find(l, scr->liveLook()))}}}});
        const int i = a == "look" && n == 3 && c == "trigger" ? find(l, b) : -1;
        if (i < 0) return missing;
        scr->makeLookLive(l[i].toMap()["uuid"].toString());
        return kDone;
    }

    if (a == "stage") {
        if (b == "message" && n == 2) {
            if (get) return json(app->property("stageMessage").toString());
            if (put && !in.isString()) return fail(400, "the body must be a JSON string");
            app->setProperty("stageMessage", in.toString());   // PUT, or DELETE with no text
            return kDone;
        }
        const QVariantList screens = scr->screensOfType("stage"), layouts = StageLayouts::instance()->layouts();
        if (get && b == "layouts" && n == 2) return json(ids(layouts));
        if (get && b == "screens" && n == 2) return json(each(screens, idOf));
        if (get && b == "layout_map" && n == 2)
            return json(each(screens, [&](const QVariantMap &m, int i) { const int k = find(layouts, StageLayouts::instance()->layoutFor(m["uuid"].toString())); return QJsonObject{{"screen", idOf(m, i)}, {"layout", k < 0 ? QJsonValue() : QJsonValue(idOf(layouts[k].toMap(), k))}}; }));
        const int i = find(screens, c), k = find(layouts, e);
        if (!get || b != "screen" || d != "layout" || n != 5 || i < 0 || k < 0) return missing;
        scr->setStageLayout(screens[i].toMap()["uuid"].toString(), layouts[k].toMap()["uuid"].toString());
        return kDone;
    }

    if (a == "status" && n == 2) {
        if (get && b == "slide") return json(QJsonObject{{"current", QJsonObject{{"text", app->liveText()}, {"notes", app->liveNotes()}}}, {"next", QJsonObject{{"text", app->nextText()}, {"notes", ""}}}});
        if (get && b == "layers")
            return json(QJsonObject{{"video_input", !LiveVideo::instance()->property("live").toString().isEmpty()}, {"media", !app->mediaSource().isEmpty()}, {"slide", app->slideLayer()}, {"announcements", scr->announcementSlide() >= 0},
                                    {"props", Props::instance()->anyActive()}, {"messages", Messages::instance()->anyActive()}, {"audio", !app->audioSource().isEmpty()}});
        if (get && b == "screens") return json(each(scr->screens(), [](const QVariantMap &m, int i) { return QJsonObject{{"id", idOf(m, i)}, {"screen_type", m["type"].toString()}}; }));
        if (b != "audience_screens" && b != "stage_screens") return missing;
        const bool stage = b == "stage_screens";
        if (get) return json(stage ? scr->stageEnabled() : scr->audienceEnabled());
        if (!put || !in.isBool()) return fail(400, "PUT true or false");
        stage ? scr->setStageEnabled(in.toBool()) : scr->setAudienceEnabled(in.toBool());
        return kDone;
    }

    if (a == "transport" && n >= 3 && (b == "presentation" || b == "announcements" || b == "audio")) {
        auto *eng = MediaEngine::instance();
        const bool audio = b == "audio", ann = b == "announcements", playing = audio ? eng->audioPlaying() : ann ? eng->announcementPlaying() : eng->playing();
        const QString layer = audio ? "audio" : ann ? "announcements" : "media", file = audio ? app->audioSource() : ann ? eng->announcement()["source"].toString() : app->mediaSource();
        const qint64 position = audio ? eng->audioPosition() : ann ? eng->announcementPosition() : eng->position(), duration = audio ? eng->audioDuration() : ann ? eng->announcementDuration() : eng->duration();
        if (get && c == "play" && n == 3) { if (!playing) eng->togglePlay(layer); return kDone; }
        if (get && c == "pause" && n == 3) { if (playing) eng->togglePlay(layer); return kDone; }
        if (get && c == "time" && n == 3) return json(position / 1000.0);
        if (get && c == "current" && n == 3)
            return json(QJsonObject{{"is_playing", playing}, {"name", QFileInfo(file).completeBaseName()}, {"audio_only", audio}, {"duration", duration / 1000.0}});
        bool ok = n == 3 && (c == "go_to_end" || (put && c == "time" && in.isDouble()));
        const double s = n == 4 ? d.toDouble(&ok) : in.toDouble(0);
        if (!ok || !std::isfinite(s) || s < 0 || s > 86400) return missing;
        const qint64 ms = qint64(s * 1000);
        if (get && c == "skip_backward") eng->skip(layer, -ms);
        else if (get && c == "skip_forward") eng->skip(layer, ms);
        else if (get && c == "go_to_end") eng->toEnd(layer, ms);
        else if (put && c == "time" && n == 3) eng->seek(layer, ms);
        else return missing;
        return kDone;
    }
    return missing;
}
