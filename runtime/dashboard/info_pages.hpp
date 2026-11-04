#pragma once

#include <QWidget>

QT_BEGIN_NAMESPACE
class QLabel;
class QPlainTextEdit;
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
    void setInitialToggleState(bool autoRefreshEnabled, bool standbyEnabled);

signals:
    void autoRefreshToggled(bool enabled);
    void standbyListeningToggled(bool enabled);

private:
    QLabel* configLabel_{nullptr};
    class ToggleSwitch* autoRefreshToggle_{nullptr};
    class ToggleSwitch* standbyToggle_{nullptr};
};
