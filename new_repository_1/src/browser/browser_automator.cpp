#include "masiauto/browser/browser_automator.hpp"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QHostAddress>
#include <QRandomGenerator>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>
#include <QUrl>
#include <algorithm>

namespace masiauto {

namespace {

QString actionTypeToString(BrowserActionType t)
{
    switch (t) {
    case BrowserActionType::Navigate:   return QStringLiteral("Navigate");
    case BrowserActionType::MouseMove:  return QStringLiteral("MouseMove");
    case BrowserActionType::Click:      return QStringLiteral("Click");
    case BrowserActionType::Scroll:     return QStringLiteral("Scroll");
    case BrowserActionType::InputText:  return QStringLiteral("InputText");
    case BrowserActionType::KeyPress:   return QStringLiteral("KeyPress");
    case BrowserActionType::Screenshot: return QStringLiteral("Screenshot");
    }
    return QStringLiteral("Navigate");
}

BrowserActionType stringToActionType(const QString& s)
{
    if (s == QLatin1String("MouseMove"))  return BrowserActionType::MouseMove;
    if (s == QLatin1String("Click"))      return BrowserActionType::Click;
    if (s == QLatin1String("Scroll"))     return BrowserActionType::Scroll;
    if (s == QLatin1String("InputText"))  return BrowserActionType::InputText;
    if (s == QLatin1String("KeyPress"))   return BrowserActionType::KeyPress;
    if (s == QLatin1String("Screenshot")) return BrowserActionType::Screenshot;
    return BrowserActionType::Navigate;
}

bool copyDirectoryShallowForProfile(const QString& srcDir, const QString& dstDir)
{
    QDir src(srcDir);
    if (!src.exists()) {
        return false;
    }
    QDir().mkpath(dstDir);

    // Copy essential session/cookie/preferences files without locking huge cache folders
    const QStringList essentialFiles = {
        QStringLiteral("Preferences"),
        QStringLiteral("Secure Preferences"),
        QStringLiteral("Login Data"),
        QStringLiteral("Login Data For Account"),
        QStringLiteral("Web Data"),
        QStringLiteral("History"),
        QStringLiteral("Bookmarks")
    };
    for (const QString& fn : essentialFiles) {
        const QString s = srcDir + QLatin1Char('/') + fn;
        const QString d = dstDir + QLatin1Char('/') + fn;
        if (QFileInfo::exists(s)) {
            QFile::remove(d);
            QFile::copy(s, d);
        }
    }

    // Copy Network/Cookies if present (modern Chromium stores Cookies in Network/Cookies)
    const QString srcNet = srcDir + QStringLiteral("/Network");
    if (QFileInfo::exists(srcNet)) {
        const QString dstNet = dstDir + QStringLiteral("/Network");
        QDir().mkpath(dstNet);
        for (const QString& fn : { QStringLiteral("Cookies"), QStringLiteral("Cookies-journal") }) {
            const QString s = srcNet + QLatin1Char('/') + fn;
            const QString d = dstNet + QLatin1Char('/') + fn;
            if (QFileInfo::exists(s)) {
                QFile::remove(d);
                QFile::copy(s, d);
            }
        }
    }
    return true;
}

bool readHttpResponse(QTcpSocket& sock, QByteArray& outHeader, QByteArray& outBody, int timeoutMs)
{
    QByteArray buffer;
    QElapsedTimer timer;
    timer.start();

    int headerEnd = -1;
    int contentLength = -1;

    while (timer.elapsed() < timeoutMs) {
        if (sock.bytesAvailable() == 0 && !sock.waitForReadyRead(200)) {
            if (sock.state() != QAbstractSocket::ConnectedState && !buffer.isEmpty()) {
                break;
            }
            continue;
        }
        buffer.append(sock.readAll());
        if (headerEnd < 0) {
            headerEnd = buffer.indexOf("\r\n\r\n");
            if (headerEnd >= 0) {
                outHeader = buffer.left(headerEnd);
                const QList<QByteArray> lines = outHeader.split('\n');
                for (const QByteArray& line : lines) {
                    if (line.toLower().startsWith("content-length:")) {
                        contentLength = line.mid(15).trimmed().toInt();
                    }
                }
            }
        }
        if (headerEnd >= 0) {
            const int bodyStart = headerEnd + 4;
            if (contentLength >= 0 && buffer.size() >= bodyStart + contentLength) {
                outBody = buffer.mid(bodyStart, contentLength);
                return true;
            }
        }
    }

    if (headerEnd >= 0) {
        outBody = buffer.mid(headerEnd + 4);
        return !outBody.isEmpty();
    }
    return false;
}

QByteArray buildMaskedWsTextFrame(const QByteArray& payload)
{
    QByteArray frame;
    frame.append(static_cast<char>(0x81));

    const quint64 len = static_cast<quint64>(payload.size());
    if (len <= 125) {
        frame.append(static_cast<char>(0x80 | len));
    } else if (len <= 65535) {
        frame.append(static_cast<char>(0x80 | 126));
        frame.append(static_cast<char>((len >> 8) & 0xFF));
        frame.append(static_cast<char>(len & 0xFF));
    } else {
        frame.append(static_cast<char>(0x80 | 127));
        for (int i = 7; i >= 0; --i) {
            frame.append(static_cast<char>((len >> (i * 8)) & 0xFF));
        }
    }

    quint8 mask[4];
    const quint32 r = QRandomGenerator::global()->generate();
    mask[0] = static_cast<quint8>((r >> 24) & 0xFF);
    mask[1] = static_cast<quint8>((r >> 16) & 0xFF);
    mask[2] = static_cast<quint8>((r >> 8) & 0xFF);
    mask[3] = static_cast<quint8>(r & 0xFF);

    frame.append(reinterpret_cast<const char*>(mask), 4);
    for (int i = 0; i < payload.size(); ++i) {
        frame.append(static_cast<char>(static_cast<quint8>(payload[i]) ^ mask[i % 4]));
    }
    return frame;
}

bool readNextWsFrame(QTcpSocket& sock, QByteArray& buffer, quint8& outOpcode, QByteArray& outPayload, int timeoutMs)
{
    QElapsedTimer timer;
    timer.start();

    auto ensureBytes = [&](int needed) -> bool {
        while (buffer.size() < needed) {
            if (timer.elapsed() >= timeoutMs) {
                return false;
            }
            if (!sock.waitForReadyRead(100)) {
                if (sock.state() != QAbstractSocket::ConnectedState) {
                    return false;
                }
            }
            buffer.append(sock.readAll());
        }
        return true;
    };

    if (!ensureBytes(2)) {
        return false;
    }

    const quint8 b0 = static_cast<quint8>(buffer[0]);
    const quint8 b1 = static_cast<quint8>(buffer[1]);
    outOpcode = b0 & 0x0F;
    const bool masked = (b1 & 0x80) != 0;
    quint64 payloadLen = b1 & 0x7F;
    int offset = 2;

    if (payloadLen == 126) {
        if (!ensureBytes(offset + 2)) return false;
        payloadLen = (static_cast<quint64>(static_cast<quint8>(buffer[offset])) << 8) |
                     static_cast<quint64>(static_cast<quint8>(buffer[offset + 1]));
        offset += 2;
    } else if (payloadLen == 127) {
        if (!ensureBytes(offset + 8)) return false;
        payloadLen = 0;
        for (int i = 0; i < 8; ++i) {
            payloadLen = (payloadLen << 8) | static_cast<quint64>(static_cast<quint8>(buffer[offset + i]));
        }
        offset += 8;
    }

    if (payloadLen > 64ULL * 1024ULL * 1024ULL) {
        return false;
    }

    const int maskBytes = masked ? 4 : 0;
    const int totalNeeded = offset + maskBytes + static_cast<int>(payloadLen);
    if (!ensureBytes(totalNeeded)) {
        return false;
    }

    outPayload = buffer.mid(offset + maskBytes, static_cast<int>(payloadLen));
    if (masked) {
        const char* m = buffer.constData() + offset;
        for (int i = 0; i < outPayload.size(); ++i) {
            outPayload[i] = static_cast<char>(outPayload[i] ^ m[i % 4]);
        }
    }
    buffer.remove(0, totalNeeded);
    return true;
}

} // namespace

QJsonObject BrowserAction::toJson() const
{
    QJsonObject obj;
    obj[QStringLiteral("ts")] = timestampMs;
    obj[QStringLiteral("type")] = actionTypeToString(type);
    if (!url.isEmpty()) obj[QStringLiteral("url")] = url;
    if (!cssSelector.isEmpty()) obj[QStringLiteral("selector")] = cssSelector;
    if (!text.isEmpty()) obj[QStringLiteral("text")] = text;
    if (!key.isEmpty()) obj[QStringLiteral("key")] = key;
    if (x != 0 || y != 0) {
        obj[QStringLiteral("x")] = x;
        obj[QStringLiteral("y")] = y;
    }
    return obj;
}

BrowserAction BrowserAction::fromJson(const QJsonObject& obj)
{
    BrowserAction a;
    a.timestampMs = static_cast<qint64>(obj.value(QStringLiteral("ts")).toDouble(0));
    a.type = stringToActionType(obj.value(QStringLiteral("type")).toString());
    a.url = obj.value(QStringLiteral("url")).toString();
    a.cssSelector = obj.value(QStringLiteral("selector")).toString();
    a.text = obj.value(QStringLiteral("text")).toString();
    a.key = obj.value(QStringLiteral("key")).toString();
    a.x = obj.value(QStringLiteral("x")).toInt(0);
    a.y = obj.value(QStringLiteral("y")).toInt(0);
    return a;
}

QJsonObject BrowserSession::toJson() const
{
    QJsonObject obj;
    obj[QStringLiteral("name")] = name;
    obj[QStringLiteral("profile")] = profileDirectory;
    obj[QStringLiteral("mouseSampleRateHz")] = mouseSampleRateHz;
    QJsonArray arr;
    for (const BrowserAction& a : actions) {
        arr.append(a.toJson());
    }
    obj[QStringLiteral("actions")] = arr;
    return obj;
}

BrowserSession BrowserSession::fromJson(const QJsonObject& obj)
{
    BrowserSession s;
    s.name = obj.value(QStringLiteral("name")).toString(QStringLiteral("BrowserSession"));
    s.profileDirectory = obj.value(QStringLiteral("profile")).toString(QStringLiteral("Default"));
    s.mouseSampleRateHz = obj.value(QStringLiteral("mouseSampleRateHz")).toInt(20);
    const QJsonArray arr = obj.value(QStringLiteral("actions")).toArray();
    for (const QJsonValue& v : arr) {
        s.actions.push_back(BrowserAction::fromJson(v.toObject()));
    }
    return s;
}

bool BrowserSession::saveToFile(const QString& filePath) const
{
    const QFileInfo fi(filePath);
    QDir().mkpath(fi.absolutePath());
    QFile f(filePath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    return f.write(QJsonDocument(toJson()).toJson(QJsonDocument::Indented)) != -1;
}

BrowserSession BrowserSession::loadFromFile(const QString& filePath, bool* ok)
{
    if (ok) *ok = false;
    QFile f(filePath);
    if (!f.open(QIODevice::ReadOnly)) {
        return BrowserSession();
    }
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) {
        return BrowserSession();
    }
    if (ok) *ok = true;
    return fromJson(doc.object());
}

BrowserAutomator::BrowserAutomator(QObject* parent)
    : QObject(parent)
{
    connect(&m_recordPollTimer, &QTimer::timeout, this, &BrowserAutomator::pollRecordedEvents);
}

BrowserAutomator::~BrowserAutomator()
{
    if (m_recording) {
        stopRecording();
    }
    close();
}

QString BrowserAutomator::findBrowserExecutable()
{
#ifdef _WIN32
    const QString localAppData = qEnvironmentVariable("LOCALAPPDATA");
    const QStringList candidates = {
        QStringLiteral("C:/Program Files/Google/Chrome/Application/chrome.exe"),
        QStringLiteral("C:/Program Files (x86)/Google/Chrome/Application/chrome.exe"),
        localAppData + QStringLiteral("/Google/Chrome/Application/chrome.exe"),
        QStringLiteral("C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe"),
        QStringLiteral("C:/Program Files/Microsoft/Edge/Application/msedge.exe")
    };
    for (const QString& path : candidates) {
        if (QFileInfo::exists(path)) {
            return path;
        }
    }
#endif
    return QString();
}

QString BrowserAutomator::systemChromeUserDataDir()
{
#ifdef _WIN32
    const QString localAppData = qEnvironmentVariable("LOCALAPPDATA");
    const QString chromeDir = localAppData + QStringLiteral("/Google/Chrome/User Data");
    if (QFileInfo::exists(chromeDir)) {
        return chromeDir;
    }
    const QString edgeDir = localAppData + QStringLiteral("/Microsoft/Edge/User Data");
    if (QFileInfo::exists(edgeDir)) {
        return edgeDir;
    }
#endif
    return QString();
}

QString BrowserAutomator::defaultBotUserDataDir()
{
    return QCoreApplication::applicationDirPath() + QStringLiteral("/bot_chrome_profiles");
}

std::vector<BrowserProfileInfo> BrowserAutomator::listProfiles(const QString& userDataDir)
{
    std::vector<BrowserProfileInfo> profiles;
    const QString rootDir = userDataDir.isEmpty() ? defaultBotUserDataDir() : userDataDir;
    const QString localStatePath = rootDir + QStringLiteral("/Local State");
    QFile f(localStatePath);
    if (!f.open(QIODevice::ReadOnly)) {
        return profiles;
    }

    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    const QJsonObject cache = doc.object()
                                  .value(QStringLiteral("profile")).toObject()
                                  .value(QStringLiteral("info_cache")).toObject();
    for (auto it = cache.constBegin(); it != cache.constEnd(); ++it) {
        BrowserProfileInfo info;
        info.directory = it.key();
        const QJsonObject pObj = it.value().toObject();
        info.displayName = pObj.value(QStringLiteral("name")).toString(info.directory);
        const QString email = pObj.value(QStringLiteral("user_name")).toString();
        if (!email.isEmpty()) {
            info.displayName += QStringLiteral(" (%1)").arg(email);
        }
        profiles.push_back(info);
    }
    return profiles;
}

quint16 BrowserAutomator::findFreeDebugPort()
{
    QTcpServer server;
    if (server.listen(QHostAddress::LocalHost, 0)) {
        const quint16 port = server.serverPort();
        server.close();
        return port;
    }
    return 19222;
}

bool BrowserAutomator::cloneSystemProfileToBot(const QString& profileDirectory, QString* outError)
{
    const QString sysRoot = systemChromeUserDataDir();
    if (sysRoot.isEmpty()) {
        if (outError) *outError = QStringLiteral("System Chrome/Edge User Data directory not found.");
        return false;
    }
    const QString botRoot = defaultBotUserDataDir();
    QDir().mkpath(botRoot);

    const QString srcProf = sysRoot + QLatin1Char('/') + profileDirectory;
    if (!QFileInfo::exists(srcProf)) {
        if (outError) *outError = QStringLiteral("Profile '%1' not found in %2").arg(profileDirectory, sysRoot);
        return false;
    }

    const QString dstProf = botRoot + QLatin1Char('/') + profileDirectory;
    if (!copyDirectoryShallowForProfile(srcProf, dstProf)) {
        if (outError) *outError = QStringLiteral("Failed to copy profile '%1'.").arg(profileDirectory);
        return false;
    }

    const QString srcLocalState = sysRoot + QStringLiteral("/Local State");
    const QString dstLocalState = botRoot + QStringLiteral("/Local State");
    if (QFileInfo::exists(srcLocalState)) {
        QFile::remove(dstLocalState);
        QFile::copy(srcLocalState, dstLocalState);
    }

    // Check if Chrome locked Cookies (running Chrome holds exclusive lock on Network/Cookies)
    const QString srcCookies = srcProf + QStringLiteral("/Network/Cookies");
    const QString dstCookies = dstProf + QStringLiteral("/Network/Cookies");
    if (QFileInfo::exists(srcCookies) && !QFileInfo::exists(dstCookies)) {
        if (outError) {
            *outError = QStringLiteral("Profile copied, but Cookies were locked by running Chrome. Close Chrome and re-sync, or log in once in Visible mode.");
        }
    }
    return true;
}

bool BrowserAutomator::isRunning() const
{
    return !m_wsPath.isEmpty() &&
           (m_process.state() == QProcess::Running || m_process.state() == QProcess::Starting);
}

bool BrowserAutomator::launch(bool headless,
                              int debugPort,
                              const QString& userDataDir,
                              const QString& profileDirectory,
                              int width,
                              int height)
{
    close();
    m_lastError.clear();

    const QString exe = findBrowserExecutable();
    if (exe.isEmpty()) {
        m_lastError = QStringLiteral("Chrome or Edge executable not found.");
        return false;
    }

    const int actualPort = (debugPort > 0) ? debugPort : static_cast<int>(findFreeDebugPort());
    const QString actualUserData = userDataDir.isEmpty() ? defaultBotUserDataDir() : userDataDir;
    QDir().mkpath(actualUserData);

    const QString actualProfile = profileDirectory.trimmed().isEmpty()
        ? QStringLiteral("Default")
        : profileDirectory.trimmed();

    QStringList args;
    args << QStringLiteral("--remote-debugging-port=%1").arg(actualPort)
         << QStringLiteral("--user-data-dir=%1").arg(QDir::toNativeSeparators(actualUserData))
         << QStringLiteral("--profile-directory=%1").arg(actualProfile)
         << QStringLiteral("--window-size=%1,%2").arg(width).arg(height)
         << QStringLiteral("--start-maximized")
         << QStringLiteral("--no-first-run")
         << QStringLiteral("--no-default-browser-check")
         << QStringLiteral("--disable-blink-features=AutomationControlled")
         << QStringLiteral("about:blank");

    if (headless) {
        args.prepend(QStringLiteral("--headless=new"));
    }

    m_process.start(exe, args);
    if (!m_process.waitForStarted(5000)) {
        m_lastError = QStringLiteral("Failed to start browser: %1").arg(m_process.errorString());
        return false;
    }

    for (int attempt = 0; attempt < 25; ++attempt) {
        if (m_process.state() == QProcess::NotRunning) {
            break;
        }
        if (connectToExisting(actualPort)) {
            return true;
        }
        QThread::msleep(200);
    }

    m_lastError = QStringLiteral("Browser started, but CDP port %1 did not respond in time.").arg(actualPort);
    close();
    return false;
}

bool BrowserAutomator::fetchFirstPageWebSocketUrl(int debugPort, QString& outHost, quint16& outPort, QString& outPath)
{
    QTcpSocket sock;
    sock.connectToHost(QStringLiteral("127.0.0.1"), static_cast<quint16>(debugPort));
    if (!sock.waitForConnected(1000)) {
        return false;
    }

    const QByteArray req =
        "GET /json HTTP/1.1\r\n"
        "Host: 127.0.0.1:" + QByteArray::number(debugPort) + "\r\n"
        "Connection: close\r\n\r\n";
    sock.write(req);
    sock.flush();

    QByteArray hdr, body;
    if (!readHttpResponse(sock, hdr, body, 2000)) {
        return false;
    }

    const QJsonDocument doc = QJsonDocument::fromJson(body);
    if (!doc.isArray()) {
        return false;
    }

    for (const QJsonValue& val : doc.array()) {
        const QJsonObject obj = val.toObject();
        if (obj.value(QStringLiteral("type")).toString() == QLatin1String("page")) {
            const QUrl wsUrl(obj.value(QStringLiteral("webSocketDebuggerUrl")).toString());
            if (wsUrl.isValid() && !wsUrl.path().isEmpty()) {
                outHost = wsUrl.host().isEmpty() ? QStringLiteral("127.0.0.1") : wsUrl.host();
                outPort = static_cast<quint16>(wsUrl.port(debugPort));
                outPath = wsUrl.path();
                return true;
            }
        }
    }
    return false;
}

bool BrowserAutomator::connectToExisting(int debugPort)
{
    QString host, path;
    quint16 port = 0;
    if (!fetchFirstPageWebSocketUrl(debugPort, host, port, path)) {
        return false;
    }
    m_wsHost = host;
    m_wsPort = port;
    m_wsPath = path;
    return true;
}

void BrowserAutomator::close()
{
    m_stopReplay = true;
    if (m_recording) {
        stopRecording();
    }
    m_wsPath.clear();
    if (m_process.state() != QProcess::NotRunning) {
        m_process.terminate();
        if (!m_process.waitForFinished(2000)) {
            m_process.kill();
            m_process.waitForFinished(2000);
        }
    }
}

bool BrowserAutomator::sendCdpCommand(const QString& method,
                                      const QJsonObject& params,
                                      QJsonObject* outResponse,
                                      int timeoutMs)
{
    if (m_wsPath.isEmpty()) {
        m_lastError = QStringLiteral("Browser CDP is not connected.");
        return false;
    }

    QTcpSocket sock;
    sock.connectToHost(m_wsHost, m_wsPort);
    if (!sock.waitForConnected(2000)) {
        m_lastError = QStringLiteral("CDP WebSocket connect failed: %1").arg(sock.errorString());
        return false;
    }

    const QByteArray wsKey = QByteArray("MasiAutoCdpKey123").toBase64();
    const QByteArray handshake =
        "GET " + m_wsPath.toUtf8() + " HTTP/1.1\r\n"
        "Host: " + m_wsHost.toUtf8() + ":" + QByteArray::number(m_wsPort) + "\r\n"
        "Upgrade: websocket\r\n"
        "Connection: Upgrade\r\n"
        "Sec-WebSocket-Key: " + wsKey + "\r\n"
        "Sec-WebSocket-Version: 13\r\n\r\n";

    sock.write(handshake);
    sock.flush();

    QByteArray buffer;
    QElapsedTimer timer;
    timer.start();
    int hdrEnd = -1;
    while (timer.elapsed() < 2000) {
        if (sock.waitForReadyRead(100)) {
            buffer.append(sock.readAll());
            hdrEnd = buffer.indexOf("\r\n\r\n");
            if (hdrEnd >= 0) {
                break;
            }
        }
    }
    if (hdrEnd < 0 || !buffer.left(hdrEnd).contains("101")) {
        m_lastError = QStringLiteral("CDP WebSocket handshake failed.");
        return false;
    }
    buffer.remove(0, hdrEnd + 4);

    const int cmdId = m_nextId++;
    QJsonObject req;
    req[QStringLiteral("id")] = cmdId;
    req[QStringLiteral("method")] = method;
    req[QStringLiteral("params")] = params;

    sock.write(buildMaskedWsTextFrame(QJsonDocument(req).toJson(QJsonDocument::Compact)));
    sock.flush();

    while (timer.elapsed() < timeoutMs) {
        quint8 opcode = 0;
        QByteArray payload;
        if (!readNextWsFrame(sock, buffer, opcode, payload, timeoutMs - static_cast<int>(timer.elapsed()))) {
            break;
        }
        if (opcode == 0x08) {
            break;
        }
        if (opcode == 0x01) {
            const QJsonDocument respDoc = QJsonDocument::fromJson(payload);
            const QJsonObject respObj = respDoc.object();
            if (respObj.value(QStringLiteral("id")).toInt(-1) == cmdId) {
                if (respObj.contains(QStringLiteral("error"))) {
                    m_lastError = respObj.value(QStringLiteral("error")).toObject()
                                      .value(QStringLiteral("message")).toString();
                    return false;
                }
                if (outResponse) {
                    *outResponse = respObj.value(QStringLiteral("result")).toObject();
                }
                return true;
            }
        }
    }

    m_lastError = QStringLiteral("CDP command '%1' timed out.").arg(method);
    return false;
}

bool BrowserAutomator::navigate(const QString& url, int waitMsAfter)
{
    QJsonObject params;
    params[QStringLiteral("url")] = url;
    const bool ok = sendCdpCommand(QStringLiteral("Page.navigate"), params);
    if (ok && waitMsAfter > 0) {
        QThread::msleep(static_cast<unsigned long>(waitMsAfter));
    }
    return ok;
}

bool BrowserAutomator::moveMouse(int x, int y)
{
    QJsonObject params;
    params[QStringLiteral("type")] = QStringLiteral("mouseMoved");
    params[QStringLiteral("x")] = x;
    params[QStringLiteral("y")] = y;
    return sendCdpCommand(QStringLiteral("Input.dispatchMouseEvent"), params);
}

bool BrowserAutomator::moveMouseSmooth(int fromX, int fromY, int toX, int toY, int steps)
{
    if (steps <= 1 || (fromX == toX && fromY == toY)) {
        return moveMouse(toX, toY);
    }

    for (int i = 1; i <= steps; ++i) {
        const double t = static_cast<double>(i) / static_cast<double>(steps);
        // Smoothstep ease-in-out curve
        const double ease = t * t * (3.0 - 2.0 * t);
        int curX = fromX + static_cast<int>((toX - fromX) * ease);
        int curY = fromY + static_cast<int>((toY - fromY) * ease);
        if (i < steps) {
            curX += static_cast<int>(QRandomGenerator::global()->bounded(-2, 3));
            curY += static_cast<int>(QRandomGenerator::global()->bounded(-2, 3));
        }
        if (!moveMouse(curX, curY)) {
            return false;
        }
        if (i < steps) {
            QThread::msleep(static_cast<unsigned long>(QRandomGenerator::global()->bounded(8, 17)));
        }
    }
    return true;
}

bool BrowserAutomator::clickAt(int x, int y)
{
    if (!moveMouse(x, y)) {
        return false;
    }
    QThread::msleep(static_cast<unsigned long>(QRandomGenerator::global()->bounded(18, 45)));

    QJsonObject down;
    down[QStringLiteral("type")] = QStringLiteral("mousePressed");
    down[QStringLiteral("x")] = x;
    down[QStringLiteral("y")] = y;
    down[QStringLiteral("button")] = QStringLiteral("left");
    down[QStringLiteral("clickCount")] = 1;
    if (!sendCdpCommand(QStringLiteral("Input.dispatchMouseEvent"), down)) {
        return false;
    }

    QThread::msleep(static_cast<unsigned long>(QRandomGenerator::global()->bounded(25, 65)));

    QJsonObject up = down;
    up[QStringLiteral("type")] = QStringLiteral("mouseReleased");
    return sendCdpCommand(QStringLiteral("Input.dispatchMouseEvent"), up);
}

bool BrowserAutomator::scrollAt(int x, int y, int deltaY)
{
    QJsonObject params;
    params[QStringLiteral("type")] = QStringLiteral("mouseWheel");
    params[QStringLiteral("x")] = x;
    params[QStringLiteral("y")] = y;
    params[QStringLiteral("deltaX")] = 0;
    params[QStringLiteral("deltaY")] = deltaY;
    return sendCdpCommand(QStringLiteral("Input.dispatchMouseEvent"), params);
}

bool BrowserAutomator::evaluateJs(const QString& expression, QJsonObject* outResult)
{
    QJsonObject params;
    params[QStringLiteral("expression")] = expression;
    params[QStringLiteral("returnByValue")] = true;
    return sendCdpCommand(QStringLiteral("Runtime.evaluate"), params, outResult);
}

bool BrowserAutomator::clickSelector(const QString& cssSelector, int fromX, int fromY)
{
    const QString escaped = QString(cssSelector)
                                .replace(QLatin1Char('\\'), QStringLiteral("\\\\"))
                                .replace(QLatin1Char('\''), QStringLiteral("\\'"));
    const QString js = QStringLiteral(
        "(() => {"
        "  const el = document.querySelector('%1');"
        "  if (!el) return null;"
        "  el.scrollIntoView({block:'center'});"
        "  const r = el.getBoundingClientRect();"
        "  return { x: Math.round(r.left + r.width / 2), y: Math.round(r.top + r.height / 2) };"
        "})()").arg(escaped);

    QJsonObject res;
    if (!evaluateJs(js, &res)) {
        return false;
    }
    const QJsonObject val = res.value(QStringLiteral("result")).toObject().value(QStringLiteral("value")).toObject();
    if (!val.contains(QStringLiteral("x")) || !val.contains(QStringLiteral("y"))) {
        m_lastError = QStringLiteral("Selector not found: %1").arg(cssSelector);
        return false;
    }
    const int tx = val.value(QStringLiteral("x")).toInt();
    const int ty = val.value(QStringLiteral("y")).toInt();
    if (fromX >= 0 && fromY >= 0) {
        if (!moveMouseSmooth(fromX, fromY, tx, ty, 8)) {
            return false;
        }
    }
    return clickAt(tx, ty);
}

bool BrowserAutomator::typeText(const QString& text)
{
    QJsonObject params;
    params[QStringLiteral("text")] = text;
    return sendCdpCommand(QStringLiteral("Input.insertText"), params);
}

bool BrowserAutomator::typeTextHuman(const QString& text, int minDelayMs, int maxDelayMs)
{
    const int lo = std::max(5, std::min(minDelayMs, maxDelayMs));
    const int hi = std::max(lo, std::max(minDelayMs, maxDelayMs));

    for (const QChar ch : text) {
        if (ch == QLatin1Char('\n') || ch == QLatin1Char('\r')) {
            if (!pressEnter()) {
                return false;
            }
        } else {
            const QString s(ch);
            QJsonObject down;
            down[QStringLiteral("type")] = QStringLiteral("keyDown");
            down[QStringLiteral("key")] = s;
            down[QStringLiteral("text")] = s;
            down[QStringLiteral("unmodifiedText")] = s;
            if (!sendCdpCommand(QStringLiteral("Input.dispatchKeyEvent"), down)) {
                return false;
            }

            QThread::msleep(static_cast<unsigned long>(QRandomGenerator::global()->bounded(12, 28)));

            QJsonObject up;
            up[QStringLiteral("type")] = QStringLiteral("keyUp");
            up[QStringLiteral("key")] = s;
            if (!sendCdpCommand(QStringLiteral("Input.dispatchKeyEvent"), up)) {
                return false;
            }
        }
        QThread::msleep(static_cast<unsigned long>(QRandomGenerator::global()->bounded(lo, hi + 1)));
    }
    return true;
}

bool BrowserAutomator::setSelectorValue(const QString& cssSelector, const QString& text, bool humanTyping)
{
    if (!cssSelector.isEmpty() && !clickSelector(cssSelector)) {
        return false;
    }
    return humanTyping ? typeTextHuman(text) : typeText(text);
}

bool BrowserAutomator::pressEnter()
{
    QJsonObject down;
    down[QStringLiteral("type")] = QStringLiteral("keyDown");
    down[QStringLiteral("key")] = QStringLiteral("Enter");
    down[QStringLiteral("code")] = QStringLiteral("Enter");
    down[QStringLiteral("windowsVirtualKeyCode")] = 13;
    down[QStringLiteral("nativeVirtualKeyCode")] = 13;
    if (!sendCdpCommand(QStringLiteral("Input.dispatchKeyEvent"), down)) {
        return false;
    }

    QJsonObject up = down;
    up[QStringLiteral("type")] = QStringLiteral("keyUp");
    return sendCdpCommand(QStringLiteral("Input.dispatchKeyEvent"), up);
}

bool BrowserAutomator::captureScreenshot(const QString& savePngPath)
{
    QJsonObject params;
    params[QStringLiteral("format")] = QStringLiteral("png");
    QJsonObject res;
    if (!sendCdpCommand(QStringLiteral("Page.captureScreenshot"), params, &res, 15000)) {
        return false;
    }
    const QByteArray b64 = res.value(QStringLiteral("data")).toString().toLatin1();
    if (b64.isEmpty()) {
        m_lastError = QStringLiteral("Empty screenshot data from CDP.");
        return false;
    }
    const QFileInfo fi(savePngPath);
    QDir().mkpath(fi.absolutePath());
    QFile file(savePngPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        m_lastError = QStringLiteral("Cannot open file for screenshot: %1").arg(savePngPath);
        return false;
    }
    return file.write(QByteArray::fromBase64(b64)) != -1;
}

bool BrowserAutomator::injectRecorderScript(int mouseSampleRateHz)
{
    const int moveIntervalMs = (mouseSampleRateHz > 0)
        ? std::max(10, 1000 / mouseSampleRateHz)
        : 0;

    const QString script = QStringLiteral(
        "(() => {"
        "  if (window.__masiautoInstalled) return 'already';"
        "  window.__masiautoInstalled = true;"
        "  window.__masiautoEvents = window.__masiautoEvents || [];"
        "  window.__masiautoStartTs = window.__masiautoStartTs || performance.now();"
        "  const ts = () => Math.round(performance.now() - window.__masiautoStartTs);"
        "  function cssPath(el) {"
        "    if (!el || el.nodeType !== 1) return '';"
        "    if (el.id) return '#' + CSS.escape(el.id);"
        "    if (el.name) return el.tagName.toLowerCase() + '[name=\"' + CSS.escape(el.name) + '\"]';"
        "    const parts = [];"
        "    let cur = el;"
        "    while (cur && cur.nodeType === 1 && cur.tagName !== 'HTML') {"
        "      let sel = cur.tagName.toLowerCase();"
        "      if (cur.id) { parts.unshift('#' + CSS.escape(cur.id)); break; }"
        "      const sibs = cur.parentNode ? Array.from(cur.parentNode.children).filter(c => c.tagName === cur.tagName) : [];"
        "      if (sibs.length > 1) sel += ':nth-of-type(' + (sibs.indexOf(cur) + 1) + ')';"
        "      parts.unshift(sel);"
        "      cur = cur.parentNode;"
        "    }"
        "    return parts.join(' > ');"
        "  }"
        "  const moveInterval = %1;"
        "  let lastMoveTs = 0;"
        "  if (moveInterval > 0) {"
        "    document.addEventListener('mousemove', (e) => {"
        "      const now = performance.now();"
        "      if (now - lastMoveTs >= moveInterval) {"
        "        lastMoveTs = now;"
        "        window.__masiautoEvents.push({ type: 'MouseMove', x: Math.round(e.clientX), y: Math.round(e.clientY), ts: ts() });"
        "      }"
        "    }, true);"
        "  }"
        "  let lastWheelTs = 0;"
        "  document.addEventListener('wheel', (e) => {"
        "    const now = performance.now();"
        "    if (now - lastWheelTs >= 100) {"
        "      lastWheelTs = now;"
        "      window.__masiautoEvents.push({ type: 'Scroll', x: Math.round(e.clientX), y: Math.round(e.clientY), text: String(Math.round(e.deltaY)), ts: ts() });"
        "    }"
        "  }, true);"
        "  document.addEventListener('click', (e) => {"
        "    window.__masiautoEvents.push({ type: 'Click', x: Math.round(e.clientX), y: Math.round(e.clientY), selector: cssPath(e.target), ts: ts() });"
        "  }, true);"
        "  document.addEventListener('change', (e) => {"
        "    const t = e.target;"
        "    if (t && (t.tagName === 'INPUT' || t.tagName === 'TEXTAREA')) {"
        "      window.__masiautoEvents.push({ type: 'InputText', selector: cssPath(t), text: t.value || '', ts: ts() });"
        "    }"
        "  }, true);"
        "  document.addEventListener('keydown', (e) => {"
        "    if (e.key === 'Enter') {"
        "      const t = document.activeElement;"
        "      if (t && (t.tagName === 'INPUT' || t.tagName === 'TEXTAREA') && t.value) {"
        "        window.__masiautoEvents.push({ type: 'InputText', selector: cssPath(t), text: t.value, ts: ts() });"
        "      }"
        "      window.__masiautoEvents.push({ type: 'KeyPress', key: 'Enter', ts: ts() });"
        "    }"
        "  }, true);"
        "  return 'ok';"
        "})()").arg(moveIntervalMs);
    return evaluateJs(script);
}

bool BrowserAutomator::startRecording(const QString& sessionName,
                                      const QString& profileDirectory,
                                      int mouseSampleRateHz)
{
    if (!isRunning()) {
        m_lastError = QStringLiteral("Browser is not running.");
        return false;
    }
    m_recordedSession = BrowserSession{};
    m_recordedSession.name = sessionName;
    m_recordedSession.profileDirectory = profileDirectory;
    m_recordedSession.mouseSampleRateHz = mouseSampleRateHz;
    m_lastRecordedUrl.clear();
    m_recordTimer.start();

    injectRecorderScript(mouseSampleRateHz);
    m_recording = true;
    emit recordingChanged();
    m_recordPollTimer.start(350);
    return true;
}

void BrowserAutomator::pollRecordedEvents()
{
    if (!m_recording || !isRunning()) {
        return;
    }

    // Re-inject after page navigation if needed
    injectRecorderScript(m_recordedSession.mouseSampleRateHz);

    QJsonObject res;
    const QString js = QStringLiteral(
        "(() => {"
        "  const evs = (window.__masiautoEvents || []).splice(0);"
        "  return { url: window.location.href, events: evs };"
        "})()");
    if (!evaluateJs(js, &res)) {
        return;
    }

    const QJsonObject val = res.value(QStringLiteral("result")).toObject().value(QStringLiteral("value")).toObject();
    const QString url = val.value(QStringLiteral("url")).toString();
    if (!url.isEmpty() && url != m_lastRecordedUrl && url != QLatin1String("about:blank")) {
        m_lastRecordedUrl = url;
        BrowserAction nav;
        nav.timestampMs = m_recordTimer.elapsed();
        nav.type = BrowserActionType::Navigate;
        nav.url = url;
        m_recordedSession.actions.push_back(nav);
        emit browserLog(QStringLiteral("[Rec Browser] Navigate: %1").arg(url));
    }

    const QJsonArray arr = val.value(QStringLiteral("events")).toArray();
    for (const QJsonValue& item : arr) {
        const QJsonObject obj = item.toObject();
        BrowserAction act = BrowserAction::fromJson(obj);
        if (act.timestampMs <= 0) {
            act.timestampMs = m_recordTimer.elapsed();
        }
        m_recordedSession.actions.push_back(act);
        if (act.type != BrowserActionType::MouseMove) {
            emit browserLog(QStringLiteral("[Rec Browser] %1 (%2)")
                                .arg(actionTypeToString(act.type),
                                     act.text.isEmpty() ? act.cssSelector : act.text));
        }
    }
}

void BrowserAutomator::addScreenshotStep()
{
    if (!m_recording) {
        return;
    }
    BrowserAction shot;
    shot.timestampMs = m_recordTimer.elapsed();
    shot.type = BrowserActionType::Screenshot;
    m_recordedSession.actions.push_back(shot);
    emit browserLog(QStringLiteral("[Rec Browser] Added Screenshot step"));
}

BrowserSession BrowserAutomator::stopRecording()
{
    if (m_recording) {
        pollRecordedEvents();
        m_recordPollTimer.stop();
        m_recording = false;
        emit recordingChanged();
    }
    return m_recordedSession;
}

bool BrowserAutomator::replaySession(const BrowserSession& session,
                                     bool headless,
                                     const QString& screenshotDir,
                                     int debugPort,
                                     double speedMultiplier)
{
    if (session.actions.empty()) {
        m_lastError = QStringLiteral("Browser session is empty.");
        return false;
    }

    if (!launch(headless, debugPort, QString(), session.profileDirectory, 1920, 1080)) {
        return false;
    }

    m_stopReplay = false;
    const double spd = (speedMultiplier > 0.05) ? speedMultiplier : 1.0;
    bool allOk = true;
    int shotIndex = 1;
    qint64 prevTs = 0;
    int lastX = 960;
    int lastY = 540;

    for (size_t i = 0; i < session.actions.size(); ++i) {
        if (m_stopReplay.load()) {
            allOk = false;
            break;
        }
        const BrowserAction& act = session.actions[i];

        if (act.timestampMs > prevTs) {
            qint64 remaining = static_cast<qint64>((act.timestampMs - prevTs) / spd);
            while (remaining > 0 && !m_stopReplay.load()) {
                const qint64 step = std::min<qint64>(50, remaining);
                QThread::msleep(static_cast<unsigned long>(step));
                remaining -= step;
            }
            if (m_stopReplay.load()) {
                allOk = false;
                break;
            }
            prevTs = act.timestampMs;
        }

        switch (act.type) {
        case BrowserActionType::Navigate:
            emit browserLog(QStringLiteral("[Replay Browser] Navigate -> %1").arg(act.url));
            allOk = allOk && navigate(act.url, 1800);
            break;
        case BrowserActionType::MouseMove:
            moveMouse(act.x, act.y);
            lastX = act.x;
            lastY = act.y;
            break;
        case BrowserActionType::Scroll: {
            const int deltaY = act.text.toInt();
            scrollAt(act.x, act.y, deltaY);
            lastX = act.x;
            lastY = act.y;
            break;
        }
        case BrowserActionType::Click: {
            bool ok = false;
            if (!act.cssSelector.isEmpty()) {
                ok = clickSelector(act.cssSelector, lastX, lastY);
            }
            if (!ok && (act.x != 0 || act.y != 0)) {
                moveMouseSmooth(lastX, lastY, act.x, act.y, 8);
                ok = clickAt(act.x, act.y);
            }
            lastX = act.x;
            lastY = act.y;
            emit browserLog(QStringLiteral("[Replay Browser] Click(%1) -> %2")
                                .arg(act.cssSelector, ok ? QStringLiteral("OK") : QStringLiteral("WARN")));
            break;
        }
        case BrowserActionType::InputText: {
            const bool ok = setSelectorValue(act.cssSelector, act.text, true);
            emit browserLog(QStringLiteral("[Replay Browser] Input('%1') -> %2")
                                .arg(act.text, ok ? QStringLiteral("OK") : QStringLiteral("WARN")));
            break;
        }
        case BrowserActionType::KeyPress:
            if (act.key == QLatin1String("Enter")) {
                pressEnter();
                emit browserLog(QStringLiteral("[Replay Browser] KeyPress(Enter)"));
                QThread::msleep(1200);
            }
            break;
        case BrowserActionType::Screenshot: {
            const QString outPath = screenshotDir + QStringLiteral("/browser_replay_%1_%2.png")
                .arg(shotIndex++)
                .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss_zzz")));
            const bool ok = captureScreenshot(outPath);
            emit browserLog(ok ? QStringLiteral("[Replay Browser] Screenshot saved: %1").arg(outPath)
                               : QStringLiteral("[Replay Browser] Screenshot failed: %1").arg(m_lastError));
            allOk = allOk && ok;
            break;
        }
        }
    }
    return allOk;
}

} // namespace masiauto
