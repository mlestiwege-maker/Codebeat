#include "runtime/dashboard/editor_panel.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QInputDialog>
#include <QProcess>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QShortcut>
#include <QTextStream>
#include <QVBoxLayout>

#include "runtime/dashboard/theme.hpp"

using namespace codebeat::dashboard::theme;

EditorPanel::EditorPanel(QWidget* parent) : QWidget(parent) {
    setStyleSheet(cardFrame());
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto* tabStrip = new QWidget(this);
    tabStrip->setStyleSheet(QString("background-color: %1; border-bottom: 1px solid %2;")
                                 .arg(kBgPanelAlt, kBorder));
    auto* tabLayout = new QHBoxLayout(tabStrip);
    tabLayout->setContentsMargins(12, 6, 8, 6);
    tabLayout->setSpacing(8);

    auto* title = new QLabel("Editor", tabStrip);
    title->setStyleSheet(panelTitleLabel());
    tabLayout->addWidget(title);

    dirtyDot_ = new QLabel(tabStrip);
    dirtyDot_->setFixedSize(8, 8);
    dirtyDot_->setVisible(false);
    tabLayout->addWidget(dirtyDot_);

    pathLabel_ = new QLabel("No file open — pick one from Files", tabStrip);
    pathLabel_->setStyleSheet(mutedLabel());
    tabLayout->addWidget(pathLabel_, 1);

    saveBtn_ = new QPushButton("Save", tabStrip);
    saveBtn_->setEnabled(false);
    saveBtn_->setCursor(Qt::PointingHandCursor);
    saveBtn_->setStyleSheet(
        QString("QPushButton { background-color: %1; color: %2; border: 1px solid %3; border-radius: 6px; "
                "padding: 3px 12px; font-family: 'Segoe UI'; font-size: 10px; }"
                "QPushButton:hover:!disabled { border: 1px solid %4; }"
                "QPushButton:disabled { color: %5; }")
            .arg(kBgInset, kTextPrimary, kBorder, kAccentCyan, kTextMuted));
    tabLayout->addWidget(saveBtn_);
    layout->addWidget(tabStrip);

    editor_ = new QPlainTextEdit(this);
    editor_->setReadOnly(true);
    editor_->setPlaceholderText("Select a file in the Files panel to edit it here.");
    editor_->setStyleSheet(
        QString("QPlainTextEdit { background-color: transparent; color: %1; border: none; "
                "font-family: 'Monospace'; font-size: 12px; padding: 12px; }")
            .arg(kTextPrimary));
    layout->addWidget(editor_, 1);

    // --- Git bar: repo branch/status + Diff/Stage/Commit/Pull/Push ---
    {
        auto* gitBar = new QWidget(this);
        gitBar->setStyleSheet(
            QString("background-color: %1; border-top: 1px solid %2;").arg(kBgPanelAlt, kBorder));
        auto* gitLayout = new QHBoxLayout(gitBar);
        gitLayout->setContentsMargins(12, 6, 12, 6);
        gitLayout->setSpacing(8);

        auto* gitTitle = new QLabel(QStringLiteral("Git"), gitBar);
        gitTitle->setStyleSheet(panelTitleLabel());
        gitLayout->addWidget(gitTitle);

        gitBranchLabel_ = new QLabel(QStringLiteral("No repo"), gitBar);
        gitBranchLabel_->setStyleSheet(mutedLabel());
        gitLayout->addWidget(gitBranchLabel_, 1);

        auto makeGitBtn = [&](const QString& text) {
            auto* btn = new QPushButton(text, gitBar);
            btn->setCursor(Qt::PointingHandCursor);
            btn->setEnabled(false);
            btn->setStyleSheet(
                QString("QPushButton { background-color: %1; color: %2; border: 1px solid %3; border-radius: 8px; padding: 4px 12px; font-family: 'Segoe UI'; font-size: 11px; font-weight: 600; }"
                        "QPushButton:hover:!disabled { border: 1px solid %4; color: %5; }"
                        "QPushButton:disabled { color: %6; }")
                    .arg(kBgInset, kTextPrimary, kBorder, kAccentCyan, kAccentCyan, kTextMuted));
            gitLayout->addWidget(btn);
            gitButtons_.append(btn);
            return btn;
        };
        auto* diffBtn = makeGitBtn(QStringLiteral("Diff"));
        auto* stageBtn = makeGitBtn(QStringLiteral("Stage all"));
        auto* commitBtn = makeGitBtn(QStringLiteral("Commit"));
        auto* pullBtn = makeGitBtn(QStringLiteral("Pull"));
        auto* pushBtn = makeGitBtn(QStringLiteral("Push"));

        layout->addWidget(gitBar);

        gitOutput_ = new QPlainTextEdit(this);
        gitOutput_->setReadOnly(true);
        gitOutput_->setFixedHeight(130);
        gitOutput_->setVisible(false);
        gitOutput_->setPlaceholderText(QStringLiteral("Git output will appear here"));
        gitOutput_->setStyleSheet(
            QString("QPlainTextEdit { background-color: rgba(9,16,30,205); color: %1; border: none; border-top: 1px solid %2; font-family: 'Monospace'; font-size: 11px; padding: 8px 12px; }")
                .arg(kTextPrimary, kBorder));
        layout->addWidget(gitOutput_);

        QObject::connect(diffBtn, &QPushButton::clicked, this,
                         [this]() { runGitCommand({QStringLiteral("diff")}, QStringLiteral("Diff")); });
        QObject::connect(stageBtn, &QPushButton::clicked, this,
                         [this]() { runGitCommand({QStringLiteral("add"), QStringLiteral("-A")}, QStringLiteral("Stage all")); });
        QObject::connect(commitBtn, &QPushButton::clicked, this, [this]() {
            bool ok = false;
            const QString msg = QInputDialog::getText(this, QStringLiteral("Commit"), QStringLiteral("Commit message:"),
                                                      QLineEdit::Normal, {}, &ok);
            if (ok && !msg.trimmed().isEmpty()) {
                runGitCommand({QStringLiteral("commit"), QStringLiteral("-a"), QStringLiteral("-m"), msg.trimmed()},
                              QStringLiteral("Commit"));
            }
        });
        QObject::connect(pullBtn, &QPushButton::clicked, this,
                         [this]() { runGitCommand({QStringLiteral("pull")}, QStringLiteral("Pull")); });
        QObject::connect(pushBtn, &QPushButton::clicked, this,
                         [this]() { runGitCommand({QStringLiteral("push")}, QStringLiteral("Push")); });
    }

    QObject::connect(saveBtn_, &QPushButton::clicked, this, &EditorPanel::saveFile);
    QObject::connect(editor_, &QPlainTextEdit::textChanged, this, [this]() {
        if (!currentPath_.isEmpty()) {
            setDirty(true);
        }
    });

    auto* saveShortcut = new QShortcut(QKeySequence::Save, this);
    QObject::connect(saveShortcut, &QShortcut::activated, this, &EditorPanel::saveFile);
}

void EditorPanel::openFile(const QString& absolutePath) {
    QFile file(absolutePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        pathLabel_->setText("Couldn't open " + absolutePath);
        return;
    }
    const QFileInfo info(absolutePath);
    if (info.size() > 5 * 1024 * 1024) {
        pathLabel_->setText(absolutePath + " is too large to edit here (>5MB)");
        return;
    }

    QTextStream in(&file);
    editor_->setPlainText(in.readAll());
    editor_->setReadOnly(false);
    currentPath_ = absolutePath;
    pathLabel_->setText(absolutePath);
    pathLabel_->setStyleSheet(
        QString("color: %1; font-family: Monospace; font-size: 10px;").arg(kTextSecondary));
    setDirty(false);
    refreshGitInfo();
}

void EditorPanel::refreshGitInfo() {
    gitRoot_.clear();
    auto setGitEnabled = [this](bool on) {
        for (auto* btn : gitButtons_) {
            btn->setEnabled(on);
        }
    };
    if (currentPath_.isEmpty()) {
        gitBranchLabel_->setText(QStringLiteral("No repo"));
        setGitEnabled(false);
        return;
    }
    QDir dir(QFileInfo(currentPath_).absolutePath());
    while (!dir.exists(QStringLiteral(".git")) && !dir.isRoot()) {
        if (!dir.cdUp()) {
            break;
        }
    }
    if (!dir.exists(QStringLiteral(".git"))) {
        gitBranchLabel_->setText(QStringLiteral("Not a git repo"));
        setGitEnabled(false);
        if (gitOutput_ != nullptr) {
            gitOutput_->setVisible(false);
        }
        return;
    }
    gitRoot_ = dir.absolutePath();
    setGitEnabled(true);

    auto* proc = new QProcess(this);
    QObject::connect(proc, &QProcess::finished, this, [this, proc](int, QProcess::ExitStatus) {
        const QString out = QString::fromUtf8(proc->readAllStandardOutput());
        proc->deleteLater();
        const auto lines = out.split('\n', Qt::SkipEmptyParts);
        QString branch = QStringLiteral("detached HEAD");
        int changed = 0;
        for (const auto& line : lines) {
            if (line.startsWith(QStringLiteral("## "))) {
                branch = line.mid(3).section(QStringLiteral("..."), 0, 0).trimmed();
            } else {
                ++changed;
            }
        }
        gitBranchLabel_->setText(QStringLiteral("⎇ %1 • %2")
                                     .arg(branch.isEmpty() ? QStringLiteral("detached HEAD") : branch,
                                          changed > 0 ? QStringLiteral("%1 changed").arg(changed)
                                                       : QStringLiteral("clean")));
    });
    proc->start(QStringLiteral("git"),
                {QStringLiteral("-C"), gitRoot_, QStringLiteral("status"),
                 QStringLiteral("--porcelain"), QStringLiteral("--branch")});
}

void EditorPanel::runGitCommand(const QStringList& args, const QString& label) {
    if (gitRoot_.isEmpty()) {
        return;
    }
    gitOutput_->setVisible(true);
    gitOutput_->appendPlainText(QStringLiteral("▶ ") + label + QStringLiteral("…"));
    auto* proc = new QProcess(this);
    QObject::connect(proc, &QProcess::finished, this, [this, proc, label](int code, QProcess::ExitStatus status) {
        const QString out = QString::fromUtf8(proc->readAllStandardOutput() + proc->readAllStandardError()).trimmed();
        gitOutput_->appendPlainText(out.isEmpty() ? QStringLiteral("(no output)") : out.left(8000));
        if (status != QProcess::NormalExit || code != 0) {
            gitOutput_->appendPlainText(QStringLiteral("(exit %1)").arg(code));
        }
        proc->deleteLater();
        refreshGitInfo();
    });
    QStringList full{QStringLiteral("-C"), gitRoot_};
    full += args;
    proc->start(QStringLiteral("git"), full);
}

void EditorPanel::saveFile() {
    if (currentPath_.isEmpty() || !dirty_) {
        return;
    }
    QFile file(currentPath_);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        return;
    }
    QTextStream out(&file);
    out << editor_->toPlainText();
    setDirty(false);
}

void EditorPanel::setDirty(bool dirty) {
    dirty_ = dirty;
    saveBtn_->setEnabled(dirty);
    dirtyDot_->setVisible(dirty);
    if (dirty) {
        dirtyDot_->setStyleSheet(QString("background-color: %1; border-radius: 4px;").arg(kAccentOrange));
    }
}
