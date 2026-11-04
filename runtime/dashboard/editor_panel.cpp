#include "runtime/dashboard/editor_panel.hpp"

#include <QFile>
#include <QFileInfo>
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
