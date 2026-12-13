#pragma once

#include <QByteArray>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QMap>
#include <QVariantList>
#include <QVariantMap>

QT_BEGIN_NAMESPACE
class QAudioOutput;
class QAudioSource;
class QBuffer;
class QMediaPlayer;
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
    Q_PROPERTY(bool locked READ locked NOTIFY lockedChanged)
    Q_PROPERTY(bool pinSet READ pinSet NOTIFY pinSetChanged)
    Q_PROPERTY(bool splashVisible READ splashVisible NOTIFY splashVisibleChanged)
    Q_PROPERTY(bool recording READ recording NOTIFY recordingChanged)
    Q_PROPERTY(bool voiceLoopActive READ voiceLoopActive NOTIFY voiceLoopActiveChanged)
    Q_PROPERTY(QVariantMap systemData READ systemData NOTIFY systemDataChanged)
    Q_PROPERTY(QVariantList modelsList READ modelsList NOTIFY modelsChanged)
    Q_PROPERTY(QVariantList routesList READ routesList NOTIFY modelsChanged)
    Q_PROPERTY(QString currentModel READ currentModel NOTIFY modelsChanged)
    Q_PROPERTY(QVariantList terminalLines READ terminalLines NOTIFY terminalChanged)
    Q_PROPERTY(QString terminalSession READ terminalSession NOTIFY terminalChanged)
    Q_PROPERTY(QString terminalCwd READ terminalCwd NOTIFY terminalChanged)
    Q_PROPERTY(bool busyTerminal READ busyTerminal NOTIFY terminalChanged)
    Q_PROPERTY(QVariantList fileEntries READ fileEntries NOTIFY filesChanged)
    Q_PROPERTY(QString browseRoot READ browseRoot NOTIFY filesChanged)
    Q_PROPERTY(QString browsePath READ browsePath NOTIFY filesChanged)
    Q_PROPERTY(QString fileViewerText READ fileViewerText NOTIFY fileViewerChanged)
    Q_PROPERTY(QString fileViewerTitle READ fileViewerTitle NOTIFY fileViewerChanged)
    Q_PROPERTY(double voiceLevel READ voiceLevel NOTIFY voiceLevelChanged)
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
    bool locked() const { return locked_; }
    bool pinSet() const { return pinSet_; }
    bool splashVisible() const { return splashVisible_; }
    bool recording() const { return recording_; }
    double voiceLevel() const { return voiceLevel_; }
    bool voiceLoopActive() const { return voiceLoopActive_; }
    QVariantMap systemData() const { return systemData_; }
    QVariantList modelsList() const { return modelsList_; }
    QVariantList routesList() const { return routesList_; }
    QString currentModel() const { return currentModel_; }
    QVariantList terminalLines() const { return terminalLines_; }
    QString terminalSession() const { return terminalSession_; }
    QString terminalCwd() const { return terminalCwd_; }
    bool busyTerminal() const { return busyTerminal_; }
    QVariantList fileEntries() const { return fileEntries_; }
    QString browseRoot() const { return browseRoot_; }
    QString browsePath() const { return browsePath_; }
    QString fileViewerText() const { return fileViewerText_; }
    QString fileViewerTitle() const { return fileViewerTitle_; }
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
    Q_INVOKABLE void dismissSplash();
    Q_INVOKABLE void setPin(const QString& pin);
    Q_INVOKABLE void clearPin();
    Q_INVOKABLE bool verifyPin(const QString& pin);
    Q_INVOKABLE void attemptBiometric();
    Q_INVOKABLE void startVoiceLoop();
    Q_INVOKABLE void stopVoiceLoop();
    Q_INVOKABLE void refreshSystem();
    Q_INVOKABLE void refreshModels();
    Q_INVOKABLE void setModel(const QString& name);
    Q_INVOKABLE void runTerminalCommand(const QString& command);
    Q_INVOKABLE void switchTerminalSession(const QString& session);
    Q_INVOKABLE void clearTerminal();
    Q_INVOKABLE void listFiles();
    Q_INVOKABLE void openDir(const QString& name);
    Q_INVOKABLE void goUpDir();
    Q_INVOKABLE void downloadFile(const QString& name);
    Q_INVOKABLE void copyText(const QString& text);
    Q_INVOKABLE void setBrowseRoot(const QString& root);
    Q_INVOKABLE void signOut();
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
    void lockedChanged();
    void pinSetChanged();
    void splashVisibleChanged();
    void recordingChanged();
    void voiceLevelChanged();
    void voiceLoopActiveChanged();
    void systemDataChanged();
    void modelsChanged();
    void terminalChanged();
    void filesChanged();
    void fileViewerChanged();
    void fileReady();
    void conversationOpened();

private:
    void beginRecording();
    void captureTick();
    void finishCapture();
    void fetchStatus();
    QString cacheFilePath() const;
    void loadCache();
    void saveCache() const;
    void queueOffline(const QString& text);
    void flushPending();
    void sendNextPending(const QString& convId);
    void sendChatRequest(const QString& text, bool appendLocal,
                         std::function<void(bool, const QString&)> done);
    void onDiscoveryDatagram();
    void voiceLoopStep();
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
    bool locked_{false};
    bool pinSet_{false};
    QString pinHash_;
    QString pinSalt_;
    bool splashVisible_{true};
    bool recording_{false};
    bool voiceLoopActive_{false};
    bool speakNextReply_{false};
    double voiceLevel_{0.0};
    std::function<void(const QString&)> voiceResultCallback_;
    QVariantMap systemData_;
    QVariantList cachedConversations_;
    QMap<QString, QVariantList> cachedMessages_;
    QMap<QString, QVariantList> pendingMessages_;
    bool flushingPending_{false};
    qint64 prevNetRx_{-1};
    qint64 prevNetTx_{-1};
    qint64 prevNetMs_{0};
    QVariantList modelsList_;
    QVariantList routesList_;
    QString currentModel_;
    QVariantList terminalLines_;
    QMap<QString, QVariantList> terminalSessions_;
    QString terminalSession_{QStringLiteral("shell1")};
    QString terminalCwd_;
    bool busyTerminal_{false};
    QVariantList fileEntries_;
    QString browseRoot_{QStringLiteral("shared")};
    QString browsePath_;
    QString fileViewerText_;
    QString fileViewerTitle_;
    QTimer* pollTimer_{nullptr};
    QTimer* reconnectTimer_{nullptr};
    QUdpSocket* discoverySocket_{nullptr};

#if defined(CODEBEAT_HAS_MULTIMEDIA)
    QAudioSource* audioSource_{nullptr};
    QBuffer* recordBuffer_{nullptr};
    QTimer* captureTimer_{nullptr};
    QByteArray recordBytes_;
    qsizetype recordPos_{0};
    int captureElapsedMs_{0};
    int silenceTicks_{0};
    bool hadSpeech_{false};
    QMediaPlayer* player_{nullptr};
    QAudioOutput* audioOutput_{nullptr};
#endif
};
