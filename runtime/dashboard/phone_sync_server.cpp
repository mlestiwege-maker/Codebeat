#include "runtime/dashboard/phone_sync_server.hpp"

#include <QJsonArray>
#include <QPointer>
#include <QJsonDocument>
#include <QTcpServer>
#include <QTcpSocket>

PhoneSyncServer::PhoneSyncServer(QObject* parent) : QObject(parent) {
    server_ = new QTcpServer(this);
    connect(server_, &QTcpServer::newConnection, this, &PhoneSyncServer::onNewConnection);
}

void PhoneSyncServer::setHandlers(JsonHandler json, ChatHandler chat, SttHandler stt, BinaryHandler tts,
                                  FileHandler file, DownloadHandler download, TerminalHandler terminal) {
    jsonHandler_ = std::move(json);
    chatHandler_ = std::move(chat);
    sttHandler_ = std::move(stt);
    ttsHandler_ = std::move(tts);
    fileHandler_ = std::move(file);
    downloadHandler_ = std::move(download);
    terminalHandler_ = std::move(terminal);
}

bool PhoneSyncServer::listen(quint16 port) {
    return server_->listen(QHostAddress::AnyIPv4, port);
}

void PhoneSyncServer::stop() {
    server_->close();
    for (auto* sock : buffers_.keys()) {
        sock->disconnectFromHost();
    }
    buffers_.clear();
}

bool PhoneSyncServer::isListening() const {
    return server_->isListening();
}

quint16 PhoneSyncServer::port() const {
    return server_->isListening() ? server_->serverPort() : 0;
}

void PhoneSyncServer::onNewConnection() {
    while (server_->hasPendingConnections()) {
        auto* socket = server_->nextPendingConnection();
        buffers_[socket] = QByteArray();
        connect(socket, &QTcpSocket::readyRead, this, [this, socket]() { onSocketReadyRead(socket); });
        connect(socket, &QTcpSocket::disconnected, this, [this, socket]() { onSocketDisconnected(socket); });
    }
}

void PhoneSyncServer::onSocketDisconnected(QTcpSocket* socket) {
    buffers_.remove(socket);
    socket->deleteLater();
}

bool PhoneSyncServer::authorized(const QString& path, const QHash<QString, QString>& headers) const {
    if (path == QStringLiteral("/api/ping")) {
        return true;  // unauthenticated discovery only; reveals nothing
    }
    if (token_.isEmpty()) {
        return false;
    }
    const QString given = headers.value(QStringLiteral("x-codebeat-token"));
    return given == token_;
}

void PhoneSyncServer::respondJson(QTcpSocket* socket, int status, const QJsonObject& obj) {
    respondRaw(socket, status, QStringLiteral("application/json"),
               QJsonDocument(obj).toJson(QJsonDocument::Compact));
}

void PhoneSyncServer::respondRaw(QTcpSocket* socket, int status, const QString& contentType,
                                 const QByteArray& body) {
    if (socket == nullptr) {
        return;
    }
    const QString reason = status == 200 ? QStringLiteral("OK")
        : status == 400 ? QStringLiteral("Bad Request")
        : status == 401 ? QStringLiteral("Unauthorized")
        : status == 404 ? QStringLiteral("Not Found")
        : status == 405 ? QStringLiteral("Method Not Allowed")
        : status == 500 ? QStringLiteral("Internal Server Error")
                        : QStringLiteral("Error");
    const QString head =
        QStringLiteral("HTTP/1.1 %1 %2\r\nContent-Type: %3\r\nContent-Length: %4\r\nConnection: close\r\n\r\n")
            .arg(status)
            .arg(reason)
            .arg(contentType)
            .arg(body.size());
    if (socket->state() == QAbstractSocket::ConnectedState) {
        socket->write(head.toLatin1());
        socket->write(body);
        socket->flush();
        socket->disconnectFromHost();
    }
}

void PhoneSyncServer::onSocketReadyRead(QTcpSocket* socket) {
    QByteArray& buf = buffers_[socket];
    buf += socket->readAll();

    const int headerEnd = buf.indexOf("\r\n\r\n");
    if (headerEnd < 0) {
        return;  // headers incomplete
    }
    const QString headerText = QString::fromLatin1(buf.left(headerEnd));
    const QStringList lines = headerText.split(QStringLiteral("\r\n"));
    if (lines.isEmpty()) {
        respondJson(socket, 400, {{QStringLiteral("error"), QStringLiteral("bad request")}});
        return;
    }
    const QStringList requestLine = lines.at(0).split(QLatin1Char(' '));
    if (requestLine.size() < 2) {
        respondJson(socket, 400, {{QStringLiteral("error"), QStringLiteral("bad request line")}});
        return;
    }
    const QString method = requestLine.at(0);
    QString path = requestLine.at(1);
    const int qMark = path.indexOf(QLatin1Char('?'));
    if (qMark > 0) {
        path = path.left(qMark);
    }

    QHash<QString, QString> headers;
    qint64 contentLength = 0;
    for (int i = 1; i < lines.size(); ++i) {
        const int colon = lines.at(i).indexOf(QLatin1Char(':'));
        if (colon > 0) {
            const QString key = lines.at(i).left(colon).trimmed().toLower();
            const QString value = lines.at(i).mid(colon + 1).trimmed();
            headers[key] = value;
            if (key == QStringLiteral("content-length")) {
                contentLength = value.toLongLong();
            }
        }
    }

    const QByteArray body = buf.mid(headerEnd + 4);
    if (body.size() < contentLength) {
        return;  // body incomplete; wait for more
    }
    routeRequest(socket, method, path, headers, body.left(static_cast<qsizetype>(contentLength)));
}

void PhoneSyncServer::routeRequest(QTcpSocket* socket, const QString& method, const QString& path,
                                   const QHash<QString, QString>& headers, const QByteArray& body) {
    if (!authorized(path, headers)) {
        respondJson(socket, 401, {{QStringLiteral("error"), QStringLiteral("unauthorized")}});
        return;
    }

    if (method == QStringLiteral("GET") && path == QStringLiteral("/api/ping")) {
        respondJson(socket, 200,
                    {{QStringLiteral("app"), QStringLiteral("Codebeat")},
                     {QStringLiteral("version"), 1},
                     {QStringLiteral("listening"), true}});
        return;
    }

    if (method == QStringLiteral("POST") && path == QStringLiteral("/api/chat")) {
        QJsonParseError err;
        const auto doc = QJsonDocument::fromJson(body, &err);
        if (err.error != QJsonParseError::NoError || !doc.isObject() || !chatHandler_) {
            respondJson(socket, 400, {{QStringLiteral("error"), QStringLiteral("bad chat request")}});
            return;
        }
        const auto obj = doc.object();
        const QString text = obj.value(QStringLiteral("text")).toString();
        if (text.trimmed().isEmpty()) {
            respondJson(socket, 400, {{QStringLiteral("error"), QStringLiteral("empty text")}});
            return;
        }
        const QString convId = obj.value(QStringLiteral("conversationId")).toString();
        QPointer<QTcpSocket> guard(socket);
        chatHandler_(convId, text, [this, guard](const QJsonObject& reply) {
            if (guard != nullptr) {
                respondJson(guard.data(), 200, reply);
            }
        });
        return;
    }

    if (method == QStringLiteral("POST") && path == QStringLiteral("/api/stt")) {
        if (body.isEmpty() || !sttHandler_) {
            respondJson(socket, 400, {{QStringLiteral("error"), QStringLiteral("empty audio")}});
            return;
        }
        QPointer<QTcpSocket> guard(socket);
        sttHandler_(body, [this, guard](const QString& text) {
            if (guard != nullptr) {
                respondJson(guard.data(), 200, {{QStringLiteral("text"), text}});
            }
        });
        return;
    }

    if (method == QStringLiteral("POST") && path == QStringLiteral("/api/files")) {
        const QString filename = QString::fromUtf8(
            QByteArray::fromPercentEncoding(headers.value(QStringLiteral("x-codebeat-filename")).toUtf8()));
        if (filename.isEmpty() || body.isEmpty() || !fileHandler_) {
            respondJson(socket, 400, {{QStringLiteral("error"), QStringLiteral("bad file upload")}});
            return;
        }
        QPointer<QTcpSocket> guard(socket);
        fileHandler_(filename, body, [this, guard](const QJsonObject& reply) {
            if (guard != nullptr) {
                respondJson(guard.data(), 200, reply);
            }
        });
        return;
    }

    if (method == QStringLiteral("POST") && path == QStringLiteral("/api/files/get")) {
        QJsonParseError err;
        const auto doc = QJsonDocument::fromJson(body, &err);
        const QString name = (err.error == QJsonParseError::NoError && doc.isObject())
                                 ? doc.object().value(QStringLiteral("name")).toString()
                                 : QString{};
        const QString subdir = (err.error == QJsonParseError::NoError && doc.isObject())
                                   ? doc.object().value(QStringLiteral("path")).toString()
                                   : QString{};
        if (name.isEmpty() || !downloadHandler_) {
            respondJson(socket, 400, {{QStringLiteral("error"), QStringLiteral("bad file request")}});
            return;
        }
        QPointer<QTcpSocket> guard(socket);
        downloadHandler_(name, subdir, [this, guard](const QByteArray& bytes) {
            if (guard == nullptr) {
                return;
            }
            if (bytes.isEmpty()) {
                respondJson(guard.data(), 404,
                            {{QStringLiteral("error"), QStringLiteral("file not found")}});
            } else {
                respondRaw(guard.data(), 200, QStringLiteral("application/octet-stream"), bytes);
            }
        });
        return;
    }

    if (method == QStringLiteral("POST") && path == QStringLiteral("/api/terminal")) {
        QJsonParseError err;
        const auto doc = QJsonDocument::fromJson(body, &err);
        const QString command = (err.error == QJsonParseError::NoError && doc.isObject())
                                    ? doc.object().value(QStringLiteral("command")).toString()
                                    : QString{};
        const QString session = (err.error == QJsonParseError::NoError && doc.isObject())
                                    ? doc.object().value(QStringLiteral("session")).toString()
                                    : QString{};
        if (command.trimmed().isEmpty() || !terminalHandler_) {
            respondJson(socket, 400, {{QStringLiteral("error"), QStringLiteral("bad terminal request")}});
            return;
        }
        QPointer<QTcpSocket> guard(socket);
        terminalHandler_(session.isEmpty() ? QStringLiteral("shell1") : session, command,
                         [this, guard](const QJsonObject& reply) {
                             if (guard != nullptr) {
                                 respondJson(guard.data(), 200, reply);
                             }
                         });
        return;
    }

    if (method == QStringLiteral("POST") && path == QStringLiteral("/api/tts")) {
        QJsonParseError err;
        const auto doc = QJsonDocument::fromJson(body, &err);
        const QString text = (err.error == QJsonParseError::NoError && doc.isObject())
                                 ? doc.object().value(QStringLiteral("text")).toString()
                                 : QString{};
        if (text.trimmed().isEmpty() || !ttsHandler_) {
            respondJson(socket, 400, {{QStringLiteral("error"), QStringLiteral("bad tts request")}});
            return;
        }
        QPointer<QTcpSocket> guard(socket);
        ttsHandler_(text, [this, guard](const QByteArray& audio) {
            if (guard == nullptr) {
                return;
            }
            if (audio.isEmpty()) {
                respondJson(guard.data(), 500,
                            {{QStringLiteral("error"), QStringLiteral("speech synthesis unavailable on PC")}});
            } else {
                respondRaw(guard.data(), 200, QStringLiteral("audio/wav"), audio);
            }
        });
        return;
    }

    if (jsonHandler_) {
        QJsonObject bodyObj;
        if (!body.isEmpty()) {
            QJsonParseError err;
            const auto doc = QJsonDocument::fromJson(body, &err);
            if (err.error == QJsonParseError::NoError && doc.isObject()) {
                bodyObj = doc.object();
            }
        }
        const auto [status, reply] = jsonHandler_(method, path, bodyObj);
        respondJson(socket, status, reply);
        return;
    }

    respondJson(socket, 404, {{QStringLiteral("error"), QStringLiteral("not found")}});
}
