#include "companion_client.hpp"

#include <QClipboard>
#include <QCryptographicHash>
#include <QDateTime>
#include <QPointer>
#include <QRegularExpression>
#include <QSaveFile>
#include <QtConcurrentRun>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QSettings>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTextDocument>
#include <QTimer>
#include <QUdpSocket>
#include <QUuid>
#include <QUrl>

#include <cmath>
#include <cstring>

#if defined(Q_OS_ANDROID)
#include <QJniObject>
// QNativeInterface::QAndroidApplication comes in via <QCoreApplication>'s
// qcoreapplication_platform.h include.
#endif

#if defined(CODEBEAT_HAS_MULTIMEDIA)
#include <QAudioDevice>
#include <QAudioOutput>
#include <QAudioSource>
#include <QBuffer>
#include <QCoreApplication>
#include <QMediaDevices>
#include <QMediaPlayer>
#include <QPermission>
#endif

namespace {
// Looping find-my-phone beep: 0.4s 990Hz tone + 0.2s gap, 22.05kHz mono WAV.
QByteArray makeRingToneWav() {
    const int rate = 22050;
    const int toneSamples = rate * 400 / 1000;
    const int totalSamples = rate * 600 / 1000;
    QByteArray data(44 + totalSamples * 2, '\0');
    auto put32 = [&data](int off, quint32 v) {
        data[off] = char(v & 0xff);
        data[off + 1] = char((v >> 8) & 0xff);
        data[off + 2] = char((v >> 16) & 0xff);
        data[off + 3] = char((v >> 24) & 0xff);
    };
    auto put16 = [&data](int off, quint16 v) {
        data[off] = char(v & 0xff);
        data[off + 1] = char((v >> 8) & 0xff);
    };
    std::memcpy(data.data(), "RIFF", 4);
    put32(4, quint32(36 + totalSamples * 2));
    std::memcpy(data.data() + 8, "WAVEfmt ", 8);
    put32(16, 16);
    put16(20, 1);
    put16(22, 1);
    put32(24, quint32(rate));
    put32(28, quint32(rate * 2));
    put16(32, 2);
    put16(34, 16);
    std::memcpy(data.data() + 36, "data", 4);
    put32(40, quint32(totalSamples * 2));
    for (int i = 0; i < totalSamples; ++i) {
        qint16 sample = 0;
        if (i < toneSamples) {
            const double t = double(i) / double(rate);
            sample = qint16(std::sin(2.0 * 3.141592653589793 * 990.0 * t) * 0.6 * 32767.0);
        }
        data[44 + i * 2] = char(sample & 0xff);
        data[44 + i * 2 + 1] = char((sample >> 8) & 0xff);
    }
    return data;
}
} // namespace

CompanionClient::CompanionClient(QObject* parent) : QObject(parent) {
#if defined(CODEBEAT_HAS_MULTIMEDIA)
    // Recording is done with QAudioSource PCM capture (see beginRecording):
    // MediaRecorder codec/container failures on some devices made the old
    // path silently produce nothing ('Recording failed' with no audio).
    recordBuffer_ = new QBuffer(this);
    captureTimer_ = new QTimer(this);
    captureTimer_->setInterval(100);
    connect(captureTimer_, &QTimer::timeout, this, &CompanionClient::captureTick);
    audioOutput_ = new QAudioOutput(this);
    player_ = new QMediaPlayer(this);
    player_->setAudioOutput(audioOutput_);
    connect(player_, &QMediaPlayer::errorOccurred, this,
            [this](QMediaPlayer::Error, const QString& errorString) {
                setStatus(QStringLiteral("Playback error: %1").arg(errorString));
            });
    connect(player_, &QMediaPlayer::mediaStatusChanged, this,
            [this](QMediaPlayer::MediaStatus status) {
                if (status == QMediaPlayer::EndOfMedia && !busy_) {
                    setStatus(QStringLiteral("✓ Connected to Codebeat"));
                }
            });
#endif
    // Restore last paired PC from settings.
    QSettings settings;
    pcUrl_ = settings.value(QStringLiteral("pcUrl"), pcUrl_).toString();
    token_ = settings.value(QStringLiteral("token")).toString();
    speakReplies_ = settings.value(QStringLiteral("speakReplies"), false).toBool();
    pinSalt_ = settings.value(QStringLiteral("pinSalt")).toString();
    pinHash_ = settings.value(QStringLiteral("pinHash")).toString();
    pinSet_ = !pinHash_.isEmpty();
    locked_ = pinSet_;
    loadCache();
    if (!cachedConversations_.isEmpty()) {
        conversations_ = cachedConversations_;
    }

    // Poll for PC-issued phone commands (find-my-phone ring) while paired.
    pollTimer_ = new QTimer(this);
    pollTimer_->setInterval(15000);
    connect(pollTimer_, &QTimer::timeout, this, &CompanionClient::pollCommands);
    pollTimer_->start();

    // LAN discovery: the PC broadcasts "CODEBEAT1 <port>" (UDP 8766) while
    // its sync server runs; adopt the sender's current address automatically
    // so DHCP changes never break pairing.
    discoverySocket_ = new QUdpSocket(this);
    if (discoverySocket_->bind(QHostAddress::AnyIPv4, 8766,
                               QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint)) {
        connect(discoverySocket_, &QUdpSocket::readyRead, this,
                &CompanionClient::onDiscoveryDatagram);
    }

    // Sign-in-once: with a saved token the app auto-connects on launch,
    // retries while foregrounded, and reconnects immediately on foreground.
    reconnectTimer_ = new QTimer(this);
    reconnectTimer_->setInterval(10000);
    connect(reconnectTimer_, &QTimer::timeout, this, [this]() {
        if (!connected_ && !connecting_ && !token_.isEmpty() &&
            QGuiApplication::applicationState() == Qt::ApplicationActive) {
            connectToServer();
        }
    });
    reconnectTimer_->start();
    if (qGuiApp != nullptr) {
        connect(qGuiApp, &QGuiApplication::applicationStateChanged, this,
                [this](Qt::ApplicationState state) {
                    if (state == Qt::ApplicationActive && !connected_ && !connecting_ &&
                        !token_.isEmpty()) {
                        connectToServer();
                    } else if (state == Qt::ApplicationInactive ||
                               state == Qt::ApplicationSuspended) {
                        if (pinSet_ && !locked_) {
                            locked_ = true;
                            emit lockedChanged();
                        }
                    }
                });
    }
    if (!token_.isEmpty()) {
        QTimer::singleShot(600, this, &CompanionClient::connectToServer);
    }
}

void CompanionClient::onDiscoveryDatagram() {
    while (discoverySocket_->hasPendingDatagrams()) {
        QByteArray data(static_cast<qsizetype>(discoverySocket_->pendingDatagramSize()), '\0');
        QHostAddress sender;
        quint16 senderPort = 0;
        discoverySocket_->readDatagram(data.data(), data.size(), &sender, &senderPort);
        const QString payload = QString::fromUtf8(data).trimmed();
        if (!payload.startsWith(QStringLiteral("CODEBEAT1 "))) {
            continue;
        }
        bool ok = false;
        const int port = payload.mid(10).trimmed().toInt(&ok);
        if (!ok || port <= 0 || port > 65535) {
            continue;
        }
        const QString discovered = QStringLiteral("http://%1:%2").arg(sender.toString()).arg(port);
        // Never overwrite a manually-set Tailscale (100.64.0.0/10) address:
        // it is the deliberate remote endpoint and works from anywhere,
        // whereas LAN discovery is only an optimisation for the default case.
        bool isTailnet = false;
        const QStringList octets = QUrl(pcUrl_).host().split(QLatin1Char('.'));
        if (octets.size() == 4 && octets.at(0) == QStringLiteral("100")) {
            bool ok = false;
            const int second = octets.at(1).toInt(&ok);
            isTailnet = ok && second >= 64 && second <= 127;
        }
        // Adopt only while disconnected: once a session is up, keep the
        // working endpoint (avoid flapping when multiple beacons exist).
        if (!connected_ && !isTailnet && discovered != pcUrl_) {
            setPcUrl(discovered);
            setStatus(QStringLiteral("Found Codebeat on this network: %1").arg(discovered));
        }
        if (!token_.isEmpty() && !connected_ && !connecting_) {
            connectToServer();
        }
    }
}

void CompanionClient::setPcUrl(const QString& url) {
    QString normalized = url.trimmed();
    if (!normalized.startsWith(QStringLiteral("http://")) &&
        !normalized.startsWith(QStringLiteral("https://"))) {
        normalized = QStringLiteral("http://") + normalized;
    }
    if (normalized.endsWith(QLatin1Char('/'))) {
        normalized.chop(1);
    }
    if (normalized == pcUrl_) {
        return;
    }
    pcUrl_ = normalized;
    emit pcUrlChanged();
    QSettings pcSettings;
    pcSettings.setValue(QStringLiteral("pcUrl"), pcUrl_);
    pcSettings.sync();
}

void CompanionClient::setToken(const QString& token) {
    const QString trimmed = token.trimmed();
    if (trimmed == token_) {
        return;
    }
    token_ = trimmed;
    emit tokenChanged();
    QSettings settings;
    settings.setValue(QStringLiteral("token"), token_);
    settings.sync();  // flush now: async prefs writes can be lost if the OS kills us
    saveCache();  // backup copy inside the atomic cache file (survives prefs loss)
}

void CompanionClient::setSpeakReplies(bool on) {
    if (on == speakReplies_) {
        return;
    }
    speakReplies_ = on;
    emit speakRepliesChanged();
    QSettings().setValue(QStringLiteral("speakReplies"), speakReplies_);
}

void CompanionClient::setComposerText(const QString& text) {
    if (text == composerText_) {
        return;
    }
    composerText_ = text;
    emit composerTextChanged();
}

void CompanionClient::setBusy(bool busy) {
    if (busy == busy_) {
        return;
    }
    busy_ = busy;
    emit busyChanged();
}

void CompanionClient::setStatus(const QString& text) {
    statusText_ = text;
    emit statusTextChanged();
}

void CompanionClient::setConnected(bool connected) {
    if (connected == connected_) {
        return;
    }
    connected_ = connected;
    emit connectedChanged();
}

QUrl CompanionClient::apiUrl(const QString& path) const {
    return QUrl(pcUrl_ + path);
}

QNetworkRequest CompanionClient::authedRequest(const QUrl& url) const {
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    if (!token_.isEmpty()) {
        req.setRawHeader("X-Codebeat-Token", token_.toLatin1());
    }
    return req;
}

void CompanionClient::fail(const QString& message) {
    setBusy(false);
    if (recording_) {
        recording_ = false;
        emit recordingChanged();
    }
    setStatus(QStringLiteral("⚠ ") + message);
}

void CompanionClient::connectToServer() {
    if (connecting_) {
        return;
    }
    connecting_ = true;
    setBusy(true);
    setStatus(QStringLiteral("Connecting to %1…").arg(pcUrl_));
    QNetworkRequest req(apiUrl(QStringLiteral("/api/ping")));
    req.setTransferTimeout(10000);
    QNetworkReply* reply = nam_.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        connecting_ = false;
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        reply->deleteLater();
        if (code == 200) {
            setConnected(true);
            setStatus(QStringLiteral("✓ Connected to Codebeat"));
            setBusy(false);
            refreshConversations();
            refreshStatus();
            flushPending();
        } else {
            setConnected(false);
            fail(QStringLiteral("Could not reach %1 (HTTP %2) — check address, token and that Codebeat is running")
                     .arg(pcUrl_)
                     .arg(code));
        }
    });
}

void CompanionClient::refreshConversations() {
    if (!connected_) {
        return;
    }
    QNetworkRequest req = authedRequest(apiUrl(QStringLiteral("/api/conversations")));
    req.setTransferTimeout(15000);
    QNetworkReply* reply = nam_.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        const QByteArray body = reply->readAll();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        reply->deleteLater();
        if (code != 200) {
            fail(QStringLiteral("Failed to load conversations (HTTP %1)%2")
                     .arg(code)
                     .arg(code == 401 ? QStringLiteral(" — token rejected: re-enter it from PC Settings > Phone Companion")
                                      : QString{}));
            return;
        }
        QJsonParseError err;
        const auto doc = QJsonDocument::fromJson(body, &err);
        QVariantList list;
        if (err.error == QJsonParseError::NoError && doc.isObject()) {
            for (const auto& v : doc.object().value(QStringLiteral("conversations")).toArray()) {
                const auto o = v.toObject();
                list.append(QVariantMap{
                    {QStringLiteral("id"), o.value(QStringLiteral("id")).toString()},
                    {QStringLiteral("title"), o.value(QStringLiteral("title")).toString()},
                    {QStringLiteral("updatedAt"), o.value(QStringLiteral("updatedAt")).toString()},
                    {QStringLiteral("pinned"), o.value(QStringLiteral("pinned")).toBool(false)},
                    {QStringLiteral("folder"), o.value(QStringLiteral("folder")).toString()},
                });
            }
        }
        conversations_ = list;
        cachedConversations_ = list;
        saveCache();
        emit conversationsChanged();
    });
}

QVariantList CompanionClient::turnsFromHtml(const QString& html) const {
    QVariantList out;
    // Restore code fences: the PC markdown renderer emits fenced blocks as
    // styled <div> elements (background #0b1220, Monospace, <br>-joined,
    // &nbsp; spaces). Convert them back to ``` markers so the QML bubble
    // parser renders code boxes + chips for history messages too.
    QString processed = html;
    {
        static const QRegularExpression fenceRx(
            QStringLiteral("<(?:div|p)[^>]*background-color:\\s*#0b1220[^>]*>(.*?)</(?:div|p)>"),
            QRegularExpression::DotMatchesEverythingOption |
                QRegularExpression::CaseInsensitiveOption);
        int offset = 0;
        QRegularExpressionMatch match;
        while ((match = fenceRx.match(processed, offset)).hasMatch()) {
            QString body = match.captured(1);
            body.replace(QRegularExpression(QStringLiteral("<br\\s*/?>")),
                         QStringLiteral("\n"));
            body.replace(QStringLiteral("&nbsp;"), QStringLiteral(" "));
            body.replace(QChar(0xA0), QLatin1Char(' '));
            body.replace(QRegularExpression(QStringLiteral("<[^>]+>")), QString{});
            body.replace(QStringLiteral("&lt;"), QStringLiteral("<"));
            body.replace(QStringLiteral("&gt;"), QStringLiteral(">"));
            body.replace(QStringLiteral("&quot;"), QStringLiteral("\""));
            body.replace(QStringLiteral("&#39;"), QStringLiteral("'"));
            body.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
            const QString replacement = QStringLiteral("\n```\n") + body.trimmed() +
                                        QStringLiteral("\n```\n");
            processed.replace(match.capturedStart(), match.capturedLength(), replacement);
            offset = match.capturedStart() + replacement.size();
        }
    }
    QTextDocument doc;
    doc.setHtml(processed);
    // Turn labels normally start a paragraph, but a turn appended at the
    // document end can glue onto the previous block ("...)You: ..."), which
    // the line-based split below would miss. Force a line break before any
    // label that is not already at a line start.
    QString plain = doc.toPlainText();
    for (const QString& label : {QStringLiteral("You:"), QStringLiteral("Codebeat:")}) {
        for (int i = plain.indexOf(label, 1); i > 0;) {
            if (plain.at(i - 1) != QLatin1Char('\n')) {
                plain.insert(i, QLatin1Char('\n'));
            }
            i = plain.indexOf(label, i + label.size() + 1);
        }
    }
    QString currentRole;
    QStringList currentLines;
    auto flush = [&]() {
        if (!currentRole.isEmpty()) {
            const QString text = currentLines.join(QStringLiteral("\n")).trimmed();
            if (!text.isEmpty()) {
                out.append(QVariantMap{{QStringLiteral("role"), currentRole},
                                       {QStringLiteral("text"), text}});
            }
        }
        currentLines.clear();
    };
    for (const auto& line : plain.split('\n')) {
        const QString t = line.trimmed();
        if (t.startsWith(QStringLiteral("You:"))) {
            flush();
            currentRole = QStringLiteral("user");
            currentLines.append(t.mid(4).trimmed());
        } else if (t.startsWith(QStringLiteral("Codebeat:"))) {
            flush();
            currentRole = QStringLiteral("assistant");
            QString rest = t.mid(9).trimmed();
            if (rest.startsWith(QStringLiteral("Replying…"))) {
                rest = rest.mid(9).trimmed();
            }
            currentLines.append(rest);
        } else if (!currentRole.isEmpty() && !t.isEmpty()) {
            currentLines.append(t);
        }
    }
    flush();
    return out;
}

void CompanionClient::openConversation(const QString& id) {
    if (id.isEmpty()) {
        return;
    }
    activeConversationId_ = id;
    emit activeConversationIdChanged();
    if (!connected_) {
        if (cachedMessages_.contains(id)) {
            messages_ = cachedMessages_.value(id);
            emit messagesChanged();
            emit conversationOpened();
            setStatus(QStringLiteral("Offline copy — reconnect to sync freshest"));
        } else {
            setStatus(QStringLiteral("Offline — no saved copy of this chat yet"));
        }
        return;
    }
    setBusy(true);
    QNetworkRequest req = authedRequest(apiUrl(QStringLiteral("/api/conversations/") + id));
    req.setTransferTimeout(30000);
    QNetworkReply* reply = nam_.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        const QByteArray body = reply->readAll();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        reply->deleteLater();
        setBusy(false);
        const QString openedId = activeConversationId_;
        if (code != 200) {
            if (cachedMessages_.contains(openedId)) {
                messages_ = cachedMessages_.value(openedId);
                emit messagesChanged();
                emit conversationOpened();
                setStatus(QStringLiteral("Offline copy — reconnect to sync freshest"));
            } else {
                fail(QStringLiteral("Failed to open conversation (HTTP %1)%2")
                         .arg(code)
                         .arg(code == 401 ? QStringLiteral(" — token rejected: re-enter it from PC Settings > Phone Companion")
                                          : QString{}));
            }
            return;
        }
        QJsonParseError err;
        const auto doc = QJsonDocument::fromJson(body, &err);
        if (err.error != QJsonParseError::NoError || !doc.isObject()) {
            fail(QStringLiteral("Bad server response"));
            return;
        }
        messages_ = turnsFromHtml(doc.object().value(QStringLiteral("html")).toString());
        cachedMessages_.insert(openedId, messages_);
        saveCache();
        emit messagesChanged();
        emit conversationOpened();
    });
}

void CompanionClient::newConversation() {
    if (!connected_) {
        setStatus(QStringLiteral("Connect to your PC first"));
        return;
    }
    QNetworkRequest req = authedRequest(apiUrl(QStringLiteral("/api/conversations")));
    req.setTransferTimeout(15000);
    const QByteArray payload = QJsonDocument(QJsonObject{}).toJson(QJsonDocument::Compact);
    QNetworkReply* reply = nam_.post(req, payload);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        const QByteArray body = reply->readAll();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        reply->deleteLater();
        if (code != 200) {
            fail(QStringLiteral("Could not create chat (HTTP %1)").arg(code));
            return;
        }
        QJsonParseError err;
        const auto doc = QJsonDocument::fromJson(body, &err);
        const QString id = doc.object().value(QStringLiteral("id")).toString();
        if (id.isEmpty()) {
            fail(QStringLiteral("Bad server response"));
            return;
        }
        activeConversationId_ = id;
        emit activeConversationIdChanged();
        messages_.clear();
        emit messagesChanged();
        refreshConversations();
        emit conversationOpened();
    });
}

void CompanionClient::deleteConversation(const QString& id) {
    QNetworkRequest req = authedRequest(apiUrl(QStringLiteral("/api/conversations/") + id));
    req.setTransferTimeout(15000);
    QNetworkReply* reply = nam_.deleteResource(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, id]() {
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        reply->deleteLater();
        if (code != 200) {
            fail(QStringLiteral("Delete failed (HTTP %1)").arg(code));
            return;
        }
        if (id == activeConversationId_) {
            activeConversationId_.clear();
            emit activeConversationIdChanged();
            messages_.clear();
            emit messagesChanged();
        }
        refreshConversations();
    });
}

void CompanionClient::sendMessage(const QString& text) {
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty() || busy_) {
        return;
    }
    if (!connected_) {
        queueOffline(trimmed);
        return;
    }
    sendChatRequest(trimmed, true, [this](bool ok, const QString& replyText) {
        if (ok) {
            const bool loopSpeak = speakNextReply_;
            speakNextReply_ = false;
            if (speakReplies_ || loopSpeak) {
                speakText(replyText);
            }
            if (voiceLoopActive_) {
                const int delay = loopSpeak ? qMin(12000, 700 + int(replyText.size()) * 70) : 700;
                QTimer::singleShot(delay, this, &CompanionClient::voiceLoopStep);
            }
        } else {
            speakNextReply_ = false;
            if (voiceLoopActive_) {
                QTimer::singleShot(1500, this, &CompanionClient::voiceLoopStep);
            }
        }
    });
}

void CompanionClient::sendChatRequest(const QString& text, bool appendLocal,
                                      std::function<void(bool, const QString&)> done) {
    const QString trimmed = text.trimmed();
    if (appendLocal) {
        messages_.append(QVariantMap{{QStringLiteral("role"), QStringLiteral("user")},
                                     {QStringLiteral("text"), trimmed}});
        emit messagesChanged();
        setComposerText(QString{});
    }
    setBusy(true);
    setStatus(QStringLiteral("Codebeat is thinking…"));

    QJsonObject body;
    body.insert(QStringLiteral("conversationId"), activeConversationId_);
    body.insert(QStringLiteral("text"), trimmed);
    QNetworkRequest req = authedRequest(apiUrl(QStringLiteral("/api/chat")));
    req.setTransferTimeout(240000);  // local LLM generation can take a while
    QNetworkReply* reply = nam_.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, done, trimmed]() {
        const QByteArray data = reply->readAll();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        reply->deleteLater();
        setBusy(false);
        QJsonParseError err;
        const auto doc = QJsonDocument::fromJson(data, &err);
        if (code != 200 || err.error != QJsonParseError::NoError || !doc.isObject()) {
            const QString serverErr = doc.object().value(QStringLiteral("error")).toString();
            messages_.append(QVariantMap{{QStringLiteral("role"), QStringLiteral("system")},
                                         {QStringLiteral("text"), QStringLiteral("⚠ ") +
                                                                     (serverErr.isEmpty()
                                                                          ? QStringLiteral("Reply failed (HTTP %1)").arg(code)
                                                                          : serverErr)}});
            emit messagesChanged();
            setStatus(QStringLiteral("Reply failed"));
            if (done) {
                done(false, QString{});
            }
            return;
        }
        const auto obj = doc.object();
        const QString replyText = obj.value(QStringLiteral("reply")).toString();
        const QString convId = obj.value(QStringLiteral("conversationId")).toString();
        if (!convId.isEmpty() && convId != activeConversationId_) {
            activeConversationId_ = convId;
            emit activeConversationIdChanged();
        }
        messages_.append(QVariantMap{{QStringLiteral("role"), QStringLiteral("assistant")},
                                     {QStringLiteral("text"), replyText}});
        emit messagesChanged();
        setStatus(QStringLiteral("✓ Connected to Codebeat"));
        // Offline cache: remember this conversation + messages on the phone.
        if (!convId.isEmpty()) {
            cachedMessages_.insert(convId, messages_);
            bool found = false;
            for (auto& entry : cachedConversations_) {
                auto map = entry.toMap();
                if (map.value(QStringLiteral("id")).toString() == convId) {
                    map.insert(QStringLiteral("updatedAt"),
                               QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
                    entry = map;
                    found = true;
                    break;
                }
            }
            if (!found) {
                cachedConversations_.prepend(
                    QVariantMap{{QStringLiteral("id"), convId},
                                {QStringLiteral("title"), trimmed.left(32)},
                                {QStringLiteral("updatedAt"),
                                 QDateTime::currentDateTimeUtc().toString(Qt::ISODate)},
                                {QStringLiteral("pinned"), false},
                                {QStringLiteral("folder"), QString{}}});
            }
            saveCache();
        }
        refreshConversations();
        if (done) {
            done(true, replyText);
        }
    });
}

QString CompanionClient::cacheFilePath() const {
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) +
           QStringLiteral("/offline_cache.json");
}

void CompanionClient::loadCache() {
    QFile f(cacheFilePath());
    if (!f.open(QIODevice::ReadOnly)) {
        return;
    }
    QJsonParseError err;
    const auto doc = QJsonDocument::fromJson(f.readAll(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        return;
    }
    const auto obj = doc.object();
    cachedConversations_ = obj.value(QStringLiteral("conversations")).toArray().toVariantList();
    const QJsonObject messagesObj = obj.value(QStringLiteral("messages")).toObject();
    for (auto it = messagesObj.begin(); it != messagesObj.end(); ++it) {
        cachedMessages_.insert(it.key(), it.value().toArray().toVariantList());
    }
    const QJsonObject pendingObj = obj.value(QStringLiteral("pending")).toObject();
    for (auto it = pendingObj.begin(); it != pendingObj.end(); ++it) {
        pendingMessages_.insert(it.key(), it.value().toArray().toVariantList());
    }
    if (token_.isEmpty()) {
        // QSettings token lost (e.g. corrupted prefs): adopt the cache backup.
        const QString cachedToken = obj.value(QStringLiteral("token")).toString().trimmed();
        if (!cachedToken.isEmpty()) {
            token_ = cachedToken;
        }
    }
}

void CompanionClient::saveCache() const {
    QJsonObject messagesObj;
    for (auto it = cachedMessages_.begin(); it != cachedMessages_.end(); ++it) {
        messagesObj.insert(it.key(), QJsonArray::fromVariantList(it.value()));
    }
    QJsonObject pendingObj;
    for (auto it = pendingMessages_.begin(); it != pendingMessages_.end(); ++it) {
        pendingObj.insert(it.key(), QJsonArray::fromVariantList(it.value()));
    }
    const QJsonObject root{{QStringLiteral("token"), token_},
                           {QStringLiteral("conversations"),
                            QJsonArray::fromVariantList(cachedConversations_)},
                           {QStringLiteral("messages"), messagesObj},
                           {QStringLiteral("pending"), pendingObj}};
    const QString path = cacheFilePath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
        f.commit();
    }
}

void CompanionClient::queueOffline(const QString& text) {
    QString convId = activeConversationId_;
    if (convId.isEmpty()) {
        convId = QStringLiteral("local-%1")
                     .arg(QUuid::createUuid().toString(QUuid::WithoutBraces).left(8));
        cachedConversations_.prepend(
            QVariantMap{{QStringLiteral("id"), convId},
                        {QStringLiteral("title"), text.left(32)},
                        {QStringLiteral("updatedAt"),
                         QDateTime::currentDateTimeUtc().toString(Qt::ISODate)},
                        {QStringLiteral("pinned"), false},
                        {QStringLiteral("folder"), QString{}}});
        conversations_ = cachedConversations_;
        emit conversationsChanged();
        activeConversationId_ = convId;
        emit activeConversationIdChanged();
        messages_.clear();
    }
    messages_.append(QVariantMap{{QStringLiteral("role"), QStringLiteral("user")},
                                 {QStringLiteral("text"), text}});
    emit messagesChanged();
    pendingMessages_[convId].append(QVariantMap{{QStringLiteral("text"), text}});
    cachedMessages_.insert(convId, messages_);
    saveCache();
    setComposerText(QString{});
    setStatus(QStringLiteral("Offline — saved on phone, will send when your PC is back"));
}

void CompanionClient::flushPending() {
    if (!connected_ || flushingPending_ || voiceLoopActive_) {
        return;
    }
    QString convId;
    for (auto it = pendingMessages_.begin(); it != pendingMessages_.end(); ++it) {
        if (!it.value().isEmpty()) {
            convId = it.key();
            break;
        }
    }
    if (convId.isEmpty()) {
        return;
    }
    if (convId.startsWith(QStringLiteral("local-"))) {
        QString title = QStringLiteral("New Chat");
        for (const auto& entry : cachedConversations_) {
            if (entry.toMap().value(QStringLiteral("id")).toString() == convId) {
                title = entry.toMap().value(QStringLiteral("title")).toString();
                break;
            }
        }
        const QJsonObject body{{QStringLiteral("title"), title}};
        QNetworkRequest req = authedRequest(apiUrl(QStringLiteral("/api/conversations")));
        req.setTransferTimeout(20000);
        QNetworkReply* reply = nam_.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
        connect(reply, &QNetworkReply::finished, this, [this, reply, convId]() {
            const QByteArray data = reply->readAll();
            const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            reply->deleteLater();
            QJsonParseError err;
            const auto doc = QJsonDocument::fromJson(data, &err);
            const QString realId =
                (err.error == QJsonParseError::NoError && doc.isObject())
                    ? doc.object().value(QStringLiteral("id")).toString()
                    : QString{};
            if (code != 200 || realId.isEmpty()) {
                setStatus(QStringLiteral("Offline queue: could not create conversation yet"));
                return;
            }
            pendingMessages_.insert(realId, pendingMessages_.take(convId));
            if (cachedMessages_.contains(convId)) {
                cachedMessages_.insert(realId, cachedMessages_.take(convId));
            }
            for (auto& entry : cachedConversations_) {
                auto map = entry.toMap();
                if (map.value(QStringLiteral("id")).toString() == convId) {
                    map.insert(QStringLiteral("id"), realId);
                    entry = map;
                }
            }
            for (auto& entry : conversations_) {
                auto map = entry.toMap();
                if (map.value(QStringLiteral("id")).toString() == convId) {
                    map.insert(QStringLiteral("id"), realId);
                    entry = map;
                }
            }
            if (activeConversationId_ == convId) {
                activeConversationId_ = realId;
                emit activeConversationIdChanged();
            }
            saveCache();
            emit conversationsChanged();
            sendNextPending(realId);
        });
        return;
    }
    sendNextPending(convId);
}

void CompanionClient::sendNextPending(const QString& convId) {
    auto queue = pendingMessages_.value(convId);
    if (queue.isEmpty() || !connected_) {
        flushingPending_ = false;
        return;
    }
    flushingPending_ = true;
    const QString text = queue.first().toMap().value(QStringLiteral("text")).toString();
    queue.removeFirst();
    pendingMessages_.insert(convId, queue);
    saveCache();

    if (activeConversationId_ != convId) {
        activeConversationId_ = convId;
        emit activeConversationIdChanged();
    }
    if (cachedMessages_.contains(convId)) {
        messages_ = cachedMessages_.value(convId);
        emit messagesChanged();
    }
    sendChatRequest(text, false, [this, convId, text](bool ok, const QString&) {
        flushingPending_ = false;
        if (!ok) {
            pendingMessages_[convId].prepend(QVariantMap{{QStringLiteral("text"), text}});
            saveCache();
            setStatus(QStringLiteral("Offline again — message kept queued"));
            return;
        }
        flushPending();
    });
}

int CompanionClient::readBatteryLevel(bool* chargingOut) {
    if (chargingOut != nullptr) {
        *chargingOut = false;
    }
#if defined(Q_OS_ANDROID)
    // BatteryManager via JNI: capacity property (4) + sticky BATTERY_CHANGED
    // intent for charging state (status 2=charging, 5=full).
    const QJniObject ctx = QNativeInterface::QAndroidApplication::context();
    if (!ctx.isValid()) {
        return -1;
    }
    int level = -1;
    const QJniObject bm = ctx.callObjectMethod(
        "getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;",
        QJniObject::fromString(QStringLiteral("batterymanager")).object());
    if (bm.isValid()) {
        level = bm.callMethod<jint>("getIntProperty", "(I)I", 4);
    }
    const QJniObject filter("android/content/IntentFilter", "(Ljava/lang/String;)V",
                            QJniObject::fromString(QStringLiteral("android.intent.action.BATTERY_CHANGED")).object());
    const QJniObject intent = ctx.callObjectMethod(
        "registerReceiver",
        "(Landroid/content/BroadcastReceiver;Landroid/content/IntentFilter;)Landroid/content/Intent;",
        static_cast<jobject>(nullptr), filter.object());
    if (intent.isValid() && chargingOut != nullptr) {
        const jint status = intent.callMethod<jint>(
            "getIntExtra", "(Ljava/lang/String;I)I",
            QJniObject::fromString(QStringLiteral("status")).object(), -1);
        *chargingOut = (status == 2 || status == 5);
    }
    if (level < 0 || level > 100) {
        level = -1;
    }
    return level;
#else
    Q_UNUSED(chargingOut);
    return -1;
#endif
}

void CompanionClient::reportPhoneStatus() {
    if (!connected_) {
        return;
    }
    bool charging = false;
    const int level = readBatteryLevel(&charging);
    const QString text = level >= 0
        ? QStringLiteral("%1% • %2").arg(level).arg(charging ? QStringLiteral("charging")
                                                            : QStringLiteral("not charging"))
        : QStringLiteral("unknown");
    if (text != phoneBatteryText_) {
        phoneBatteryText_ = text;
        emit phoneBatteryTextChanged();
    }
    const QJsonObject body{{QStringLiteral("battery"), level},
                           {QStringLiteral("charging"), charging},
                           {QStringLiteral("model"), QSysInfo::prettyProductName()}};
    QNetworkRequest req = authedRequest(apiUrl(QStringLiteral("/api/phone-status")));
    req.setTransferTimeout(15000);
    QNetworkReply* reply = nam_.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        fetchStatus();
    });
}

void CompanionClient::refreshStatus() {
    reportPhoneStatus();
}

void CompanionClient::fetchStatus() {
    if (!connected_) {
        return;
    }
    QNetworkRequest req = authedRequest(apiUrl(QStringLiteral("/api/status")));
    req.setTransferTimeout(15000);
    QNetworkReply* reply = nam_.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        const QByteArray body = reply->readAll();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        reply->deleteLater();
        if (code != 200) {
            return;  // keep last known status; header dot shows connectivity
        }
        QJsonParseError err;
        const auto doc = QJsonDocument::fromJson(body, &err);
        if (err.error != QJsonParseError::NoError || !doc.isObject()) {
            return;
        }
        statusData_ = doc.object().toVariantMap();
        emit statusDataChanged();
        const bool standby = statusData_.value(QStringLiteral("standby"), false).toBool();
        if (standby != standbyEnabled_) {
            standbyEnabled_ = standby;
            emit standbyEnabledChanged();
        }
    });
}

void CompanionClient::setStandby(bool enabled) {
    if (!connected_) {
        setStatus(QStringLiteral("Connect to your PC first"));
        return;
    }
    const QJsonObject body{{QStringLiteral("enabled"), enabled}};
    QNetworkRequest req = authedRequest(apiUrl(QStringLiteral("/api/standby")));
    req.setTransferTimeout(15000);
    QNetworkReply* reply = nam_.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, enabled]() {
        const QByteArray data = reply->readAll();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        reply->deleteLater();
        QJsonParseError err;
        const auto doc = QJsonDocument::fromJson(data, &err);
        if (code != 200 || err.error != QJsonParseError::NoError) {
            fail(QStringLiteral("Standby toggle failed (HTTP %1)").arg(code));
            refreshStatus();  // re-sync the switch with the PC truth
            return;
        }
        const bool standby = doc.object().value(QStringLiteral("standby")).toBool(enabled);
        if (standby != standbyEnabled_) {
            standbyEnabled_ = standby;
            emit standbyEnabledChanged();
        }
        setStatus(standby ? QStringLiteral("🎧 Voice standby on — say \"Hey Codebeat\" near the PC")
                          : QStringLiteral("Voice standby off"));
    });
}

void CompanionClient::speakText(const QString& text) {
#if defined(CODEBEAT_HAS_MULTIMEDIA)
    const QString clean = text.trimmed().left(800);
    if (clean.isEmpty() || !connected_) {
        return;
    }
    const QJsonObject body{{QStringLiteral("text"), clean}};
    QNetworkRequest req = authedRequest(apiUrl(QStringLiteral("/api/tts")));
    req.setTransferTimeout(60000);
    QNetworkReply* reply = nam_.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        const QByteArray data = reply->readAll();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QString contentType =
            reply->header(QNetworkRequest::ContentTypeHeader).toString();
        reply->deleteLater();
        if (code != 200 || data.isEmpty() || !contentType.contains(QStringLiteral("audio"))) {
            setStatus(QStringLiteral("Speech output unavailable right now"));
            return;
        }
        const QString path = QStandardPaths::writableLocation(QStandardPaths::TempLocation) +
                             QStringLiteral("/codebeat_tts_reply.wav");
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly) || f.write(data) < 0) {
            setStatus(QStringLiteral("Could not save speech audio"));
            return;
        }
        f.close();
        player_->stop();
        player_->setSource(QUrl::fromLocalFile(path));
        setStatus(QStringLiteral("🔊 Speaking…"));
        player_->play();
    });
#else
    setStatus(QStringLiteral("Speech output is not available in this build"));
#endif
}

void CompanionClient::pushClipboard() {
    if (!connected_) {
        setStatus(QStringLiteral("Connect to your PC first"));
        return;
    }
    const QString text = QGuiApplication::clipboard()->text().trimmed();
    if (text.isEmpty()) {
        setStatus(QStringLiteral("Clipboard is empty — copy something first"));
        return;
    }
    const QJsonObject body{{QStringLiteral("text"), text}};
    QNetworkRequest req = authedRequest(apiUrl(QStringLiteral("/api/clipboard")));
    req.setTransferTimeout(15000);
    QNetworkReply* reply = nam_.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        reply->deleteLater();
        if (code == 200) {
            setStatus(QStringLiteral("✓ Clipboard sent to PC"));
        } else {
            fail(QStringLiteral("Clipboard sync failed (HTTP %1)").arg(code));
        }
    });
}

void CompanionClient::pullClipboard() {
    if (!connected_) {
        setStatus(QStringLiteral("Connect to your PC first"));
        return;
    }
    QNetworkRequest req = authedRequest(apiUrl(QStringLiteral("/api/clipboard")));
    req.setTransferTimeout(15000);
    QNetworkReply* reply = nam_.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        const QByteArray data = reply->readAll();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        reply->deleteLater();
        QJsonParseError err;
        const auto doc = QJsonDocument::fromJson(data, &err);
        const QString text = (err.error == QJsonParseError::NoError && doc.isObject())
                                 ? doc.object().value(QStringLiteral("text")).toString()
                                 : QString{};
        if (code != 200 || text.isEmpty()) {
            setStatus(QStringLiteral("PC clipboard is empty"));
            return;
        }
        QGuiApplication::clipboard()->setText(text);
        setStatus(QStringLiteral("✓ Copied from PC (%1 chars)").arg(text.size()));
    });
}

void CompanionClient::lockPc() {
    if (!connected_) {
        setStatus(QStringLiteral("Connect to your PC first"));
        return;
    }
    const QJsonObject body{{QStringLiteral("action"), QStringLiteral("lock")}};
    QNetworkRequest req = authedRequest(apiUrl(QStringLiteral("/api/power")));
    req.setTransferTimeout(15000);
    QNetworkReply* reply = nam_.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        reply->deleteLater();
        setStatus(code == 200 ? QStringLiteral("🔒 Locking PC…")
                              : QStringLiteral("Lock failed (HTTP %1)").arg(code));
    });
}

void CompanionClient::mediaAction(const QString& action) {
    if (!connected_) {
        return;
    }
    const QJsonObject body{{QStringLiteral("action"), action}};
    QNetworkRequest req = authedRequest(apiUrl(QStringLiteral("/api/media")));
    req.setTransferTimeout(15000);
    QNetworkReply* reply = nam_.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [reply]() { reply->deleteLater(); });
}

void CompanionClient::pollCommands() {
    if (!connected_ || ringing_) {
        return;
    }
    QNetworkRequest req = authedRequest(apiUrl(QStringLiteral("/api/phone-commands")));
    req.setTransferTimeout(10000);
    QNetworkReply* reply = nam_.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        const QByteArray data = reply->readAll();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        reply->deleteLater();
        if (code != 200) {
            return;
        }
        QJsonParseError err;
        const auto doc = QJsonDocument::fromJson(data, &err);
        if (err.error != QJsonParseError::NoError || !doc.isObject()) {
            return;
        }
        for (const auto& cmd : doc.object().value(QStringLiteral("commands")).toArray()) {
            if (cmd.toString() == QStringLiteral("ring")) {
                startRing();
                break;
            }
        }
    });
}

void CompanionClient::startRing() {
    if (ringing_) {
        return;
    }
    ringing_ = true;
    emit ringingChanged();
#if defined(CODEBEAT_HAS_MULTIMEDIA)
    const QString path = QStandardPaths::writableLocation(QStandardPaths::TempLocation) +
                         QStringLiteral("/codebeat_ring.wav");
    QFile f(path);
    if (f.open(QIODevice::WriteOnly)) {
        f.write(makeRingToneWav());
        f.close();
        player_->setLoops(QMediaPlayer::Infinite);
        player_->setSource(QUrl::fromLocalFile(path));
        player_->play();
    }
#endif
}

void CompanionClient::stopRing() {
#if defined(CODEBEAT_HAS_MULTIMEDIA)
    player_->stop();
#endif
    if (ringing_) {
        ringing_ = false;
        emit ringingChanged();
    }
    setStatus(QStringLiteral("Ring stopped"));
}

void CompanionClient::ringPhone() {
    if (!connected_) {
        setStatus(QStringLiteral("Connect to your PC first"));
        return;
    }
    const QJsonObject body{{QStringLiteral("action"), QStringLiteral("ring")}};
    QNetworkRequest req = authedRequest(apiUrl(QStringLiteral("/api/ring")));
    req.setTransferTimeout(15000);
    QNetworkReply* reply = nam_.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        reply->deleteLater();
        setStatus(code == 200 ? QStringLiteral("🔔 Ring queued — this phone rings within ~15s")
                              : QStringLiteral("Ring failed (HTTP %1)").arg(code));
    });
}

void CompanionClient::sendFile(const QString& localPath) {
    if (!connected_) {
        setStatus(QStringLiteral("Connect to your PC first"));
        return;
    }
    QFile f(localPath);
    if (!f.open(QIODevice::ReadOnly)) {
        setStatus(QStringLiteral("Could not open file (permission?)"));
        return;
    }
    const QByteArray bytes = f.readAll();
    f.close();
    if (bytes.isEmpty()) {
        setStatus(QStringLiteral("File is empty"));
        return;
    }
    QNetworkRequest req = authedRequest(apiUrl(QStringLiteral("/api/files")));
    req.setRawHeader("X-Codebeat-Filename",
                     QFileInfo(localPath).fileName().toUtf8().toPercentEncoding());
    req.setTransferTimeout(180000);
    setStatus(QStringLiteral("Sending %1 (%2 KB) to PC…")
                  .arg(QFileInfo(localPath).fileName())
                  .arg(bytes.size() / 1024));
    QNetworkReply* reply = nam_.post(req, bytes);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        const QByteArray data = reply->readAll();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        reply->deleteLater();
        QJsonParseError err;
        const auto doc = QJsonDocument::fromJson(data, &err);
        const bool ok = code == 200 && err.error == QJsonParseError::NoError &&
                        doc.object().value(QStringLiteral("ok")).toBool(false);
        setStatus(ok ? QStringLiteral("✓ File received by PC")
                     : QStringLiteral("File send failed (HTTP %1)").arg(code));
    });
}

void CompanionClient::sendLatestPhoto() {
    const QString root = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    if (root.isEmpty()) {
        setStatus(QStringLiteral("No Pictures folder accessible on this device"));
        return;
    }
    const QStringList exts{QStringLiteral("*.jpg"), QStringLiteral("*.jpeg"),
                           QStringLiteral("*.png"), QStringLiteral("*.webp")};
    QDateTime newest;
    QString newestPath;
    QDirIterator it(root, exts, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QFileInfo info(it.next());
        if (info.lastModified() > newest) {
            newest = info.lastModified();
            newestPath = info.absoluteFilePath();
        }
    }
    if (newestPath.isEmpty()) {
        setStatus(QStringLiteral("No photos found in Pictures (permission may be denied)"));
        return;
    }
    sendFile(newestPath);
}

void CompanionClient::smartHome(const QString& domain, const QString& entity, const QString& action) {
    if (!connected_) {
        setStatus(QStringLiteral("Connect to your PC first"));
        return;
    }
    const QJsonObject body{{QStringLiteral("domain"), domain},
                           {QStringLiteral("entity"), entity},
                           {QStringLiteral("action"), action}};
    QNetworkRequest req = authedRequest(apiUrl(QStringLiteral("/api/ha")));
    req.setTransferTimeout(15000);
    QNetworkReply* reply = nam_.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, action]() {
        const QByteArray data = reply->readAll();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        reply->deleteLater();
        QJsonParseError err;
        const auto doc = QJsonDocument::fromJson(data, &err);
        const bool configured = err.error == QJsonParseError::NoError &&
                                doc.object().value(QStringLiteral("configured")).toBool(false);
        if (code != 200) {
            setStatus(QStringLiteral("Smart home failed (HTTP %1)").arg(code));
        } else if (!configured) {
            setStatus(QStringLiteral("Smart home not configured — set CODEBEAT_HA_URL on the PC"));
        } else {
            setStatus(QStringLiteral("Smart home: lights %1…").arg(action));
        }
    });
}

void CompanionClient::dismissSplash() {
    if (splashVisible_) {
        splashVisible_ = false;
        emit splashVisibleChanged();
    }
}

namespace {
QString pinHashFor(const QString& pin, const QString& salt) {
    return QString::fromUtf8(
        QCryptographicHash::hash((salt + pin).toUtf8(), QCryptographicHash::Sha256).toHex());
}
} // namespace

void CompanionClient::setPin(const QString& pin) {
    if (pin.size() < 4) {
        setStatus(QStringLiteral("PIN needs at least 4 digits"));
        return;
    }
    pinSalt_ = QUuid::createUuid().toString(QUuid::WithoutBraces);
    pinHash_ = pinHashFor(pin, pinSalt_);
    QSettings settings;
    settings.setValue(QStringLiteral("pinSalt"), pinSalt_);
    settings.setValue(QStringLiteral("pinHash"), pinHash_);
    if (!pinSet_) {
        pinSet_ = true;
        emit pinSetChanged();
    }
    setStatus(QStringLiteral("✓ PIN set — app locks on launch and when backgrounded"));
}

void CompanionClient::clearPin() {
    QSettings settings;
    settings.remove(QStringLiteral("pinSalt"));
    settings.remove(QStringLiteral("pinHash"));
    pinSalt_.clear();
    pinHash_.clear();
    if (pinSet_) {
        pinSet_ = false;
        emit pinSetChanged();
    }
    if (locked_) {
        locked_ = false;
        emit lockedChanged();
    }
    setStatus(QStringLiteral("PIN removed"));
}

bool CompanionClient::verifyPin(const QString& pin) {
    if (pinHash_.isEmpty()) {
        return true;
    }
    const bool ok = pinHashFor(pin, pinSalt_) == pinHash_;
    if (ok && locked_) {
        locked_ = false;
        emit lockedChanged();
        dismissSplash();
    }
    return ok;
}

void CompanionClient::attemptBiometric() {
#if defined(Q_OS_ANDROID)
    // Real system biometric prompt (fingerprint/face enrolled on device) via
    // the bundled org.codebeat.BiometricHelper Java class. Runs on a worker
    // thread because the helper blocks until the prompt resolves.
    QPointer<CompanionClient> self(this);
    auto future = QtConcurrent::run([self]() {
        bool ok = false;
        const QJniObject ctx = QNativeInterface::QAndroidApplication::context();
        if (ctx.isValid()) {
            ok = QJniObject::callStaticMethod<jboolean>(
                     "org/codebeat/BiometricHelper", "authenticateUser",
                     "(Landroid/content/Context;)Z", ctx.object());
            QJniEnvironment env;
            if (env->ExceptionCheck()) {
                env->ExceptionClear();
                ok = false;
            }
        }
        QMetaObject::invokeMethod(
            self.data(),
            [self, ok]() {
                if (!self) {
                    return;
                }
                if (ok) {
                    if (self->locked_) {
                        self->locked_ = false;
                        emit self->lockedChanged();
                    }
                    self->dismissSplash();
                    self->setStatus(QStringLiteral("✓ Welcome back, Sir"));
                } else {
                    self->setStatus(
                        QStringLiteral("Biometric not recognized — use your PIN"));
                }
            },
            Qt::QueuedConnection);
    });
    (void)future;
#else
    setStatus(QStringLiteral("Biometric unlock is available on Android phones"));
#endif
}

void CompanionClient::startVoiceLoop() {
    if (voiceLoopActive_) {
        return;
    }
    if (!supportsAudio()) {
        setStatus(QStringLiteral("Voice loop needs microphone support in this build"));
        return;
    }
    if (!connected_) {
        setStatus(QStringLiteral("Connect to your PC first"));
        return;
    }
    voiceLoopActive_ = true;
    emit voiceLoopActiveChanged();
    setStatus(QStringLiteral("🎙 Voice mode — speak now (no wake word needed)"));
    voiceLoopStep();
}

void CompanionClient::stopVoiceLoop() {
    voiceLoopActive_ = false;
    emit voiceLoopActiveChanged();
    voiceResultCallback_ = nullptr;
    speakNextReply_ = false;
#if defined(CODEBEAT_HAS_MULTIMEDIA)
    if (captureTimer_ != nullptr) {
        captureTimer_->stop();
    }
    if (audioSource_ != nullptr) {
        audioSource_->stop();
    }
    if (recording_) {
        recording_ = false;
        emit recordingChanged();
    }
#endif
    setStatus(QStringLiteral("Voice mode stopped"));
}

void CompanionClient::voiceLoopStep() {
    if (!voiceLoopActive_) {
        return;
    }
    voiceResultCallback_ = [this](const QString& text) {
        if (!voiceLoopActive_) {
            return;
        }
        if (text.trimmed().isEmpty()) {
            QTimer::singleShot(800, this, &CompanionClient::voiceLoopStep);
            return;
        }
        speakNextReply_ = true;
        sendMessage(text);
    };
    recordAndTranscribe();
}

void CompanionClient::refreshSystem() {
    if (!connected_) {
        return;
    }
    QNetworkRequest req = authedRequest(apiUrl(QStringLiteral("/api/system")));
    req.setTransferTimeout(15000);
    QNetworkReply* reply = nam_.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        const QByteArray body = reply->readAll();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        reply->deleteLater();
        if (code != 200) {
            return;
        }
        QJsonParseError err;
        const auto doc = QJsonDocument::fromJson(body, &err);
        if (err.error == QJsonParseError::NoError && doc.isObject()) {
            systemData_ = doc.object().toVariantMap();
            const qint64 rx = systemData_.value(QStringLiteral("netRxBytes"), qint64(-1)).toLongLong();
            const qint64 tx = systemData_.value(QStringLiteral("netTxBytes"), qint64(-1)).toLongLong();
            const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
            if (prevNetRx_ >= 0 && prevNetMs_ > 0 && nowMs > prevNetMs_ && rx >= prevNetRx_) {
                const double dt = double(nowMs - prevNetMs_) / 1000.0;
                systemData_.insert(QStringLiteral("rxPerSec"),
                                   qint64(double(rx - prevNetRx_) / dt));
                systemData_.insert(QStringLiteral("txPerSec"),
                                   qint64(double(tx - prevNetTx_) / dt));
            }
            if (rx >= 0) {
                prevNetRx_ = rx;
                prevNetTx_ = tx;
                prevNetMs_ = nowMs;
            }
            emit systemDataChanged();
        }
    });
}

void CompanionClient::refreshModels() {
    if (!connected_) {
        return;
    }
    QNetworkRequest req = authedRequest(apiUrl(QStringLiteral("/api/models")));
    req.setTransferTimeout(20000);
    QNetworkReply* reply = nam_.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        const QByteArray body = reply->readAll();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        reply->deleteLater();
        if (code != 200) {
            return;
        }
        QJsonParseError err;
        const auto doc = QJsonDocument::fromJson(body, &err);
        if (err.error != QJsonParseError::NoError || !doc.isObject()) {
            return;
        }
        const auto obj = doc.object();
        modelsList_ = obj.value(QStringLiteral("models")).toArray().toVariantList();
        routesList_ = obj.value(QStringLiteral("routes")).toArray().toVariantList();
        currentModel_ = obj.value(QStringLiteral("current")).toString();
        emit modelsChanged();
    });
}

void CompanionClient::setModel(const QString& name) {
    if (!connected_ || name.trimmed().isEmpty()) {
        return;
    }
    const QJsonObject body{{QStringLiteral("model"), name.trimmed()}};
    QNetworkRequest req = authedRequest(apiUrl(QStringLiteral("/api/model")));
    req.setTransferTimeout(15000);
    QNetworkReply* reply = nam_.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, name]() {
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        reply->deleteLater();
        if (code == 200) {
            currentModel_ = name.trimmed();
            emit modelsChanged();
            setStatus(QStringLiteral("✓ AI model: %1").arg(currentModel_));
        } else {
            fail(QStringLiteral("Model switch failed (HTTP %1)").arg(code));
        }
    });
}

void CompanionClient::runTerminalCommand(const QString& command) {
    const QString cmd = command.trimmed();
    if (cmd.isEmpty() || busyTerminal_) {
        return;
    }
    if (!connected_) {
        setStatus(QStringLiteral("Connect to your PC first"));
        return;
    }
    terminalLines_.append(QVariantMap{{QStringLiteral("kind"), QStringLiteral("cmd")},
                                      {QStringLiteral("text"), QStringLiteral("$ ") + cmd}});
    terminalSessions_.insert(terminalSession_, terminalLines_);
    busyTerminal_ = true;
    emit terminalChanged();

    const QJsonObject body{{QStringLiteral("session"), terminalSession_},
                           {QStringLiteral("command"), cmd}};
    QNetworkRequest req = authedRequest(apiUrl(QStringLiteral("/api/terminal")));
    req.setTransferTimeout(150000);
    QNetworkReply* reply = nam_.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, cmd]() {
        const QByteArray data = reply->readAll();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        reply->deleteLater();
        busyTerminal_ = false;
        QJsonParseError err;
        const auto doc = QJsonDocument::fromJson(data, &err);
        if (code != 200 || err.error != QJsonParseError::NoError || !doc.isObject()) {
            terminalLines_.append(QVariantMap{{QStringLiteral("kind"), QStringLiteral("err")},
                                               {QStringLiteral("text"),
                                                QStringLiteral("[request failed HTTP %1]").arg(code)}});
        } else {
            const auto obj = doc.object();
            const int exitCode = obj.value(QStringLiteral("exitCode")).toInt(-1);
            terminalCwd_ = obj.value(QStringLiteral("cwd")).toString();
            const QString out = obj.value(QStringLiteral("output")).toString();
            for (const auto& line : out.split(QLatin1Char('\n'))) {
                terminalLines_.append(QVariantMap{
                    {QStringLiteral("kind"), exitCode == 0 ? QStringLiteral("out")
                                                          : QStringLiteral("err")},
                    {QStringLiteral("text"), line}});
            }
            if (exitCode != 0) {
                terminalLines_.append(QVariantMap{
                    {QStringLiteral("kind"), QStringLiteral("err")},
                    {QStringLiteral("text"), QStringLiteral("[exit %1]").arg(exitCode)}});
            }
        }
        terminalSessions_.insert(terminalSession_, terminalLines_);
        emit terminalChanged();
    });
}

void CompanionClient::switchTerminalSession(const QString& session) {
    if (session.isEmpty() || session == terminalSession_) {
        return;
    }
    terminalSession_ = session;
    terminalLines_ = terminalSessions_.value(session);
    terminalCwd_.clear();
    emit terminalChanged();
}

void CompanionClient::clearTerminal() {
    terminalSessions_.remove(terminalSession_);
    terminalLines_.clear();
    emit terminalChanged();
}

void CompanionClient::listFiles() {
    if (!connected_) {
        return;
    }
    const QJsonObject body{{QStringLiteral("root"), browseRoot_},
                           {QStringLiteral("path"), browsePath_}};
    QNetworkRequest req = authedRequest(apiUrl(QStringLiteral("/api/files/list")));
    req.setTransferTimeout(20000);
    QNetworkReply* reply = nam_.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        const QByteArray data = reply->readAll();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        reply->deleteLater();
        QJsonParseError err;
        const auto doc = QJsonDocument::fromJson(data, &err);
        if (code != 200 || err.error != QJsonParseError::NoError || !doc.isObject()) {
            fileEntries_.clear();
            emit filesChanged();
            return;
        }
        const auto obj = doc.object();
        fileEntries_ = obj.value(QStringLiteral("entries")).toArray().toVariantList();
        browsePath_ = obj.value(QStringLiteral("path")).toString();
        browseRoot_ = obj.value(QStringLiteral("root")).toString();
        if (browseRoot_.isEmpty()) {
            browseRoot_ = QStringLiteral("shared");
        }
        emit filesChanged();
    });
}

void CompanionClient::openDir(const QString& name) {
    browsePath_ = browsePath_.isEmpty() ? name : browsePath_ + QLatin1Char('/') + name;
    listFiles();
}

void CompanionClient::goUpDir() {
    if (browsePath_.isEmpty()) {
        browseRoot_ = browseRoot_ == QStringLiteral("shared") ? QStringLiteral("project")
                                                              : QStringLiteral("shared");
    } else {
        const int idx = browsePath_.lastIndexOf(QLatin1Char('/'));
        browsePath_ = idx > 0 ? browsePath_.left(idx) : QString{};
    }
    listFiles();
}

void CompanionClient::downloadFile(const QString& name) {
    if (!connected_) {
        setStatus(QStringLiteral("Connect to your PC first"));
        return;
    }
    const QJsonObject body{{QStringLiteral("name"), name},
                           {QStringLiteral("path"), browseRoot_ + QLatin1Char(':') + browsePath_}};
    QNetworkRequest req = authedRequest(apiUrl(QStringLiteral("/api/files/get")));
    req.setTransferTimeout(120000);
    setStatus(QStringLiteral("Downloading %1…").arg(name));
    QNetworkReply* reply = nam_.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, name]() {
        const QByteArray data = reply->readAll();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        reply->deleteLater();
        if (code != 200 || data.isEmpty()) {
            setStatus(QStringLiteral("Download failed (HTTP %1)").arg(code));
            return;
        }
        const QString ext = QFileInfo(name).suffix().toLower();
        static const QStringList textExts = {
            QStringLiteral("txt"), QStringLiteral("md"),  QStringLiteral("cpp"),
            QStringLiteral("hpp"), QStringLiteral("h"),   QStringLiteral("py"),
            QStringLiteral("json"), QStringLiteral("log"), QStringLiteral("sh"),
            QStringLiteral("yml"), QStringLiteral("yaml"), QStringLiteral("csv"),
            QStringLiteral("js"),  QStringLiteral("java"), QStringLiteral("rs"),
            QStringLiteral("cmake"), QStringLiteral("ts")};
        if (textExts.contains(ext) && data.size() < 200000) {
            fileViewerText_ = QString::fromUtf8(data);
            fileViewerTitle_ = name;
            emit fileViewerChanged();
            emit fileReady();
            return;
        }
        const QString path = QStandardPaths::writableLocation(QStandardPaths::TempLocation) +
                             QLatin1Char('/') + QFileInfo(name).fileName();
        QFile f(path);
        if (f.open(QIODevice::WriteOnly)) {
            f.write(data);
            f.close();
        }
        setStatus(QStringLiteral("✓ Downloaded %1 (%2 KB) to phone cache")
                      .arg(name)
                      .arg(data.size() / 1024));
    });
}

void CompanionClient::copyText(const QString& text) {
    if (!text.isEmpty()) {
        QGuiApplication::clipboard()->setText(text);
        setStatus(QStringLiteral("✓ Copied to clipboard"));
    }
}

void CompanionClient::setBrowseRoot(const QString& root) {
    if (root != QStringLiteral("shared") && root != QStringLiteral("project")) {
        return;
    }
    browseRoot_ = root;
    browsePath_.clear();
    emit filesChanged();
    listFiles();
}

void CompanionClient::signOut() {
    setToken(QString{});
    setConnected(false);
    conversations_.clear();
    messages_.clear();
    activeConversationId_.clear();
    emit conversationsChanged();
    emit messagesChanged();
    emit activeConversationIdChanged();
    setStatus(QStringLiteral("Signed out — pair again with the PC token"));
}

void CompanionClient::recordAndTranscribe() {
#if defined(CODEBEAT_HAS_MULTIMEDIA)
    // Manual toggle (chat mic): tap again while recording to finish,
    // transcribe into the composer, and let the user press Send.
    if (recording_ && !voiceResultCallback_) {
        finishCapture();
        return;
    }
    if (busy_) {
        return;
    }
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
    // Qt 6.10 permission API: value-type QMicrophonePermission requested
    // through QCoreApplication::requestPermission.
    const QPermission permission(QMicrophonePermission{});
    if (qApp->checkPermission(permission) != Qt::PermissionStatus::Granted) {
        setStatus(QStringLiteral("Requesting microphone permission…"));
        qApp->requestPermission(permission, this, [this](const QPermission& result) {
            if (result.status() == Qt::PermissionStatus::Granted) {
                beginRecording();
            } else {
                setStatus(QStringLiteral("Microphone permission denied"));
            }
        });
        return;
    }
#endif
    beginRecording();
#else
    setStatus(QStringLiteral("Audio recording is not available in this build"));
#endif
}

void CompanionClient::beginRecording() {
#if defined(CODEBEAT_HAS_MULTIMEDIA)
    if (busy_) {
        return;
    }
    if (audioSource_ == nullptr) {
        QAudioFormat fmt;
        fmt.setSampleRate(16000);
        fmt.setChannelCount(1);
        fmt.setSampleFormat(QAudioFormat::Int16);
        audioSource_ = new QAudioSource(QMediaDevices::defaultAudioInput(), fmt, this);
    }
    recordBuffer_->close();
    recordBuffer_->setData(QByteArray{});
    recordBuffer_->open(QIODevice::WriteOnly);
    recordBytes_.clear();
    recordPos_ = 0;
    captureElapsedMs_ = 0;
    silenceTicks_ = 0;
    hadSpeech_ = false;
    voiceLevel_ = 0.0;
    emit voiceLevelChanged();
    setBusy(true);
    setStatus(QStringLiteral("🎙 Listening… speak now"));
    audioSource_->start(recordBuffer_);
    recording_ = true;
    emit recordingChanged();
    captureTimer_->start();
#else
    setStatus(QStringLiteral("Audio recording is not available in this build"));
#endif
}

void CompanionClient::captureTick() {
#if defined(CODEBEAT_HAS_MULTIMEDIA)
    if (!recording_) {
        return;
    }
    const QByteArray all = recordBuffer_->data();
    if (all.size() > recordPos_) {
        const QByteArray chunk = all.mid(recordPos_);
        recordPos_ = all.size();
        recordBytes_ += chunk;
        double sumSq = 0.0;
        int samples = 0;
        if (audioSource_ != nullptr &&
            audioSource_->format().sampleFormat() == QAudioFormat::Float) {
            const float* samplesPtr = reinterpret_cast<const float*>(chunk.constData());
            const int n = chunk.size() / int(sizeof(float));
            for (int i = 0; i < n; ++i) {
                const double v = double(samplesPtr[i]);
                sumSq += v * v;
                ++samples;
            }
        } else {
            const qint16* samplesPtr = reinterpret_cast<const qint16*>(chunk.constData());
            const int n = chunk.size() / int(sizeof(qint16));
            for (int i = 0; i < n; ++i) {
                const double v = double(samplesPtr[i]) / 32768.0;
                sumSq += v * v;
                ++samples;
            }
        }
        const double rms = samples > 0 ? std::sqrt(sumSq / samples) : 0.0;
        const double level = qMin(1.0, rms * 6.0);
        if (std::abs(level - voiceLevel_) > 0.03) {
            voiceLevel_ = level;
            emit voiceLevelChanged();
        }
        if (rms > 0.02) {
            hadSpeech_ = true;
            silenceTicks_ = 0;
        } else if (hadSpeech_) {
            ++silenceTicks_;
        }
    }
    captureElapsedMs_ += 100;
    // Voice loop segments auto-end (6s cap / silence); manual chat recording
    // runs until the user taps stop again (60s safety cap).
    const int capMs = voiceResultCallback_ ? 6000 : 60000;
    if (captureElapsedMs_ >= capMs ||
        (voiceResultCallback_ && hadSpeech_ && silenceTicks_ >= 8)) {
        finishCapture();
    }
#endif
}

void CompanionClient::finishCapture() {
#if defined(CODEBEAT_HAS_MULTIMEDIA)
    if (captureTimer_ != nullptr) {
        captureTimer_->stop();
    }
    if (audioSource_ != nullptr) {
        audioSource_->stop();
    }
    if (recording_) {
        recording_ = false;
        emit recordingChanged();
    }
    if (voiceLevel_ != 0.0) {
        voiceLevel_ = 0.0;
        emit voiceLevelChanged();
    }
    const QAudioFormat fmt = audioSource_ != nullptr ? audioSource_->format() : QAudioFormat{};
    const int channels = qMax(1, fmt.channelCount());
    const int rate = fmt.sampleRate() > 0 ? fmt.sampleRate() : 16000;
    QByteArray pcm;
    if (fmt.sampleFormat() == QAudioFormat::Float) {
        const float* samplesPtr = reinterpret_cast<const float*>(recordBytes_.constData());
        const int n = recordBytes_.size() / int(sizeof(float));
        pcm.resize(n * 2);
        qint16* outPtr = reinterpret_cast<qint16*>(pcm.data());
        for (int i = 0; i < n; ++i) {
            outPtr[i] = qint16(qBound(-1.0f, samplesPtr[i], 1.0f) * 32767.0f);
        }
    } else {
        pcm = recordBytes_;
    }
    auto dispatchEmpty = [this]() {
        if (voiceResultCallback_) {
            auto cb = voiceResultCallback_;
            voiceResultCallback_ = nullptr;
            cb(QString{});
        }
    };
    if (pcm.isEmpty()) {
        fail(QStringLiteral("Recording failed — no audio captured (check microphone permission)"));
        dispatchEmpty();
        return;
    }
    QByteArray wav;
    wav.resize(44);
    auto put32 = [&wav](int off, quint32 v) {
        wav[off] = char(v & 0xff);
        wav[off + 1] = char((v >> 8) & 0xff);
        wav[off + 2] = char((v >> 16) & 0xff);
        wav[off + 3] = char((v >> 24) & 0xff);
    };
    auto put16 = [&wav](int off, quint16 v) {
        wav[off] = char(v & 0xff);
        wav[off + 1] = char((v >> 8) & 0xff);
    };
    std::memcpy(wav.data(), "RIFF", 4);
    put32(4, quint32(36 + pcm.size()));
    std::memcpy(wav.data() + 8, "WAVEfmt ", 8);
    put32(16, 16);
    put16(20, 1);
    put16(22, quint16(channels));
    put32(24, quint32(rate));
    put32(28, quint32(rate * channels * 2));
    put16(32, quint16(channels * 2));
    put16(34, 16);
    std::memcpy(wav.data() + 36, "data", 4);
    put32(40, quint32(pcm.size()));
    wav += pcm;

    QNetworkRequest req = authedRequest(apiUrl(QStringLiteral("/api/stt")));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("audio/wav"));
    req.setTransferTimeout(120000);
    QNetworkReply* reply = nam_.post(req, wav);
    connect(reply, &QNetworkReply::finished, this, [this, reply, dispatchEmpty]() {
        const QByteArray data = reply->readAll();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        reply->deleteLater();
        setBusy(false);
        QJsonParseError err;
        const auto doc = QJsonDocument::fromJson(data, &err);
        const QString text = doc.object().value(QStringLiteral("text")).toString().trimmed();
        if (code != 200 || text.isEmpty()) {
            if (voiceResultCallback_) {
                dispatchEmpty();
            } else {
                fail(QStringLiteral("Transcription failed (HTTP %1)").arg(code));
            }
            return;
        }
        if (voiceResultCallback_) {
            auto cb = voiceResultCallback_;
            voiceResultCallback_ = nullptr;
            cb(text);
        } else {
            setComposerText(text);
            setStatus(QStringLiteral("✓ Heard you — review, then tap Send"));
        }
    });
#else
    setStatus(QStringLiteral("Audio recording is not available in this build"));
#endif
}

