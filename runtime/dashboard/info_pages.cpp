#include "runtime/dashboard/info_pages.hpp"

#include <QComboBox>
#include <QFrame>
#include <QPushButton>
#include <QApplication>
#include <QLineEdit>
#include <QScrollArea>
#include <QClipboard>
#include <QSpinBox>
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


namespace {
QString pillButtonStyle() {
    return QStringLiteral(
        "QPushButton { background-color: rgba(2,132,199,160); color: #ffffff; border: 1px solid rgba(56,189,248,130);"
        " border-radius: 9px; padding: 6px 14px; font-family: 'Segoe UI'; font-size: 11px; font-weight: 600; }"
        "QPushButton:hover { background-color: rgba(2,160,220,190); }"
        "QPushButton:disabled { background-color: rgba(30,41,59,180); color: #64748b; }");
}
QString pillSecondaryStyle() {
    return QStringLiteral(
        "QPushButton { background-color: rgba(255,255,255,14); color: #c3d4e8; border: 1px solid rgba(255,255,255,42);"
        " border-radius: 9px; padding: 6px 14px; font-family: 'Segoe UI'; font-size: 11px; font-weight: 600; }"
        "QPushButton:hover { background-color: rgba(255,255,255,30); color: #ffffff; }"
        "QPushButton:disabled { background-color: rgba(30,41,59,180); color: #64748b; }");
}
}  // namespace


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
    worklogToggle_ = addToggleRow("Screen worklog", "Journal active window + screen text every 5 min (local only, off by default)");
    syncToggle_ = addToggleRow("Phone companion server", "Serve chat sync for the Android app on your local network");
    focusToggle_ = addToggleRow("Focus mode", "Hold notification badges while focusing (history still recorded)");


    // --- Full settings groups (model / mic / whisper / TTS), persisted to .env ---
    const QString comboStyle =
        QString("QComboBox {"
                "  background-color: %1; color: %2; border: 1px solid %3; border-radius: 8px;"
                "  padding: 5px 10px; font-family: 'Segoe UI'; font-size: 12px;"
                "}"
                "QComboBox::drop-down { border: none; width: 22px; }"
                "QComboBox QAbstractItemView { background-color: %1; color: %2; selection-background-color: #123a52; }")
            .arg(kBgInset, kTextPrimary, kBorder);
    auto addGroupTitle = [&](const QString& text) {
        auto* label = new QLabel(text, card);
        label->setStyleSheet(
            QString("color: %1; font-family: 'Segoe UI'; font-size: 11px; font-weight: 700; border: none; margin-top: 4px;")
                .arg(kAccentCyan));
        cardLayout->addWidget(label);
    };
    auto addComboRow = [&](const QString& labelText, QComboBox*& comboOut, const QStringList& items) {
        auto* row = new QHBoxLayout();
        row->setSpacing(10);
        auto* label = new QLabel(labelText, card);
        label->setFixedWidth(170);
        label->setStyleSheet(
            QString("color: %1; font-family: 'Segoe UI'; font-size: 12px; border: none;")
                .arg(kTextSecondary));
        comboOut = new QComboBox(card);
        comboOut->addItems(items);
        comboOut->setStyleSheet(comboStyle);
        row->addWidget(label);
        row->addWidget(comboOut, 1);
        cardLayout->addLayout(row);
        return comboOut;
    };

    auto* sepAi = new QFrame(card);
    sepAi->setFrameShape(QFrame::HLine);
    sepAi->setStyleSheet(QString("background-color: %1; max-height: 1px; border: none;").arg(kBorder));
    cardLayout->addWidget(sepAi);

    addGroupTitle(QStringLiteral("AI MODEL (OLLAMA)"));
    addComboRow(QStringLiteral("Model"), modelCombo_, {});
    QObject::connect(modelCombo_, &QComboBox::currentTextChanged, this,
                     [this](const QString& t) { if (!t.isEmpty()) emit ollamaModelChanged(t); });

    addGroupTitle(QStringLiteral("VOICE INPUT"));
    addComboRow(QStringLiteral("Microphone"), micCombo_, {QStringLiteral("default")});
    QObject::connect(micCombo_, &QComboBox::currentTextChanged, this,
                     [this](const QString& t) { if (!t.isEmpty()) emit pulseSourceChanged(t); });

    {
        auto* whisperRow = new QHBoxLayout();
        whisperRow->setSpacing(10);
        auto* whisperLabel = new QLabel(QStringLiteral("Whisper model"), card);
        whisperLabel->setFixedWidth(170);
        whisperLabel->setStyleSheet(
            QString("color: %1; font-family: 'Segoe UI'; font-size: 12px; border: none;")
                .arg(kTextSecondary));
        whisperRow->addWidget(whisperLabel);
        whisperCombo_ = new QComboBox(card);
        whisperCombo_->addItems({QStringLiteral("tiny.en"), QStringLiteral("base.en"),
                                  QStringLiteral("small.en"), QStringLiteral("medium.en")});
        whisperCombo_->setStyleSheet(comboStyle);
        whisperRow->addWidget(whisperCombo_, 1);
        whisperDownloadBtn_ = new QPushButton(QStringLiteral("Download"), card);
        whisperDownloadBtn_->setCursor(Qt::PointingHandCursor);
        whisperDownloadBtn_->setStyleSheet(
            QString("QPushButton { background-color: rgba(2,132,199,160); color: #ffffff; border: 1px solid rgba(56,189,248,130); border-radius: 8px; padding: 5px 12px; font-family: 'Segoe UI'; font-size: 11px; font-weight: 600; }"
                    "QPushButton:hover { background-color: rgba(2,160,220,190); }"
                    "QPushButton:disabled { background-color: rgba(30,41,59,180); color: #64748b; }"));
        whisperRow->addWidget(whisperDownloadBtn_);
        cardLayout->addLayout(whisperRow);
        whisperStatusLabel_ = new QLabel(card);
        whisperStatusLabel_->setStyleSheet(mutedLabel());
        cardLayout->addWidget(whisperStatusLabel_);
        QObject::connect(whisperCombo_, &QComboBox::currentTextChanged, this,
                         [this](const QString& t) { if (!t.isEmpty()) emit whisperModelChanged(t); });
        QObject::connect(whisperDownloadBtn_, &QPushButton::clicked, this, [this]() {
            emit whisperDownloadRequested(whisperCombo_->currentText());
        });
    }

    addGroupTitle(QStringLiteral("SPEECH OUTPUT (TTS)"));
    addComboRow(QStringLiteral("Engine"), ttsEngineCombo_,
                {QStringLiteral("auto"), QStringLiteral("piper"), QStringLiteral("spd-say"),
                 QStringLiteral("espeak-ng"), QStringLiteral("espeak")});
    QObject::connect(ttsEngineCombo_, &QComboBox::currentTextChanged, this,
                     [this](const QString& t) { emit ttsEngineChanged(t); });

    addComboRow(QStringLiteral("Voice"), ttsVoiceCombo_,
                {QStringLiteral("en-gb"), QStringLiteral("en-us"), QStringLiteral("en-au"), QStringLiteral("en-in")});
    ttsVoiceCombo_->setEditable(true);
    QObject::connect(ttsVoiceCombo_, &QComboBox::currentTextChanged, this,
                     [this](const QString& t) { if (!t.isEmpty()) emit ttsVoiceChanged(t); });

    addComboRow(QStringLiteral("Style"), ttsStyleCombo_,
                {QStringLiteral("default"), QStringLiteral("calm"), QStringLiteral("warm"),
                 QStringLiteral("clear"), QStringLiteral("broadcast")});
    QObject::connect(ttsStyleCombo_, &QComboBox::currentTextChanged, this,
                     [this](const QString& t) { emit ttsStyleChanged(t); });

    {
        auto* rateRow = new QHBoxLayout();
        rateRow->setSpacing(10);
        auto* rateLabel = new QLabel(QStringLiteral("Rate (80–260)"), card);
        rateLabel->setFixedWidth(170);
        rateLabel->setStyleSheet(
            QString("color: %1; font-family: 'Segoe UI'; font-size: 12px; border: none;")
                .arg(kTextSecondary));
        rateRow->addWidget(rateLabel);
        ttsRateSpin_ = new QSpinBox(card);
        ttsRateSpin_->setRange(80, 260);
        ttsRateSpin_->setStyleSheet(
            QString("QSpinBox { background-color: %1; color: %2; border: 1px solid %3; border-radius: 8px; padding: 5px 10px; font-family: 'Segoe UI'; font-size: 12px; }"
                    "QSpinBox::up-button, QSpinBox::down-button { width: 20px; border: none; }")
                .arg(kBgInset, kTextPrimary, kBorder));
        rateRow->addWidget(ttsRateSpin_, 1);
        cardLayout->addLayout(rateRow);
        QObject::connect(ttsRateSpin_, &QSpinBox::valueChanged, this,
                         [this](int v) { emit ttsRateChanged(v); });
    }

    addGroupTitle(QStringLiteral("APPEARANCE"));
    {
        auto* combo = addComboRow(QStringLiteral("Backdrop"), themeCombo_, {});
        themeCombo_->addItem(QStringLiteral("Dusk City"), QStringLiteral("dusk"));
        themeCombo_->addItem(QStringLiteral("Day Sky"), QStringLiteral("day"));
        themeCombo_->addItem(QStringLiteral("Night Space"), QStringLiteral("night"));
        themeCombo_->addItem(QStringLiteral("Aurora"), QStringLiteral("aurora"));
        (void)combo;
        QObject::connect(themeCombo_, &QComboBox::currentTextChanged, this, [this](const QString&) {
            emit themeSceneChanged(themeCombo_->currentData().toString());
        });
        auto* wizardBtn = new QPushButton(QStringLiteral("🧙 Run setup wizard"), card);
        wizardBtn->setCursor(Qt::PointingHandCursor);
        wizardBtn->setStyleSheet(pillSecondaryStyle());
        QObject::connect(wizardBtn, &QPushButton::clicked, this,
                         [this]() { emit setupWizardRequested(); });
        cardLayout->addWidget(wizardBtn, 0, Qt::AlignLeft);
    }

    addGroupTitle(QStringLiteral("DOCUMENT SEARCH (SEMANTIC)"));
    semanticStatusLabel_ = new QLabel(QStringLiteral("Checking index…"), card);
    semanticStatusLabel_->setStyleSheet(mutedLabel());
    semanticStatusLabel_->setWordWrap(true);
    cardLayout->addWidget(semanticStatusLabel_);
    {
        auto* semRow = new QHBoxLayout();
        semRow->setSpacing(8);
        semanticRebuildBtn_ = new QPushButton(QStringLiteral("Rebuild index"), card);
        semanticRebuildBtn_->setCursor(Qt::PointingHandCursor);
        semanticRebuildBtn_->setStyleSheet(pillButtonStyle());
        QObject::connect(semanticRebuildBtn_, &QPushButton::clicked, this,
                         [this]() { emit semanticIndexRequested(); });
        semRow->addWidget(semanticRebuildBtn_);
        semanticPullBtn_ = new QPushButton(QStringLiteral("Pull embedding model (274 MB, free)"), card);
        semanticPullBtn_->setCursor(Qt::PointingHandCursor);
        semanticPullBtn_->setStyleSheet(pillSecondaryStyle());
        QObject::connect(semanticPullBtn_, &QPushButton::clicked, this,
                         [this]() { emit semanticPullRequested(); });
        semRow->addWidget(semanticPullBtn_);
        semRow->addStretch();
        cardLayout->addLayout(semRow);
    }

    addGroupTitle(QStringLiteral("PHONE COMPANION (ANDROID)"));
    syncAddrLabel_ = new QLabel(QStringLiteral("Starting…"), card);
    syncAddrLabel_->setStyleSheet(
        QString("color: %1; font-family: Monospace; font-size: 11px; border: none; background: transparent;")
            .arg(kTextSecondary));
    cardLayout->addWidget(syncAddrLabel_);
    {
        auto* tokenRow = new QHBoxLayout();
        tokenRow->setSpacing(8);
        auto* tokenLabel = new QLabel(QStringLiteral("Pairing token"), card);
        tokenLabel->setFixedWidth(170);
        tokenLabel->setStyleSheet(
            QString("color: %1; font-family: 'Segoe UI'; font-size: 12px; border: none; background: transparent;")
                .arg(kTextSecondary));
        tokenRow->addWidget(tokenLabel);
        syncTokenEdit_ = new QLineEdit(card);
        syncTokenEdit_->setReadOnly(true);
        syncTokenEdit_->setStyleSheet(
            QString("QLineEdit { background-color: rgba(13,20,32,220); color: %1; border: 1px solid rgba(255,255,255,36); border-radius: 8px; padding: 5px 10px; font-family: Monospace; font-size: 11px; }")
                .arg(kTextPrimary));
        tokenRow->addWidget(syncTokenEdit_, 1);
        auto* copyBtn = new QPushButton(QStringLiteral("Copy"), card);
        copyBtn->setCursor(Qt::PointingHandCursor);
        copyBtn->setStyleSheet(pillSecondaryStyle());
        QObject::connect(copyBtn, &QPushButton::clicked, this, [this]() {
            if (syncTokenEdit_ != nullptr) {
                QApplication::clipboard()->setText(syncTokenEdit_->text());
            }
        });
        tokenRow->addWidget(copyBtn);
        cardLayout->addLayout(tokenRow);
    }
    {
        auto* hint = new QLabel(QStringLiteral("On your phone: open the Codebeat companion, enter this address + token, tap Connect."), card);
        hint->setWordWrap(true);
        hint->setStyleSheet(mutedLabel());
        cardLayout->addWidget(hint);
    }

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

    // The settings card outgrew the page height (toggles + groups + phone
    // card): without scrolling, Qt compresses rows and text gets sliced
    // vertically. Scroll instead, keeping natural row heights.
    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setStyleSheet(QStringLiteral("QScrollArea { border: none; background: transparent; }"));
    scroll->setWidget(card);
    layout->addWidget(scroll, 1);

    QObject::connect(autoRefreshToggle_, &ToggleSwitch::toggled, this,
                      [this](bool checked) { emit autoRefreshToggled(checked); });
    QObject::connect(standbyToggle_, &ToggleSwitch::toggled, this,
                      [this](bool checked) { emit standbyListeningToggled(checked); });
    QObject::connect(worklogToggle_, &ToggleSwitch::toggled, this,
                      [this](bool checked) { emit worklogToggled(checked); });
    QObject::connect(syncToggle_, &ToggleSwitch::toggled, this,
                      [this](bool checked) { emit syncToggled(checked); });
    QObject::connect(focusToggle_, &ToggleSwitch::toggled, this,
                      [this](bool checked) { emit focusToggled(checked); });
}

void SettingsPage::setConfigSummary(const QString& text) {
    configLabel_->setText(text);
}

void SettingsPage::setInitialToggleState(bool autoRefreshEnabled, bool standbyEnabled, bool worklogEnabled) {
    const QSignalBlocker b1(autoRefreshToggle_);
    const QSignalBlocker b2(standbyToggle_);
    const QSignalBlocker b3(worklogToggle_);
    autoRefreshToggle_->setChecked(autoRefreshEnabled);
    standbyToggle_->setChecked(standbyEnabled);
    if (worklogToggle_ != nullptr) {
        worklogToggle_->setChecked(worklogEnabled);
    }
}

void SettingsPage::setThemeScene(const QString& sceneKey) {
    if (themeCombo_ == nullptr) {
        return;
    }
    themeCombo_->blockSignals(true);
    const int idx = themeCombo_->findData(sceneKey);
    themeCombo_->setCurrentIndex(idx >= 0 ? idx : 0);
    themeCombo_->blockSignals(false);
}

void SettingsPage::setAiModels(const QStringList& models, const QString& current) {
    if (modelCombo_ == nullptr) {
        return;
    }
    modelCombo_->blockSignals(true);
    modelCombo_->clear();
    modelCombo_->addItems(models);
    if (modelCombo_->findText(current) < 0 && !current.isEmpty()) {
        modelCombo_->insertItem(0, current);
    }
    modelCombo_->setCurrentText(current);
    modelCombo_->blockSignals(false);
}

void SettingsPage::setMicSources(const QStringList& sources, const QString& current) {
    if (micCombo_ == nullptr) {
        return;
    }
    micCombo_->blockSignals(true);
    micCombo_->clear();
    micCombo_->addItems(sources);
    if (micCombo_->findText(current) < 0 && !current.isEmpty()) {
        micCombo_->insertItem(0, current);
    }
    micCombo_->setCurrentText(current.isEmpty() ? QStringLiteral("default") : current);
    micCombo_->blockSignals(false);
}

void SettingsPage::setWhisperModel(const QString& model) {
    if (whisperCombo_ == nullptr) {
        return;
    }
    whisperCombo_->blockSignals(true);
    whisperCombo_->setCurrentText(model.isEmpty() ? QStringLiteral("tiny.en") : model);
    whisperCombo_->blockSignals(false);
}

void SettingsPage::setTtsSettings(const QString& engine, const QString& voice, const QString& style, int rate) {
    auto setCombo = [](QComboBox* combo, const QString& value) {
        if (combo == nullptr) {
            return;
        }
        combo->blockSignals(true);
        if (!value.isEmpty() && combo->findText(value) < 0) {
            combo->insertItem(0, value);
        }
        combo->setCurrentText(value);
        combo->blockSignals(false);
    };
    setCombo(ttsEngineCombo_, engine);
    setCombo(ttsVoiceCombo_, voice);
    setCombo(ttsStyleCombo_, style);
    if (ttsRateSpin_ != nullptr) {
        ttsRateSpin_->blockSignals(true);
        ttsRateSpin_->setValue(rate);
        ttsRateSpin_->blockSignals(false);
    }
}

void SettingsPage::setSemanticStatus(const QString& text, bool busy) {
    if (semanticStatusLabel_ != nullptr) {
        semanticStatusLabel_->setText(text);
    }
    if (semanticRebuildBtn_ != nullptr) {
        semanticRebuildBtn_->setEnabled(!busy);
    }
    if (semanticPullBtn_ != nullptr) {
        semanticPullBtn_->setEnabled(!busy);
    }
}

void SettingsPage::setWhisperStatus(const QString& text, bool busy) {
    if (whisperStatusLabel_ != nullptr) {
        whisperStatusLabel_->setText(text);
    }
    if (whisperDownloadBtn_ != nullptr) {
        whisperDownloadBtn_->setEnabled(!busy);
    }
}

void SettingsPage::setSyncInfo(const QString& address, const QString& token) {
    if (syncAddrLabel_ != nullptr) {
        syncAddrLabel_->setText(address);
    }
    if (syncTokenEdit_ != nullptr) {
        syncTokenEdit_->setText(token);
    }
}

void SettingsPage::setSyncEnabled(bool enabled) {
    if (syncToggle_ != nullptr) {
        const QSignalBlocker blocker(syncToggle_);
        syncToggle_->setChecked(enabled);
    }
}

void SettingsPage::setFocusMode(bool enabled) {
    if (focusToggle_ != nullptr) {
        const QSignalBlocker blocker(focusToggle_);
        focusToggle_->setChecked(enabled);
    }
}
