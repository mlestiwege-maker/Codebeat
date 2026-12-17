#pragma once

#if defined(CODEBEAT_HAS_QT) && __has_include(<QMainWindow>)
#include <QMainWindow>
#include <QProcess>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QList>
#include <QVector>
#include <QSet>
#include <QTimer>
#include <QComboBox>

#include "runtime/dashboard/chat_store.hpp"
#include "runtime/dashboard/workflow_builder.hpp"
#include "runtime/dashboard/system_stats.hpp"
#include "runtime/memory.hpp"
#include "runtime/planner.hpp"
#include "runtime/tools.hpp"
#include "ai/model_router.hpp"

#include <vector>
#include <QFuture>
#include <QFutureWatcher>
#include <functional>

QT_BEGIN_NAMESPACE
class QTextEdit;
class QLayout;
class QFileSystemWatcher;
class WorkflowsPanel;
class QVBoxLayout;
class QHBoxLayout;
class QScrollArea;
class QLineEdit;
class QTextEdit;
class QLayout;
class QFileSystemWatcher;
class WorkflowsPanel;
class QVBoxLayout;
class QHBoxLayout;
class QScrollArea;
class QPushButton;
class QProcess;
class QTimer;
class QTabBar;
class QStackedWidget;
class QMouseEvent;
class QLabel;
class QFrame;
QT_END_NAMESPACE

class TitleBar;
class NavSidebar;
class BrainOrb;
class HomeBackdrop;
class DockBar;
class ConversationsPanel;
class TasksPanel;
class SetupWizard;
class PhoneSyncServer;
class RecentProjectsPanel;
class CurrentTaskPanel;
class MemoryCardPanel;
class DashboardStatusBar;
class StatStrip;
class RightRail;
class EditorPanel;
class MonitorPanel;
class SecurityPage;
class LogsPage;
class SettingsPage;
class SystemStats;
class BrowserPanel;
class ChartsPanel;
class TerminalPanel;

class MainWindow final : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

    // Voice standby is only armed while unlocked (after the splash screen
    // authenticates). gui_main calls these on unlock / re-lock so the
    // microphone is never live behind the passcode/facescreen.
    void beginUnlockedSession();
    void endUnlockedSession();

    // Read-only snapshots of existing backend state, for the dashboard UI
    // panels to render real data instead of static mockup placeholders.
    // None of these mutate state beyond the same lazy-load-once caching the
    // text-command handlers already do (ensureKnowledgeLoaded(), etc).
    QJsonArray pluginCommandsSnapshot();
    QStringList recentLearnedFacts(int max = 6);
    QStringList recentConversation(int max = 6) const;
    QStringList reminderSummaries() const;
    QStringList recentHeardCommands(int max = 6) const;
    // Real activity feed for the right rail's Notifications panel: quick
    // actions, workflow/plugin triggers, AI tool calls, voice commands, and
    // proactive nudges all funnel through pushNotification() so the panel
    // (and the nav sidebar's unread badge) reflect what Codebeat actually did.
    void pushNotification(const QString& text);
    void setFocusModeEnabled(bool enabled);
    bool focusModeEnabled() const { return focusMode_; }
    void checkScheduledBriefings();
    QStringList recentNotifications(int max = 8) const;
    void markNotificationsRead();
    QString safetySummary();
    QString voiceAuditLogTail(int maxLines = 300) const;
    QList<codebeat::ai::ModelRouter::ModelEntry> aiModelEntries() const;
    QString pickAutoModel(const QString& prompt);
    void runSmartHomeAction(const QString& domain, const QString& entityId, const QString& action);
    void runProjectTests();
    bool autoRefreshEnabled() const { return auto_refresh_enabled_; }
    bool standbyListeningEnabled() const { return standby_listening_enabled_; }
    bool ollamaEnabled() const { return ollama_enabled_; }

signals:
    void lockRequested();

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private slots:
    void onSend();
    void onOllamaReplyReady();

private:
    enum class ResizeEdge { None, Left, Right, Top, Bottom, TopLeft, TopRight, BottomLeft, BottomRight };
    ResizeEdge resizeEdgeAt(const QPoint& pos) const;
    void buildDashboardUi();
    QString inferIntentCommand(const QString& text) const;
    bool applyTtsStyle(const QString& styleName, QString* normalizedStyle = nullptr);
    QString currentTtsStyleSummary() const;
    bool isWakePhrase(const QString& text) const;
    QString stripWakePrefix(const QString& text) const;
    static bool isInterruptCommand(const QString& text);
    void handleStandbyTranscript(const QString& rawText);
    void setHeroVisible(bool visible);
    void scheduleNextStandbyCapture(int delayMs = 250);
    void setStandbyListening(bool enabled);
    QString codebeatRootDir() const;
    void loadWakeAliases();
    void startVoiceServer();
    void stopVoiceServer();
    void pauseVoiceServer(bool paused);
    void onVoiceServerReadyRead();
    void handleVoiceServerLine(const QString& line);
    void playListenBeep(int frequencyHz = 880);
    void drainStandbyQueue();
    void submitVoiceCommand(const QString& command, const QString& rawHeard, bool announceHeard);
    void ensureKnowledgeLoaded();
    void ensurePluginCommandsLoaded();
    QString retrieveKnowledgeReply(const QString& query) const;
    QString learnKnowledgeFact(const QString& rawFact);
    QString pluginStatus() const;
    QString tryHandlePluginCommand(const QString& text, bool& handled);
    static QString normalizeKnowledgeFact(const QString& text);
    static QStringList splitKeywords(const QString& text);
    void runQuickAction(const QString& text);
    QString tryHandleSystemTask(const QString& text, bool& handled);
    void startVoiceCapture();
    void finalizeVoiceCapture(class QProcess* proc, int exitCode, QProcess::ExitStatus exitStatus);
    QString captureVoiceCommand();
    void speakText(const QString& text, bool force = false);
    QString voiceDiagnostics() const;
    QString voiceAuditStatus() const;
    QString voiceAuditSummary() const;
    QString voiceIdentityStatus() const;
    QString evaluateCurrentVoiceIdentity();
    QString dueReminderNudge() const;
    QString ollamaStatus() const;
    QString ollamaReply(const QString& prompt) const;
    QString ollamaChatWithTools(const QString& prompt);
    QString handleToolCall(const QString& toolName, const QString& arguments);
    QString takeScreenshotAndAnalyze(const QString& question) const;
    QString resolvePythonBin() const;
    QString venvSitePackages() const;
    void ensureVenvLaunchers();
    QString ownerDisplayName() const;
    QString profilePath() const;
    QJsonObject loadProfile() const;
    void saveProfile(const QJsonObject& profile) const;
    QString profileSummary() const;
    QString rememberProfileFact(const QString& category, const QString& fact) const;
    QString logActivity(const QString& text) const;
    QString whatWasIWorkingOn(const QString& when) const;
    QString runVisionDetect(const QString& imagePath) const;
    QString runOcr(const QString& imagePath) const;
    QString ocrScreen() const;
    QString searchDocuments(const QString& query) const;
    QStringList searchKnowledgeCorpus(const QString& query) const;
    void loadReminders();
    void saveReminders() const;
    void loadChat();
    void saveChat();
    void ensureChatStoreLoaded();
    void refreshConversationsPanel();
    void startNewConversation();
    void switchToConversation(const QString& id);
    void deleteConversationById(const QString& id);
    void renameConversationById(const QString& id);
    void exportConversationById(const QString& id);
    void pinConversationById(const QString& id);
    void folderConversationById(const QString& id);
    void populateChatModels(const QStringList& models);
    void syncChatModelCombo();
    void showChatMessageMenu(const QPoint& pos);
    void refreshTasksPanel();
    QString morningBriefingText();
    void refreshBatteryCacheAsync();
    void maybeContinueVoiceConversation();
    void runWorkflowById(const QString& id);
    void onWorkflowTimerTick();
    void loadCustomWorkflows();
    void saveCustomWorkflows() const;
    void executeCustomWorkflow(const CustomWorkflowDef& def, const QString& filePath = {});
    void refreshCustomFileWatchers();
    void refreshWorkflowBuilder();
    void persistEnvValue(const QString& key, const QString& value);
    void refreshSettingsPickers();
    void showSetupWizard();
    void maybeShowSetupWizard();
    QString ensureSyncToken();
    void startSyncServer();
    void stopSyncServer();
    void captureWorklogEntry();
    void appendWorklogEntry(const QString& windowTitle, const QString& ocrSnippet);
    void refreshWorklogPanel();
    void rebuildSemanticIndex();
    QString semanticSearch(const QString& query) const;
    QVector<float> embedTextViaOllama(const QString& text) const;
    void checkReminders();
    void appendVoiceAuditLog(const QString& command, const QString& outcome) const;
    void requestVoiceRoleBadgeRefresh();
    QString enrollOwnerVoiceProfile();
    QString enrollTrustedVoiceProfile();
    void updateVoiceRoleBadge();
    void updateVoiceModeBadge();
    void updateHeardQueueBadge();
    void updateAutoRefreshBadge();
    void refreshUiNow();
    QString normalizeVoiceTranscript(const QString& text) const;
    static bool launchAny(const QStringList& executables, const QStringList& args = {});
    static bool containsShellMetacharacters(const QString& cmd);
    QString generateAssistantReply(const QString& text);
    bool isCommandAllowed(const QString& cmd, bool& needsConfirm) const;
    QString loadSafetyPolicy();
    bool requiresConfirmation(const QString& cmd) const;
    bool isCriticalSystemCommand(const QString& cmd) const;
    bool isCriticalAuthActive() const;
    bool verifyFaceForCriticalAuth(QString& reason) const;

    QTextEdit* chatView_{nullptr};
    QTextEdit* input_{nullptr};
    // True while the transcript is scrolled to the newest line, so new
    // output keeps scrolling into view instead of landing off-screen.
    bool chatFollowTail_{true};
    QPushButton* voiceButton_{nullptr};
    class QLabel* voiceRoleBadge_{nullptr};
    class QLabel* voiceModeBadge_{nullptr};
    class QLabel* heardQueueBadge_{nullptr};
    class QLabel* autoRefreshBadge_{nullptr};

    // Dashboard chrome
    TitleBar* titleBar_{nullptr};
    NavSidebar* navSidebar_{nullptr};
    DashboardStatusBar* dashboardStatusBar_{nullptr};
    StatStrip* statStrip_{nullptr};
    RightRail* rightRail_{nullptr};
    EditorPanel* editorPanel_{nullptr};
    MonitorPanel* monitorPanel_{nullptr};
    SecurityPage* securityPage_{nullptr};
    LogsPage* logsPage_{nullptr};
    SettingsPage* settingsPage_{nullptr};
    SystemStats* systemStats_{nullptr};
    QTimer* statsTimer_{nullptr};
    ChartsPanel* chartsPanel_{nullptr};
    int chartsTabIndex_{-1};
    BrowserPanel* browserPanel_{nullptr};
    int browserTabIndex_{0};
    int editorTabIndex_{0};
    int heardQueueReadMark_{0};
    QStringList notifications_{};
    int notificationsReadMark_{0};
    int securityPageIndex_{0};
    int logsPageIndex_{0};
    int settingsPageIndex_{0};
    void refreshDashboardData();
    void checkAmbientAwareness();
    void updateAiHomeSurface();
    // Switch to the Terminal tab and put the caret in the embedded shell.
    // Returns false when no real shell is embedded (qtermwidget missing).
    bool focusEmbeddedTerminal(const QString& command = QString());
    // Puts the keyboard where the user expects it: the chat composer, or the
    // shell when the Terminal page is the one on screen.
    void focusChatInput();
    void applyChatSearch(const QString& query);
    QTimer* ambientTimer_{nullptr};
    bool ambientVsCodeNagged_{false};
    bool ambientLowBatteryNagged_{false};
    QTabBar* workspaceTabBar_{nullptr};
    QStackedWidget* workspaceStack_{nullptr};
    QLineEdit* chatSearchInput_{nullptr};
    QLabel* aiGreetingLabel_{nullptr};
    QLabel* aiHomeStateLabel_{nullptr};
    QLabel* aiVoiceStatusValue_{nullptr};
    QLabel* aiModelStatusValue_{nullptr};
    QLabel* aiSystemStatusValue_{nullptr};
    QFrame* heroFrame_{nullptr};
    QLayout* chatSearchRow_{nullptr};
    QVBoxLayout* chatLayout_{nullptr};
    QHBoxLayout* chatSplitLayout_{nullptr};
    QFrame* chatFrame_{nullptr};
    QFrame* inputSection_{nullptr};
    QScrollArea* heroScroll_{nullptr};
    QFrame* aiOrbFrame_{nullptr};
    BrainOrb* brainOrb_{nullptr};
    HomeBackdrop* homeBackdrop_{nullptr};
    QWidget* centerCol_{nullptr};
    QLabel* heroClockLabel_{nullptr};
    DockBar* dockBar_{nullptr};
    RecentProjectsPanel* recentProjectsPanel_{nullptr};
    CurrentTaskPanel* currentTaskPanel_{nullptr};
    MemoryCardPanel* memoryCardPanel_{nullptr};
    TerminalPanel* terminalPanel_{nullptr};
    int terminalTabIndex_{1};
    QTimer* aiOrbPulseTimer_{nullptr};
    int aiOrbPulseTick_{0};
    ResizeEdge activeResizeEdge_{ResizeEdge::None};
    QPoint resizeStartGlobalPos_{};
    QRect resizeStartGeometry_{};
    bool voiceCaptureInProgress_{false};
    QProcess* activeVoiceProcess_{nullptr};
    QProcess* standbyProcess_{nullptr};
    QProcess* activeSpeechProcess_{nullptr};
    bool assistant_reply_rendered_{false};
    std::vector<QString> notes_{};
    std::vector<QString> knowledge_corpus_{};
    bool knowledge_loaded_{false};
    bool plugins_loaded_{false};
    QString plugin_commands_path_{};
    QJsonArray plugin_commands_{};
    bool concise_mode_{false};
    QString last_user_message_{};
    int interaction_count_{0};
    codebeat::runtime::ConversationMemory memory_{};
    codebeat::runtime::Planner planner_{};
    codebeat::runtime::Tools tools_{};
    QStringList safety_allowlist_{};
    QStringList safety_denylist_{};
    QStringList wake_aliases_{};
    bool safety_mode_enabled_{true};
    QString pending_confirmation_cmd_{};
    QString pending_critical_cmd_{};
    bool require_confirm_for_run_{false};
    bool require_confirm_for_execute_{false};
    bool require_auth_for_critical_{true};
    QString critical_passkey_{};
    int critical_auth_ttl_secs_{120};
    qint64 critical_auth_until_epoch_secs_{0};
    bool standby_listening_enabled_{false};
    bool unlocked_session_{false};
    bool voice_standby_explicit_{false};
    QProcess* voiceServerProcess_{nullptr};
    QString voiceServerBuffer_{};
    bool voiceServerPaused_{false};
    bool voiceServerReadyLogged_{false};
    int voiceServerRestartDelayMs_{2000};
    QString voiceServerLastError_{};
    qint64 voiceServerLastErrorSecs_{0};
    QTimer* standbyQueueTimer_{nullptr};
    int voiceReplyAckIndex_{0};
    bool standby_arm_command_window_{false};
    int wake_command_window_secs_{12};
    qint64 wake_command_until_epoch_secs_{0};
    bool voice_owner_mode_enabled_{true};
    bool voice_owner_profile_required_for_critical_{true};
    QString voice_owner_profile_path_{};
    QString voice_trusted_profile_path_{};
    bool ollama_enabled_{false};
    QString ollama_base_url_{"http://localhost:11434"};
    QString ollama_model_{"llama3.2"};
    bool last_voice_is_owner_{false};
    double last_voice_score_{1.0};
    QString last_voice_label_{"unknown"};
    QString last_voice_role_{"unknown"};
    bool current_send_from_voice_{false};
    bool mainWindowDestroying_{false};
    bool pending_from_voice_{false};
    bool queued_from_voice_{false};
    bool voice_identity_refresh_in_progress_{false};
    bool voice_identity_refresh_pending_{false};
    bool voice_output_enabled_{true};
    QString tts_engine_{"auto"};
    QString tts_voice_{"en-gb"};
    QString tts_piper_model_path_{};
    int tts_rate_{170};
    int tts_pitch_{50};
    int tts_piper_speaker_{0};
    int tts_max_chars_{600};
    int tts_chunk_chars_{150};
    int tts_pause_ms_{90};
    QString tts_style_{"custom"};
    bool voice_speaking_in_progress_{false};
    bool auto_refresh_enabled_{false};
    int auto_refresh_interval_ms_{4000};
    QTimer* auto_refresh_timer_{nullptr};
    QStringList heard_queue_{};
    QFutureWatcher<QString> ollama_watcher_{};
    QString pending_ollama_prompt_{};
    codebeat::dashboard::ChatStore chatStore_;
    QString activeConversationId_{};
    bool chatStoreInitialized_{false};
    bool pendingSessionSplit_{false};
    qint64 chatStoreMtimeMs_{0};
    ConversationsPanel* conversationsPanel_{nullptr};
    QComboBox* chatModelCombo_{nullptr};
    QLabel* chatModelLabel_{nullptr};
    bool chatModelsLoaded_{false};
    TasksPanel* tasksPanel_{nullptr};
    SetupWizard* setupWizard_{nullptr};
    PhoneSyncServer* syncServer_{nullptr};
    class QUdpSocket* syncBeaconSocket_{nullptr};
    QTimer* syncBeaconTimer_{nullptr};
    QString syncToken_;
    int phoneBatteryLevel_{-1};
    bool phoneCharging_{false};
    QString phoneModel_;
    bool phoneRingPending_{false};
    QHash<QString, QString> terminalCwd_;
    bool focusMode_{false};
    qint64 lastUserActivitySecs_{0};
    int queuedFocusNotifications_{0};
    QTimer* briefingTimer_{nullptr};
    QStringList firedBriefingSlots_;
    bool setupWizardShown_{false};
    WorkflowsPanel* workflowsPanel_{nullptr};
    WorkflowBuilderPanel* workflowBuilderPanel_{nullptr};
    QTimer* workflowTimer_{nullptr};
    QFileSystemWatcher* downloadWatcher_{nullptr};
    QSet<QString> knownDownloadFiles_;
    QList<CustomWorkflowDef> customWorkflows_;
    QJsonObject workflowLastRun_;
    bool workflowLastRunLoaded_{false};
    bool semanticIndexing_{false};
    QString lastClipboardText_;
    qint64 lastClipboardAtSecs_{0};
    bool suppressClipboardWatch_{false};
    QTimer* worklogTimer_{nullptr};
    bool worklogEnabled_{false};
    bool worklogCaptureInProgress_{false};
    qint64 lastWorklogSecs_{0};
    QString worklogPendingTitle_;
    int tasksPageIndex_{-1};
    QWidget* briefingCard_{nullptr};
    QLabel* briefingText_{nullptr};
    bool briefingDismissed_{false};
    bool voiceConversationActive_{false};
    SystemStats::Snapshot lastSnapshot_;
    bool haveSnapshot_{false};
    QString batteryCacheText_;
    qint64 batteryCacheAtSecs_{0};
    QProcess* batteryProc_{nullptr};
    QString queued_ollama_prompt_{};

    codebeat::ai::ModelRouter model_router_{};

    QJsonArray conversation_history_{};
    bool streaming_in_progress_{false};
    QString streaming_response_{};

    struct Reminder {
        QString text;
        qint64 due_epoch_secs{0};
        bool notified{false};
    };
    std::vector<Reminder> reminders_{};
    QTimer* reminder_timer_{nullptr};
};
#else
class MainWindow final {
public:
    explicit MainWindow(void* parent = nullptr) noexcept;
    void show() noexcept {}
};
#endif
