#pragma once

#include <QString>
#include <QWizard>

QT_BEGIN_NAMESPACE
class QLabel;
class QCheckBox;
class QProcess;
class QPushButton;
QT_END_NAMESPACE

// First-run setup wizard: system checks (Ollama models, microphone,
// Whisper download), owner voice enrollment, and face enrollment, ending
// with wake-word standby opt-in. Shown automatically after unlock when no
// voice/face profile exists yet and setup was never completed; also
// re-openable from Settings. Enrollment itself runs through the existing
// chat-command flows (signals below) so the proven capture paths are reused.
class SetupWizard final : public QWizard {
    Q_OBJECT

public:
    explicit SetupWizard(QWidget* parent = nullptr);

    bool enableStandbyChecked() const;

signals:
    void enrollVoiceRequested();
    void enrollFaceRequested();

private:
    void runOllamaCheck();
    void runMicTest();
    void runWhisperCheck();
    void downloadWhisper();
    void pullOllamaModel();
    QString rootDir() const;
    QString pythonBin() const;

    QLabel* ollamaStatus_{nullptr};
    QLabel* micStatus_{nullptr};
    QLabel* whisperStatus_{nullptr};
    QPushButton* ollamaPullBtn_{nullptr};
    QPushButton* whisperDownloadBtn_{nullptr};
    QCheckBox* standbyCheck_{nullptr};
    QProcess* checkProc_{nullptr};
};
