#include "runtime/dashboard/bottom_panels.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLayoutItem>
#include <QPushButton>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>
#include <vector>

#include "runtime/dashboard/theme.hpp"
#include "runtime/dashboard/toggle_switch.hpp"

using namespace codebeat::dashboard::theme;

namespace {

QHBoxLayout* makePanelHeader(QWidget* panel, QVBoxLayout* panelLayout, const QString& title,
                              const QString& linkText) {
    auto* header = new QHBoxLayout();
    auto* titleLabel = new QLabel(title, panel);
    titleLabel->setStyleSheet(panelTitleLabel());
    header->addWidget(titleLabel);
    header->addStretch();
    if (!linkText.isEmpty()) {
        auto* link = new QLabel(linkText, panel);
        link->setStyleSheet(panelLinkLabel());
        header->addWidget(link);
    }
    panelLayout->addLayout(header);
    return header;
}

QLabel* iconBadge(QWidget* parent, const QString& themeIcon, QStyle::StandardPixmap fallback,
                   const QColor& tint) {
    auto* icon = new QLabel(parent);
    icon->setPixmap(themedIcon(themeIcon, fallback).pixmap(14, 14));
    icon->setFixedSize(20, 20);
    icon->setAlignment(Qt::AlignCenter);
    icon->setStyleSheet(QString("background-color: rgba(%1,%2,%3,35); border-radius: 12px; border: none;")
                             .arg(tint.red())
                             .arg(tint.green())
                             .arg(tint.blue()));
    return icon;
}

void clearLayout(QLayout* layout) {
    while (auto* item = layout->takeAt(0)) {
        if (auto* w = item->widget()) {
            w->deleteLater();
        } else if (auto* childLayout = item->layout()) {
            clearLayout(childLayout);
        }
        delete item;
    }
}

QString workflowsStatePath() {
    const QString appDir = QCoreApplication::applicationDirPath();
    QDir d(appDir);
    d.cdUp();
    return d.absoluteFilePath("data/processed/workflows.json");
}

}  // namespace

QuickActionsPanel::QuickActionsPanel(QWidget* parent) : QWidget(parent) {
    setStyleSheet(cardFrame(QColor(kBorder)));
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 10, 12, 10);
    layout->setSpacing(10);
    makePanelHeader(this, layout, "Quick Actions", "");

    struct Action {
        QString label;  // "\n" marks the mockup's two-line wrap
        QString icon;
        QStyle::StandardPixmap fallback;
        QString command;  // empty => special signal below
    };
    const std::vector<Action> actions = {
        {"Open VS\nCode", "applications-development", QStyle::SP_DesktopIcon, "open vs code"},
        {"Open\nChrome", "internet-web-browser", QStyle::SP_DriveNetIcon, "open chrome"},
        {"Terminal", "utilities-terminal", QStyle::SP_ComputerIcon, "open terminal"},
        {"Search\nWeb", "edit-find", QStyle::SP_FileDialogContentsView, "search web"},
        {"Take\nScreenshot", "camera-photo", QStyle::SP_DesktopIcon, "take screenshot"},
        {"System\nClean", "edit-clear", QStyle::SP_DialogResetButton, "refresh app"},
        {"Lock\nScreen", "system-lock-screen", QStyle::SP_DialogApplyButton, "lock"},
        {"Voice\nCommand", "audio-input-microphone", QStyle::SP_MediaVolume, "__voice__"},
        {"Open\nFiles", "folder-open", QStyle::SP_DirOpenIcon, "open downloads folder"},
        {"Run\nCommand", "utilities-terminal", QStyle::SP_ComputerIcon, "__run__"},
        {"System\nInfo", "dialog-information", QStyle::SP_MessageBoxInformation, "status"},
        {"More\nTools", "applications-other", QStyle::SP_FileDialogDetailedView, "help"},
    };

    auto* grid = new QGridLayout();
    grid->setSpacing(6);
    for (int i = 0; i < static_cast<int>(actions.size()); ++i) {
        const auto& action = actions[i];
        auto* btn = new QToolButton(this);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setIcon(themedIcon(action.icon, action.fallback));
        btn->setIconSize(QSize(16, 16));
        btn->setText(action.label);
        btn->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        btn->setFixedHeight(44);
        btn->setStyleSheet(
            QString("QToolButton {"
                    "  background-color: %1;"
                    "  color: %2;"
                    "  border: 1px solid %3;"
                    "  border-radius: 8px;"
                    "  font-family: 'Segoe UI';"
                    "  font-size: 8px;"
                    "}"
                    "QToolButton:hover { border: 1px solid %4; }")
                .arg(kBgInset, kTextSecondary, kBorder,
                     kAccentCyan));
        grid->addWidget(btn, i / 4, i % 4);

        if (action.command == "__voice__") {
            QObject::connect(btn, &QToolButton::clicked, this,
                              [this]() { emit voiceCommandRequested(); });
        } else if (action.command == "__run__") {
            QObject::connect(btn, &QToolButton::clicked, this,
                              [this]() { emit runCommandRequested(); });
        } else {
            const QString command = action.command;
            QObject::connect(btn, &QToolButton::clicked, this,
                              [this, command]() { emit quickActionTriggered(command); });
        }
    }
    layout->addLayout(grid);
}

namespace {
struct WorkflowDef {
    QString id;
    QString icon;
    QStyle::StandardPixmap fallback;
    QColor tint;
    QString title;
    QString subtitle;
    bool defaultOn;
};

const std::vector<WorkflowDef>& workflowDefs() {
    static const std::vector<WorkflowDef> defs = {
        {"start_coding", "media-playback-start", QStyle::SP_MediaPlay, QColor(kAccentGreen),
         "Start Coding Session", "VS Code, Chrome, Terminal", true},
        {"daily_check", "utilities-system-monitor", QStyle::SP_ComputerIcon, QColor(kAccentBlue),
         "Daily System Check", "Battery, processes, status", true},
        {"backup_workspace", "drive-harddisk", QStyle::SP_DriveHDIcon, QColor(kTextMuted), "Backup Workspace",
         "Back up reminders + config", false},
        {"security_scan", "security-high", QStyle::SP_DialogApplyButton, QColor(kAccentGreen),
         "Security Scan", "Re-check safety policy", true},
    };
    return defs;
}
}  // namespace

WorkflowsPanel::WorkflowsPanel(QWidget* parent) : QWidget(parent) {
    setStyleSheet(cardFrame(QColor(kBorder)));
    loadState();

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 10, 12, 10);
    layout->setSpacing(8);
    makePanelHeader(this, layout, "Workflows", "");

    for (const auto& def : workflowDefs()) {
        auto* rowLayout = new QHBoxLayout();
        rowLayout->setSpacing(8);
        rowLayout->addWidget(iconBadge(this, def.icon, def.fallback, def.tint));

        // Plain QWidget rather than QPushButton: a QPushButton's own
        // sizeHint doesn't account for a nested layout, which squeezed the
        // title/subtitle labels into an overlapping mess. Clicks are
        // caught via eventFilter instead (see WorkflowsPanel::eventFilter).
        auto* textArea = new QWidget(this);
        textArea->setCursor(Qt::PointingHandCursor);
        textArea->setStyleSheet(
            QString("QWidget { background-color: transparent; border-radius: 6px; }"
                    "QWidget:hover { background-color: #101a24; }"));
        auto* textLayout = new QVBoxLayout(textArea);
        textLayout->setContentsMargins(4, 2, 4, 2);
        textLayout->setSpacing(1);
        auto* title = new QLabel(def.title, textArea);
        title->setStyleSheet(
            QString("color: %1; font-family: 'Segoe UI'; font-size: 11px; font-weight: 600; border: none; "
                     "background: transparent;")
                .arg(kTextPrimary));
        auto* subtitle = new QLabel(def.subtitle, textArea);
        subtitle->setWordWrap(true);
        subtitle->setStyleSheet(mutedLabel() + " background: transparent;");
        // Let clicks fall through to textArea (the click target) instead of
        // being swallowed by these purely-visual child labels.
        title->setAttribute(Qt::WA_TransparentForMouseEvents);
        subtitle->setAttribute(Qt::WA_TransparentForMouseEvents);
        textLayout->addWidget(title);
        textLayout->addWidget(subtitle);
        rowLayout->addWidget(textArea, 1);

        const QString id = def.id;
        clickableRows_[textArea] = id;
        textArea->installEventFilter(this);

        auto* toggle = new ToggleSwitch(this);
        toggle->setChecked(enabled_.value(id, def.defaultOn));
        rowLayout->addWidget(toggle);
        QObject::connect(toggle, &ToggleSwitch::toggled, this, [this, id](bool checked) {
            enabled_[id] = checked;
            saveState();
        });
        layout->addLayout(rowLayout);
    }
    layout->addStretch();
}

bool WorkflowsPanel::eventFilter(QObject* watched, QEvent* event) {
    if (event->type() == QEvent::MouseButtonRelease && clickableRows_.contains(watched)) {
        emit workflowTriggered(clickableRows_.value(watched));
        return true;
    }
    return QWidget::eventFilter(watched, event);
}

void WorkflowsPanel::loadState() {
    QFile f(workflowsStatePath());
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return;
    }
    const auto doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) {
        return;
    }
    const auto obj = doc.object();
    for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
        enabled_[it.key()] = it.value().toBool();
    }
}

void WorkflowsPanel::saveState() const {
    QJsonObject obj;
    for (auto it = enabled_.constBegin(); it != enabled_.constEnd(); ++it) {
        obj[it.key()] = it.value();
    }
    const QString path = workflowsStatePath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        f.write(QJsonDocument(obj).toJson());
    }
}

PluginsPanel::PluginsPanel(QWidget* parent) : QWidget(parent) {
    setStyleSheet(cardFrame(QColor(kBorder)));
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 10, 12, 10);
    layout->setSpacing(8);
    makePanelHeader(this, layout, "Plugins", "");
    rowsLayout_ = new QVBoxLayout();
    rowsLayout_->setSpacing(8);
    layout->addLayout(rowsLayout_);
    layout->addStretch();

    auto* browse = new QLabel("data/raw/plugins/commands.json", this);
    browse->setStyleSheet(mutedLabel());
    layout->addWidget(browse);
}

void PluginsPanel::setPlugins(const QJsonArray& commands) {
    clearLayout(rowsLayout_);
    if (commands.isEmpty()) {
        auto* empty = new QLabel("No plugin commands configured yet.", this);
        empty->setWordWrap(true);
        empty->setStyleSheet(mutedLabel());
        rowsLayout_->addWidget(empty);
        return;
    }
    clickableRows_.clear();
    for (const auto& value : commands) {
        if (!value.isObject()) {
            continue;
        }
        const auto obj = value.toObject();
        const bool active = !obj.contains("enabled") || obj.value("enabled").toBool(true);
        const QString trigger = obj.value("trigger").toString();
        const QString action = obj.value("action").toString("reply");

        // A plain QWidget row (not QPushButton — nesting a layout inside a
        // QPushButton breaks its sizeHint, the same issue fixed in
        // WorkflowsPanel) so clicking a plugin actually runs its trigger
        // phrase instead of just displaying it.
        auto* row = new QWidget(this);
        row->setCursor(Qt::PointingHandCursor);
        row->setStyleSheet(
            QString("QWidget { background-color: transparent; border-radius: 6px; }"
                    "QWidget:hover { background-color: #101a24; }"));
        auto* rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(4, 2, 4, 2);
        rowLayout->setSpacing(8);
        rowLayout->addWidget(iconBadge(row, "application-x-addon", QStyle::SP_DialogApplyButton,
                                        active ? QColor(kAccentGreen) : QColor(kTextMuted)));
        auto* name = new QLabel(trigger, row);
        name->setStyleSheet(
            QString("color: %1; font-family: 'Segoe UI'; font-size: 11px; font-weight: 600; border: none; "
                    "background: transparent;")
                .arg(kTextPrimary));
        name->setAttribute(Qt::WA_TransparentForMouseEvents);
        rowLayout->addWidget(name);
        auto* actionLabel = new QLabel(action, row);
        actionLabel->setStyleSheet(mutedLabel() + " background: transparent;");
        actionLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
        rowLayout->addWidget(actionLabel);
        rowLayout->addStretch();
        auto* status = new QLabel(active ? "Active" : "Inactive", row);
        status->setStyleSheet(QString("color: %1; font-family: Monospace; font-size: 10px; border: none; "
                                       "background: transparent;")
                                   .arg(active ? kAccentGreen : kTextMuted));
        status->setAttribute(Qt::WA_TransparentForMouseEvents);
        rowLayout->addWidget(status);

        if (active && !trigger.isEmpty()) {
            clickableRows_[row] = trigger;
            row->installEventFilter(this);
        } else {
            row->setCursor(Qt::ArrowCursor);
        }
        rowsLayout_->addWidget(row);
    }
}

bool PluginsPanel::eventFilter(QObject* watched, QEvent* event) {
    if (event->type() == QEvent::MouseButtonRelease && clickableRows_.contains(watched)) {
        emit pluginTriggered(clickableRows_.value(watched));
        return true;
    }
    return QWidget::eventFilter(watched, event);
}

ModelsPanel::ModelsPanel(QWidget* parent) : QWidget(parent) {
    setStyleSheet(cardFrame(QColor(kBorder)));
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 10, 12, 10);
    layout->setSpacing(8);
    makePanelHeader(this, layout, "AI Models", "");
    rowsLayout_ = new QVBoxLayout();
    rowsLayout_->setSpacing(4);
    layout->addLayout(rowsLayout_);
    layout->addStretch();
}

void ModelsPanel::setModels(const QList<codebeat::ai::ModelRouter::ModelEntry>& entries) {
    clearLayout(rowsLayout_);
    for (const auto& entry : entries) {
        auto* rowLayout = new QHBoxLayout();
        rowLayout->setSpacing(8);
        rowLayout->addWidget(iconBadge(this, "applications-science", QStyle::SP_DriveHDIcon,
                                        entry.available ? QColor(kAccentGreen) : QColor(kTextMuted)));

        // Name on top, model string muted underneath — stacking instead of
        // cramming both onto one line so longer entries (e.g. "Whisper
        // (voice)" / "(not configured)") never crowd the status pill.
        auto* textCol = new QWidget(this);
        auto* textLayout = new QVBoxLayout(textCol);
        textLayout->setContentsMargins(0, 0, 0, 0);
        textLayout->setSpacing(1);
        auto* name = new QLabel(entry.label, textCol);
        name->setStyleSheet(
            QString("color: %1; font-family: 'Segoe UI'; font-size: 11px; font-weight: 600; border: none;")
                .arg(kTextPrimary));
        auto* model = new QLabel(entry.model, textCol);
        model->setStyleSheet(mutedLabel());
        textLayout->addWidget(name);
        textLayout->addWidget(model);
        rowLayout->addWidget(textCol, 1);

        auto* status = new QLabel(entry.available ? "Ready" : "Unavailable", this);
        status->setStyleSheet(QString("color: %1; font-family: Monospace; font-size: 10px; border: none;")
                                   .arg(entry.available ? kAccentBlue : kTextMuted));
        status->setAlignment(Qt::AlignTop | Qt::AlignRight);
        rowLayout->addWidget(status);
        rowsLayout_->addLayout(rowLayout);
    }
}
