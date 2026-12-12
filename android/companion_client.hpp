#pragma once

#include <QByteArray>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

QT_BEGIN_NAMESPACE
class QAudioOutput;
class QMediaPlayer;
class QMediaRecorder;
class QTimer;
class QUdpSocket;
QT_END_NAMESPACE

// Phone-side client for the Codebeat PC sync server (see
// runtime/dashboard/phone_sync_server.* on the desktop). Owns the
// conversation/message models the QML UI binds to and performs all
// network + recording work off the UI thread's critical path.
class CompanionClient final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString pcUrl READ pcUrl WRITE setPcUrl NOTIFY pcUrlChanged)
    Q_PROPERTY(QString token READ token WRITE setToken NOTIFY tokenChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(bool connected READ connected NOTIFY connectedChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusTextChanged)
    Q_PROPERTY(QVariantList conversations READ conversations NOTIFY conversationsChanged)
    Q_PROPERTY(QVariantList messages READ messages NOTIFY messagesChanged)
    Q_PROPERTY(QString activeConversationId READ activeConversationId NOTIFY activeConversationIdChanged)
    Q_PROPERTY(QString composerText READ composerText WRITE setComposerText NOTIFY composerTextChanged)
    Q_PROPERTY(QVariantMap statusData READ statusData NOTIFY statusDataChanged)
    Q_PROPERTY(bool standbyEnabled READ standbyEnabled NOTIFY standbyEnabledChanged)
    Q_PROPERTY(bool speakReplies READ speakReplies WRITE setSpeakReplies NOTIFY speakRepliesChanged)
    Q_PROPERTY(QString phoneBatteryText READ phoneBatteryText NOTIFY phoneBatteryTextChanged)
    Q_PROPERTY(bool ringing READ ringing NOTIFY ringingChanged)
    Q_PROPERTY(bool supportsAudio READ supportsAudio CONSTANT)

public:
    explicit CompanionClient(QObject* parent = nullptr);

    QString pcUrl() const { return pcUrl_; }
    void setPcUrl(const QString& url);
    QString token() const { return token_; }
    void setToken(const QString& token);
    bool busy() const { return busy_; }
    bool connected() const { return connected_; }
    QString statusText() const { return statusText_; }
    QVariantList conversations() const { return conversations_; }
    QVariantList messages() const { return messages_; }
    QString activeConversationId() const { return activeConversationId_; }
    QString composerText() const { return composerText_; }
    void setComposerText(const QString& text);
    QVariantMap statusData() const { return statusData_; }
    bool standbyEnabled() const { return standbyEnabled_; }
    bool speakReplies() const { return speakReplies_; }
    void setSpeakReplies(bool on);
    QString phoneBatteryText() const { return phoneBatteryText_; }
    bool ringing() const { return ringing_; }
    bool supportsAudio() const {
#if defined(CODEBEAT_HAS_MULTIMEDIA)
        return true;
#else
        return false;
#endif
    }

    Q_INVOKABLE void connectToServer();
    Q_INVOKABLE void refreshConversations();
    Q_INVOKABLE void openConversation(const QString& id);
    Q_INVOKABLE void newConversation();
    Q_INVOKABLE void deleteConversation(const QString& id);
    Q_INVOKABLE void sendMessage(const QString& text);
    Q_INVOKABLE void recordAndTranscribe();
    Q_INVOKABLE void refreshStatus();
    Q_INVOKABLE void setStandby(bool enabled);
    Q_INVOKABLE void speakText(const QString& text);
    Q_INVOKABLE void pushClipboard();
    Q_INVOKABLE void pullClipboard();
    Q_INVOKABLE void lockPc();
    Q_INVOKABLE void mediaAction(const QString& action);
    Q_INVOKABLE void smartHome(const QString& domain, const QString& entity, const QString& action);
    Q_INVOKABLE void sendFile(const QString& localPath);
    Q_INVOKABLE void sendLatestPhoto();
    Q_INVOKABLE void ringPhone();
    Q_INVOKABLE void stopRing();

signals:
    void pcUrlChanged();
    void tokenChanged();
    void busyChanged();
    void connectedChanged();
    void statusTextChanged();
    void conversationsChanged();
    void messagesChanged();
    void activeConversationIdChanged();
    void composerTextChanged();
    void statusDataChanged();
    void standbyEnabledChanged();
    void speakRepliesChanged();
    void phoneBatteryTextChanged();
    void ringingChanged();
    void conversationOpened();

private:
    void beginRecording();
    void fetchStatus();
    void onDiscoveryDatagram();
    void pollCommands();
    void startRing();
    void reportPhoneStatus();
    int readBatteryLevel(bool* chargingOut);
    void setBusy(bool busy);
    void setStatus(const QString& text);
    void setConnected(bool connected);
    QUrl apiUrl(const QString& path) const;
    QNetworkRequest authedRequest(const QUrl& url) const;
    void fail(const QString& message);

    QVariantList turnsFromHtml(const QString& html) const;

    QNetworkAccessManager nam_;
    QString pcUrl_{QStringLiteral("http://192.168.1.50:8765")};
    QString token_;
    bool busy_{false};
    bool connected_{false};
    QString statusText_{QStringLiteral("Not connected")};
    QVariantList conversations_;
    QVariantList messages_;
    QString activeConversationId_;
    QString composerText_;
    QVariantMap statusData_;
    bool standbyEnabled_{false};
    bool speakReplies_{false};
    QString phoneBatteryText_;
    bool ringing_{false};
    bool connecting_{false};
    QTimer* pollTimer_{nullptr};
    QTimer* reconnectTimer_{nullptr};
    QUdpSocket* discoverySocket_{nullptr};

#if defined(CODEBEAT_HAS_MULTIMEDIA)
    QMediaRecorder* recorder_{nullptr};
    QMediaPlayer* player_{nullptr};
    QAudioOutput* audioOutput_{nullptr};
#endif
};
