#pragma once

#include <QByteArray>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QString>

QT_BEGIN_NAMESPACE
class QTcpServer;
class QTcpSocket;
QT_END_NAMESPACE

// LAN sync/chat endpoint for the Android companion app. Deliberately
// transport-only: all state access is delegated to callbacks supplied by
// MainWindow (which owns the ChatStore and the AI router), so the server
// itself never touches GUI state from worker threads. Chat generation is
// async — the socket is held open until the reply is ready (the phone
// client uses a long transfer timeout).
//
// Routes (JSON, X-Codebeat-Token header required except /api/ping):
//   GET    /api/ping
//   GET    /api/conversations
//   GET    /api/conversations/<id>
//   POST   /api/conversations            {title?}
//   DELETE /api/conversations/<id>
//   POST   /api/conversations/<id>/rename {title}
//   POST   /api/chat                     {conversationId?, text}  (async reply)
//   POST   /api/stt                      (raw WAV body) -> {text}
//   GET    /api/status                   (dashboard snapshot for the phone hub)
//   POST   /api/standby                  {enabled} -> {ok, standby}
//   POST   /api/tts                      {text} -> audio/wav bytes
//   POST   /api/files                    (raw bytes, X-Codebeat-Filename
//                                         header) -> {ok, path, size}
//   POST   /api/ring                     queue a "ring" command for the phone
//   GET    /api/phone-commands           -> {commands:[...]} (consumes queue)
class PhoneSyncServer final : public QObject {
    Q_OBJECT

public:
    using JsonHandler = std::function<QPair<int, QJsonObject>(const QString& method, const QString& path,
                                                              const QJsonObject& body)>;
    // Chat: invoked with (conversationId, text, respond); respond MUST be
    // called exactly once (from any thread) with the reply JSON object.
    using ChatHandler = std::function<void(const QString& conversationId, const QString& text,
                                           std::function<void(const QJsonObject&)> respond)>;
    // STT: invoked with WAV bytes; done(text) from any thread.
    using SttHandler = std::function<void(const QByteArray& wav,
                                          std::function<void(const QString&)> done)>;
    // Binary (TTS audio out): invoked with text; done(audioBytes) from any
    // thread. Empty bytes => synthesis unavailable (500 to the client).
    using BinaryHandler = std::function<void(const QString& text,
                                             std::function<void(const QByteArray&)> done)>;
    // File upload: invoked with (filename, bytes); respond(JSON) once.
    using FileHandler = std::function<void(const QString& filename, const QByteArray& bytes,
                                           std::function<void(const QJsonObject&)> respond)>;
    // File download: invoked with (name, subdir); done(bytes) from any thread
    // (empty bytes => not found, 404 to the client).
    using DownloadHandler = std::function<void(const QString& name, const QString& subdir,
                                               std::function<void(const QByteArray&)> done)>;
    // Remote terminal: invoked with (session, command); respond(JSON) once
    // with {output, exitCode, cwd, session}. Runs async (held socket).
    using TerminalHandler = std::function<void(const QString& session, const QString& command,
                                               std::function<void(const QJsonObject&)> respond)>;

    explicit PhoneSyncServer(QObject* parent = nullptr);

    void setToken(const QString& token) { token_ = token; }
    void setHandlers(JsonHandler json, ChatHandler chat, SttHandler stt, BinaryHandler tts = {},
                     FileHandler file = {}, DownloadHandler download = {},
                     TerminalHandler terminal = {});

    bool listen(quint16 port);
    void stop();
    bool isListening() const;
    quint16 port() const;

private:
    void onNewConnection();
    void onSocketReadyRead(QTcpSocket* socket);
    void onSocketDisconnected(QTcpSocket* socket);
    void routeRequest(QTcpSocket* socket, const QString& method, const QString& path,
                      const QHash<QString, QString>& headers, const QByteArray& body);
    void respondJson(QTcpSocket* socket, int status, const QJsonObject& obj);
    void respondRaw(QTcpSocket* socket, int status, const QString& contentType, const QByteArray& body);
    bool authorized(const QString& path, const QHash<QString, QString>& headers) const;

    QTcpServer* server_{nullptr};
    QString token_;
    JsonHandler jsonHandler_;
    ChatHandler chatHandler_;
    SttHandler sttHandler_;
    BinaryHandler ttsHandler_;
    FileHandler fileHandler_;
    DownloadHandler downloadHandler_;
    TerminalHandler terminalHandler_;
    QHash<QTcpSocket*, QByteArray> buffers_;
};
