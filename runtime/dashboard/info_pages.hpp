#pragma once

#include <QWidget>

QT_BEGIN_NAMESPACE
class QLabel;
class QPlainTextEdit;
class QComboBox;
class QLineEdit;
class QPushButton;
class QSpinBox;
QT_END_NAMESPACE

// Real (not mockup) read-only page for the Security nav item: shows the
// actual safety policy loaded from .env via MainWindow::safetySummary().
class SecurityPage final : public QWidget {
    Q_OBJECT

public:
    explicit SecurityPage(QWidget* parent = nullptr);

    void setSummary(const QString& text);

private:
    QLabel* summaryLabel_{nullptr};
};

// Real read-only page for the Logs nav item: tails the actual voice
// command audit log (data/logs/voice_commands.log) via
// MainWindow::voiceAuditLogTail().
class LogsPage final : public QWidget {
    Q_OBJECT

public:
    explicit LogsPage(QWidget* parent = nullptr);

    void setLogText(const QString& text);

signals:
    void refreshRequested();

private:
    QPlainTextEdit* view_{nullptr};
};

// Real settings toggles wired to existing, working text commands
// ("refresh auto on/off", "voice standby on/off") plus a read-only summary
// of the current voice/AI configuration.
class SettingsPage final : public QWidget {
    Q_OBJECT

public:
    explicit SettingsPage(QWidget* parent = nullptr);

    void setConfigSummary(const QString& text);
    void setInitialToggleState(bool autoRefreshEnabled, bool standbyEnabled, bool worklogEnabled = false);
    void setThemeScene(const QString& sceneKey);
    void setAiModels(const QStringList& models, const QString& current);
    void setMicSources(const QStringList& sources, const QString& current);
    void setWhisperModel(const QString& model);
    void setTtsSettings(const QString& engine, const QString& voice, const QString& style, int rate);
    void setWhisperStatus(const QString& text, bool busy);
    void setSemanticStatus(const QString& text, bool busy = false);
    void setSyncInfo(const QString& address, const QString& token);
    void setSyncEnabled(bool enabled);
    void setFocusMode(bool enabled);

signals:
    void autoRefreshToggled(bool enabled);
    void standbyListeningToggled(bool enabled);
    void ollamaModelChanged(const QString& model);
    void pulseSourceChanged(const QString& source);
    void whisperModelChanged(const QString& model);
    void whisperDownloadRequested(const QString& model);
    void ttsEngineChanged(const QString& engine);
    void ttsVoiceChanged(const QString& voice);
    void ttsStyleChanged(const QString& style);
    void ttsRateChanged(int rate);
    void semanticIndexRequested();
    void themeSceneChanged(const QString& sceneKey);
    void setupWizardRequested();
    void worklogToggled(bool enabled);
    void syncToggled(bool enabled);
    void focusToggled(bool enabled);
    void semanticPullRequested();

private:
    QLabel* configLabel_{nullptr};
    class ToggleSwitch* autoRefreshToggle_{nullptr};
    class ToggleSwitch* standbyToggle_{nullptr};
    class ToggleSwitch* worklogToggle_{nullptr};
    QComboBox* themeCombo_{nullptr};
    QComboBox* modelCombo_{nullptr};
    QComboBox* whisperCombo_{nullptr};
    QPushButton* whisperDownloadBtn_{nullptr};
    QLabel* whisperStatusLabel_{nullptr};
    QComboBox* micCombo_{nullptr};
    QComboBox* ttsEngineCombo_{nullptr};
    QComboBox* ttsVoiceCombo_{nullptr};
    QComboBox* ttsStyleCombo_{nullptr};
    QSpinBox* ttsRateSpin_{nullptr};
    QLabel* semanticStatusLabel_{nullptr};
    class ToggleSwitch* syncToggle_{nullptr};
    class ToggleSwitch* focusToggle_{nullptr};
    QLabel* syncAddrLabel_{nullptr};
    QLineEdit* syncTokenEdit_{nullptr};
    QPushButton* semanticRebuildBtn_{nullptr};
    QPushButton* semanticPullBtn_{nullptr};
};
