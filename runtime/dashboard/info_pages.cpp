#include "runtime/dashboard/info_pages.hpp"

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QVBoxLayout>

#include "runtime/dashboard/theme.hpp"
#include "runtime/dashboard/toggle_switch.hpp"

using namespace codebeat::dashboard::theme;

SecurityPage::SecurityPage(QWidget* parent) : QWidget(parent) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);

    auto* card = new QFrame(this);
    card->setStyleSheet(cardFrame(QColor(kAccentCyan)));
    auto* cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(16, 14, 16, 14);
    cardLayout->setSpacing(10);

    auto* title = new QLabel("Security", card);
    title->setStyleSheet(panelTitleLabel());
    cardLayout->addWidget(title);

    summaryLabel_ = new QLabel("Loading safety policy...", card);
    summaryLabel_->setWordWrap(true);
    summaryLabel_->setStyleSheet(
        QString("color: %1; font-family: Monospace; font-size: 12px; border: none;").arg(kTextPrimary));
    cardLayout->addWidget(summaryLabel_);
    cardLayout->addStretch();
    layout->addWidget(card, 1);
}

void SecurityPage::setSummary(const QString& text) {
    summaryLabel_->setText(text);
}

LogsPage::LogsPage(QWidget* parent) : QWidget(parent) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto* card = new QFrame(this);
    card->setStyleSheet(cardFrame(QColor(kAccentCyan)));
    auto* cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(0, 0, 0, 0);
    cardLayout->setSpacing(0);

    auto* header = new QFrame(card);
    header->setStyleSheet(QString("QFrame { background-color: %1; border-bottom: 1px solid %2; }")
                               .arg(kBgPanelAlt, kBorder));
    auto* headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(14, 8, 10, 8);
    auto* title = new QLabel("Voice Command Log", header);
    title->setStyleSheet(panelTitleLabel());
    headerLayout->addWidget(title);
    headerLayout->addStretch();
    auto* refreshBtn = new QPushButton("Refresh", header);
    refreshBtn->setCursor(Qt::PointingHandCursor);
    refreshBtn->setStyleSheet(
        QString("QPushButton { background-color: %1; color: %2; border: 1px solid %3; border-radius: 6px; "
                "padding: 3px 12px; font-family: 'Segoe UI'; font-size: 10px; }"
                "QPushButton:hover { border: 1px solid %4; }")
            .arg(kBgInset, kTextPrimary, kBorder, kAccentCyan));
    headerLayout->addWidget(refreshBtn);
    cardLayout->addWidget(header);

    view_ = new QPlainTextEdit(card);
    view_->setReadOnly(true);
    view_->setStyleSheet(
        QString("QPlainTextEdit { background-color: transparent; color: %1; border: none; "
                "font-family: 'Monospace'; font-size: 11px; padding: 12px; }")
            .arg(kTextSecondary));
    cardLayout->addWidget(view_, 1);
    layout->addWidget(card, 1);

    QObject::connect(refreshBtn, &QPushButton::clicked, this, [this]() { emit refreshRequested(); });
}

void LogsPage::setLogText(const QString& text) {
    view_->setPlainText(text.isEmpty() ? "(log is empty)" : text);
    view_->verticalScrollBar()->setValue(view_->verticalScrollBar()->maximum());
}

SettingsPage::SettingsPage(QWidget* parent) : QWidget(parent) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);

    auto* card = new QFrame(this);
    card->setStyleSheet(cardFrame(QColor(kAccentCyan)));
    auto* cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(16, 14, 16, 14);
    cardLayout->setSpacing(12);

    auto* title = new QLabel("Settings", card);
    title->setStyleSheet(panelTitleLabel());
    cardLayout->addWidget(title);

    auto addToggleRow = [&](const QString& label, const QString& hint) {
        auto* row = new QHBoxLayout();
        auto* textCol = new QVBoxLayout();
        auto* nameLabel = new QLabel(label, card);
        nameLabel->setStyleSheet(
            QString("color: %1; font-family: 'Segoe UI'; font-size: 12px; font-weight: 600; border: none;")
                .arg(kTextPrimary));
        auto* hintLabel = new QLabel(hint, card);
        hintLabel->setStyleSheet(mutedLabel());
        textCol->addWidget(nameLabel);
        textCol->addWidget(hintLabel);
        row->addLayout(textCol, 1);
        auto* toggle = new ToggleSwitch(card);
        row->addWidget(toggle);
        cardLayout->addLayout(row);
        return toggle;
    };

    autoRefreshToggle_ = addToggleRow("Auto-refresh UI", "Periodically refresh the chat/voice badges");
    standbyToggle_ = addToggleRow("Voice standby listening", "Listen for the \"Codebeat\" wake word");

    auto* sep = new QFrame(card);
    sep->setFrameShape(QFrame::HLine);
    sep->setStyleSheet(QString("background-color: %1; max-height: 1px; border: none;").arg(kBorder));
    cardLayout->addWidget(sep);

    configLabel_ = new QLabel("Loading configuration...", card);
    configLabel_->setWordWrap(true);
    configLabel_->setStyleSheet(
        QString("color: %1; font-family: Monospace; font-size: 11px; border: none;").arg(kTextSecondary));
    cardLayout->addWidget(configLabel_);
    cardLayout->addStretch();
    layout->addWidget(card, 1);

    QObject::connect(autoRefreshToggle_, &ToggleSwitch::toggled, this,
                      [this](bool checked) { emit autoRefreshToggled(checked); });
    QObject::connect(standbyToggle_, &ToggleSwitch::toggled, this,
                      [this](bool checked) { emit standbyListeningToggled(checked); });
}

void SettingsPage::setConfigSummary(const QString& text) {
    configLabel_->setText(text);
}

void SettingsPage::setInitialToggleState(bool autoRefreshEnabled, bool standbyEnabled) {
    const QSignalBlocker b1(autoRefreshToggle_);
    const QSignalBlocker b2(standbyToggle_);
    autoRefreshToggle_->setChecked(autoRefreshEnabled);
    standbyToggle_->setChecked(standbyEnabled);
}
