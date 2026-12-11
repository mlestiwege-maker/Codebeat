#include "runtime/dashboard/setup_wizard.hpp"

#include <QCheckBox>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QProcess>
#include <QPushButton>
#include <QStandardPaths>
#include <QVBoxLayout>
#include <QWizardPage>

#include "runtime/dashboard/theme.hpp"

using namespace codebeat::dashboard::theme;

namespace {

QLabel* bodyLabel(const QString& text, QWidget* parent) {
    auto* label = new QLabel(text, parent);
    label->setWordWrap(true);
    label->setStyleSheet(
        QString("color: %1; font-family: 'Segoe UI'; font-size: 12px; border: none; background: transparent;")
            .arg(kTextSecondary));
    return label;
}

QPushButton* pillButton(const QString& text, QWidget* parent) {
    auto* btn = new QPushButton(text, parent);
    btn->setCursor(Qt::PointingHandCursor);
    btn->setStyleSheet(
        QStringLiteral(
            "QPushButton { background-color: rgba(2,132,199,160); color: #ffffff; border: 1px solid rgba(56,189,248,130);"
            " border-radius: 9px; padding: 6px 14px; font-family: 'Segoe UI'; font-size: 11px; font-weight: 600; }"
            "QPushButton:hover { background-color: rgba(2,160,220,190); }"
            "QPushButton:disabled { background-color: rgba(30,41,59,180); color: #64748b; }"));
    return btn;
}

}  // namespace

SetupWizard::SetupWizard(QWidget* parent) : QWizard(parent) {
    setWindowTitle(QStringLiteral("Codebeat Setup"));
    setWizardStyle(QWizard::ModernStyle);
    setMinimumSize(640, 460);
    setStyleSheet(
        QString("QWizard { background-color: %1; }"
                "QWizard QPushButton { background-color: rgba(2,132,199,180); color: #ffffff; border: 1px solid rgba(56,189,248,140);"
                " border-radius: 9px; padding: 7px 18px; font-family: 'Segoe UI'; font-size: 12px; font-weight: 600; }"
                "QWizard QPushButton:hover { background-color: rgba(2,160,220,210); }"
                "QWizard QPushButton:disabled { background-color: rgba(30,41,59,180); color: #64748b; }")
            .arg(kBgApp));

    // --- Page 1: Welcome ---
    {
        auto* page = new QWizardPage(this);
        page->setTitle(QStringLiteral("Welcome to Codebeat, Sir 🎙"));
        auto* layout = new QVBoxLayout(page);
        layout->addWidget(bodyLabel(
            QStringLiteral("Codebeat is your local, privacy-first AI assistant — 100% free, nothing leaves this machine: "
                           "the LLM runs via Ollama, voice recognition is local Whisper, and face/voice matching is on-device."),
            page));
        layout->addWidget(bodyLabel(
            QStringLiteral("This short setup checks your system, then (optionally) enrolls your voice and face so wake-word "
                           "and unlock recognize you. You can skip anything and finish anytime — Settings can re-run this wizard."),
            page));
        layout->addStretch();
        addPage(page);
    }

    // --- Page 2: System checks ---
    const int checksId = [&]() {
        auto* page = new QWizardPage(this);
        page->setTitle(QStringLiteral("System checks"));
        page->setSubTitle(QStringLiteral("Everything Codebeat needs, verified live."));
        auto* layout = new QVBoxLayout(page);

        auto addCheckRow = [&](const QString& name, QLabel*& statusOut, QPushButton*& btnOut,
                               const QString& btnText) {
            auto* row = new QHBoxLayout();
            row->setSpacing(10);
            auto* nameLabel = new QLabel(name, page);
            nameLabel->setFixedWidth(150);
            nameLabel->setStyleSheet(
                QString("color: %1; font-family: 'Segoe UI'; font-size: 12px; font-weight: 600; border: none; background: transparent;")
                    .arg(kTextPrimary));
            row->addWidget(nameLabel);
            statusOut = new QLabel(QStringLiteral("Checking…"), page);
            statusOut->setStyleSheet(
                QString("color: %1; font-family: 'Segoe UI'; font-size: 12px; border: none; background: transparent;")
                    .arg(kTextSecondary));
            row->addWidget(statusOut, 1);
            btnOut = pillButton(btnText, page);
            row->addWidget(btnOut);
            layout->addLayout(row);
        };

        QPushButton* micBtn = nullptr;
        addCheckRow(QStringLiteral("Ollama models"), ollamaStatus_, ollamaPullBtn_, QStringLiteral("Pull qwen2.5:1.5b"));
        addCheckRow(QStringLiteral("Microphone"), micStatus_, micBtn, QStringLiteral("Test microphone"));
        addCheckRow(QStringLiteral("Whisper (tiny.en)"), whisperStatus_, whisperDownloadBtn_, QStringLiteral("Download"));

        layout->addWidget(bodyLabel(
            QStringLiteral("Tip: phi3:mini and nomic-embed-text (semantic search) can be pulled from Settings ▸ AI Model at any time."),
            page));
        layout->addStretch();

        QObject::connect(ollamaPullBtn_, &QPushButton::clicked, this, [this]() { pullOllamaModel(); });
        QObject::connect(whisperDownloadBtn_, &QPushButton::clicked, this, [this]() { downloadWhisper(); });
        QObject::connect(micBtn, &QPushButton::clicked, this, [this]() { runMicTest(); });
        return addPage(page);
    }();

    // --- Page 3: Voice enrollment ---
    {
        auto* page = new QWizardPage(this);
        page->setTitle(QStringLiteral("Your voice"));
        page->setSubTitle(QStringLiteral("So “Hey Codebeat” responds to you, Sir — not just anyone."));
        auto* layout = new QVBoxLayout(page);
        layout->addWidget(bodyLabel(
            QStringLiteral("Enrolling records a short sample and builds your owner voice profile locally. "
                           "With voice identity on, critical voice commands require your voice match “voice enroll owner”."),
            page));
        auto* enrollBtn = pillButton(QStringLiteral("🎙 Enroll my voice as owner"), page);
        layout->addWidget(enrollBtn, 0, Qt::AlignLeft);
        layout->addWidget(bodyLabel(
            QStringLiteral("Clicking enroll closes this wizard and starts capture in Chat — speak naturally for a few seconds."),
            page));
        layout->addStretch();
        QObject::connect(enrollBtn, &QPushButton::clicked, this, [this]() {
            emit enrollVoiceRequested();
            accept();
        });
        addPage(page);
    }

    // --- Page 4: Face enrollment ---
    {
        auto* page = new QWizardPage(this);
        page->setTitle(QStringLiteral("Your face"));
        page->setSubTitle(QStringLiteral("Optional biometric unlock on the lock screen."));
        auto* layout = new QVBoxLayout(page);
        layout->addWidget(bodyLabel(
            QStringLiteral("Face enrollment captures a few frames from your webcam and stores descriptors locally "
                           "(data/processed/face_profile.*) — never uploaded anywhere. You can also unlock with a passkey instead."),
            page));
        auto* enrollBtn = pillButton(QStringLiteral("◎ Enroll my face"), page);
        layout->addWidget(enrollBtn, 0, Qt::AlignLeft);
        layout->addWidget(bodyLabel(
            QStringLiteral("Clicking enroll starts the camera flow in Chat. Skip this page if you prefer passkey unlock."),
            page));
        layout->addStretch();
        QObject::connect(enrollBtn, &QPushButton::clicked, this, [this]() {
            emit enrollFaceRequested();
            accept();
        });
        addPage(page);
    }

    // --- Page 5: Finish ---
    {
        auto* page = new QWizardPage(this);
        page->setTitle(QStringLiteral("All set, Sir"));
        auto* layout = new QVBoxLayout(page);
        layout->addWidget(bodyLabel(
            QStringLiteral("Codebeat is ready. Say “Hey Codebeat” any time, or open Chat and type a command — try: "
                           "“open terminal”, “what can you do”, or “search documents robot”."),
            page));
        standbyCheck_ = new QCheckBox(QStringLiteral("Enable wake-word standby listening"), page);
        standbyCheck_->setChecked(true);
        standbyCheck_->setStyleSheet(
            QString("QCheckBox { color: %1; font-family: 'Segoe UI'; font-size: 12px; }").arg(kTextPrimary));
        layout->addWidget(standbyCheck_);
        layout->addStretch();
        addPage(page);
    }

    connect(this, &QWizard::currentIdChanged, this, [this, checksId](int id) {
        if (id == checksId) {
            runOllamaCheck();
            runWhisperCheck();
        }
    });
}

bool SetupWizard::enableStandbyChecked() const {
    return standbyCheck_ != nullptr && standbyCheck_->isChecked();
}

QString SetupWizard::rootDir() const {
    QDir dir(QCoreApplication::applicationDirPath());
    for (int i = 0; i < 5; ++i) {
        if (QFileInfo::exists(dir.absoluteFilePath(QStringLiteral("voice_recognize.sh")))) {
            return dir.absolutePath();
        }
        if (!dir.cdUp()) {
            break;
        }
    }
    return QDir::currentPath();
}

QString SetupWizard::pythonBin() const {
    const QString root = rootDir();
    const QString local = root + QStringLiteral("/.venv/bin/python");
    if (QFileInfo::exists(local)) {
        return local;
    }
    const QString parent = QDir(root).absolutePath() + QStringLiteral("/../.venv/bin/python");
    if (QFileInfo::exists(parent)) {
        return parent;
    }
    return QStringLiteral("python3");
}

void SetupWizard::runOllamaCheck() {
    if (checkProc_ != nullptr) {
        return;
    }
    ollamaStatus_->setText(QStringLiteral("Checking Ollama…"));
    ollamaPullBtn_->setEnabled(false);
    auto* proc = new QProcess(this);
    checkProc_ = proc;
    QObject::connect(proc, &QProcess::finished, this, [this, proc](int code, QProcess::ExitStatus status) {
        checkProc_ = nullptr;
        proc->deleteLater();
        if (status != QProcess::NormalExit || code != 0) {
            ollamaStatus_->setText(QStringLiteral("✗ Ollama not running — install/serve Ollama, then retry"));
            return;
        }
        QStringList models;
        for (const auto& line : QString::fromUtf8(proc->readAllStandardOutput()).split('\n', Qt::SkipEmptyParts)) {
            const QString name = line.section(QLatin1Char(' '), 0, 0).trimmed();
            if (!name.isEmpty() && name != QStringLiteral("NAME")) {
                models.append(name);
            }
        }
        if (models.isEmpty()) {
            ollamaStatus_->setText(QStringLiteral("✗ Ollama running, no models — pull one (free)"));
            ollamaPullBtn_->setEnabled(true);
        } else {
            ollamaStatus_->setText(QStringLiteral("✓ ") + models.join(QStringLiteral(", ")));
        }
    });
    proc->start(QStringLiteral("ollama"), {QStringLiteral("list")});
}

void SetupWizard::pullOllamaModel() {
    ollamaStatus_->setText(QStringLiteral("Pulling qwen2.5:1.5b…"));
    ollamaPullBtn_->setEnabled(false);
    auto* proc = new QProcess(this);
    QObject::connect(proc, &QProcess::finished, this, [this, proc](int code, QProcess::ExitStatus status) {
        proc->deleteLater();
        if (status == QProcess::NormalExit && code == 0) {
            ollamaStatus_->setText(QStringLiteral("✓ Model ready"));
        } else {
            ollamaStatus_->setText(QStringLiteral("✗ Pull failed — check connection"));
            ollamaPullBtn_->setEnabled(true);
        }
    });
    proc->start(QStringLiteral("ollama"), {QStringLiteral("pull"), QStringLiteral("qwen2.5:1.5b")});
}

void SetupWizard::runWhisperCheck() {
    const QString cache = QDir::homePath() + QStringLiteral("/.cache/whisper/tiny.en.pt");
    if (QFileInfo::exists(cache)) {
        whisperStatus_->setText(QStringLiteral("✓ tiny.en downloaded"));
        whisperDownloadBtn_->setEnabled(false);
    } else {
        whisperStatus_->setText(QStringLiteral("✗ Not downloaded yet (75 MB, free)"));
        whisperDownloadBtn_->setEnabled(true);
    }
}

void SetupWizard::downloadWhisper() {
    whisperStatus_->setText(QStringLiteral("Downloading tiny.en…"));
    whisperDownloadBtn_->setEnabled(false);
    auto* proc = new QProcess(this);
    QObject::connect(proc, &QProcess::finished, this, [this, proc](int code, QProcess::ExitStatus status) {
        proc->deleteLater();
        if (status == QProcess::NormalExit && code == 0) {
            whisperStatus_->setText(QStringLiteral("✓ tiny.en ready"));
        } else {
            whisperStatus_->setText(QStringLiteral("✗ Download failed — check connection"));
            whisperDownloadBtn_->setEnabled(true);
        }
    });
    proc->start(pythonBin(),
                {QStringLiteral("-c"), QStringLiteral("import whisper; whisper.load_model('tiny.en')")});
}

void SetupWizard::runMicTest() {
    micStatus_->setText(QStringLiteral("Recording 3s — speak now, Sir…"));
    const QString pcmPath = QDir::tempPath() + QStringLiteral("/codebeat_mic_test.pcm");
    auto* proc = new QProcess(this);
    QObject::connect(proc, &QProcess::finished, this, [this, proc, pcmPath](int, QProcess::ExitStatus) {
        proc->deleteLater();
        auto* py = new QProcess(this);
        QObject::connect(py, &QProcess::finished, this, [this, py](int, QProcess::ExitStatus) {
            const QString out = QString::fromUtf8(py->readAllStandardOutput()).trimmed();
            py->deleteLater();
            bool ok = false;
            const double rms = out.toDouble(&ok);
            if (!ok) {
                micStatus_->setText(QStringLiteral("✗ Could not analyze recording"));
            } else if (rms > 0.002) {
                micStatus_->setText(QStringLiteral("✓ Microphone heard you (level %1)").arg(rms, 0, 'f', 3));
            } else {
                micStatus_->setText(QStringLiteral("… Very quiet — speak closer to the mic and retry"));
            }
        });
        py->start(pythonBin(),
                  {QStringLiteral("-c"),
                   QStringLiteral("import numpy as np,sys; d=np.frombuffer(open(sys.argv[1],'rb').read(),dtype=np.int16).astype(np.float32)/32768; "
                                  "print(f'{float(np.sqrt(np.mean(d*d))) if d.size else 0:.5f}')"),
                   pcmPath});
    });
    const QString script = QStringLiteral("command -v parec >/dev/null 2>&1 && (timeout 5 parec --format=s16le --rate=16000 --channels=1 --latency-msec=50 2>/dev/null | head -c 96000 > %1) "
                                          "|| (timeout 3 pw-record --rate 16000 --channels 1 --format s16 /tmp/codebeat_mic_test.wav >/dev/null 2>&1 && ffmpeg -v error -i /tmp/codebeat_mic_test.wav -f s16le -ac 1 -ar 16000 - > %1)")
                                       .arg(pcmPath);
    proc->start(QStringLiteral("bash"), {QStringLiteral("-lc"), script});
}
