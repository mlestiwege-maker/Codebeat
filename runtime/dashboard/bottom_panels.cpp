#include "runtime/dashboard/bottom_panels.hpp"

#include <QCoreApplication>
#include <QDateTime>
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
#include <algorithm>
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
    icon->setPixmap(themedIcon(themeIcon, fallback).pixmap(18, 18));
    icon->setFixedSize(30, 30);
    icon->setAlignment(Qt::AlignCenter);
    icon->setStyleSheet(QString("background-color: rgba(%1,%2,%3,35); border-radius: 9px; border: none;")
                             .arg(tint.red())
                             .arg(tint.green())
                             .arg(tint.blue()));
    return icon;
}

// Glass-card chrome shared by the mockup panels: translucent dark fill +
// cyan-tinted border, addressed by a unique object name so child widgets
// keep their own styles (a bare QWidget selector would hit every child).
void applyGlassCard(QWidget* panel) {
    const QString name = QStringLiteral("glassCard%1").arg(reinterpret_cast<quintptr>(panel));
    panel->setObjectName(name);
    panel->setAttribute(Qt::WA_StyledBackground, true);  // QWidget (not QFrame) needs this to paint stylesheet bg/border
    panel->setStyleSheet(
        QString("#%1 { background-color: rgba(9, 16, 30, 188); border: 1px solid rgba(56,189,248,62); border-radius: 14px; }")
            .arg(name));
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
    applyGlassCard(this);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 10, 12, 10);
    layout->setSpacing(10);
    makePanelHeader(this, layout, "Quick Actions", "");

    struct Action {
        QString label;
        QString icon;
        QStyle::StandardPixmap fallback;
        QString command;  // empty => special signal below
    };
    const std::vector<Action> actions = {
        {"Open VS Code", "applications-development", QStyle::SP_DesktopIcon, "open vs code"},
        {"Open Terminal", "utilities-terminal", QStyle::SP_ComputerIcon, "open terminal"},
    };

    for (const auto& action : actions) {
        auto* btn = new QPushButton(this);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setIcon(themedIcon(action.icon, action.fallback));
        btn->setIconSize(QSize(18, 18));
        btn->setText("  " + action.label);
        btn->setMinimumHeight(34);
        btn->setStyleSheet(
            QString("QPushButton {"
                    "  background-color: transparent;"
                    "  color: %1;"
                    "  border: none;"
                    "  border-radius: 8px;"
                    "  text-align: left;"
                    "  font-family: 'Segoe UI';"
                    "  font-size: 12px;"
                    "  padding: 4px 10px;"
                    "}"
                    "QPushButton:hover { background-color: rgba(56,189,248,24); color: %2; }")
                .arg(kTextPrimary, kAccentCyan));
        layout->addWidget(btn);

        if (action.command == QStringLiteral("__voice__")) {
            QObject::connect(btn, &QPushButton::clicked, this,
                              [this]() { emit voiceCommandRequested(); });
        } else {
            const QString command = action.command;
            QObject::connect(btn, &QPushButton::clicked, this,
                              [this, command]() { emit quickActionTriggered(command); });
        }
    }
    layout->addStretch();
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
    applyGlassCard(this);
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
    applyGlassCard(this);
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
    applyGlassCard(this);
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


namespace {

QString relativeAgo(const QDateTime& when) {
    const qint64 secs = when.secsTo(QDateTime::currentDateTime());
    if (secs < 60) {
        return QStringLiteral("just now");
    }
    if (secs < 3600) {
        return QStringLiteral("%1m ago").arg(secs / 60);
    }
    if (secs < 86400) {
        return QStringLiteral("%1h ago").arg(secs / 3600);
    }
    return QStringLiteral("%1d ago").arg(secs / 86400);
}

}  // namespace

RecentProjectsPanel::RecentProjectsPanel(QWidget* parent) : QWidget(parent) {
    applyGlassCard(this);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 10, 12, 10);
    layout->setSpacing(8);

    auto* header = new QHBoxLayout();
    header->setSpacing(8);
    header->addWidget(iconBadge(this, "folder-open", QStyle::SP_DirOpenIcon, QColor(kAccentCyan)));
    auto* title = new QLabel("Recent Projects", this);
    title->setStyleSheet(panelTitleLabel());
    header->addWidget(title);
    header->addStretch();
    layout->addLayout(header);

    rowsLayout_ = new QVBoxLayout();
    rowsLayout_->setSpacing(6);
    layout->addLayout(rowsLayout_);
    layout->addStretch();
    refreshProjects();
}

void RecentProjectsPanel::refreshProjects() {
    if (rowsLayout_ == nullptr) {
        return;
    }
    clearLayout(rowsLayout_);

    struct Cand {
        QString path;
        QDateTime mtime;
    };
    QVector<Cand> cands;
    const QString home = QDir::homePath();
    for (const QString& base : {home + "/Desktop/projects", home + "/Documents", home + "/projects"}) {
        const QDir dir(base);
        if (!dir.exists()) {
            continue;
        }
        for (const auto& info : dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            cands.push_back({info.absoluteFilePath(), info.lastModified()});
        }
    }
    std::sort(cands.begin(), cands.end(),
              [](const Cand& a, const Cand& b) { return a.mtime > b.mtime; });

    if (cands.isEmpty()) {
        auto* empty = new QLabel("No recent projects found.", this);
        empty->setStyleSheet(mutedLabel());
        rowsLayout_->addWidget(empty);
        return;
    }

    int shown = 0;
    for (const auto& cand : cands) {
        if (shown++ >= 2) {
            break;
        }
        auto* row = new QPushButton(this);
        row->setCursor(Qt::PointingHandCursor);
        row->setStyleSheet(
            "QPushButton { background: transparent; border: none; text-align: left; padding: 2px 4px; }"
            "QPushButton:hover { background-color: rgba(56,189,248,24); border-radius: 8px; }");
        auto* rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(2, 2, 2, 2);
        rowLayout->setSpacing(8);
        auto* textBox = new QWidget(row);
        textBox->setStyleSheet("background: transparent; border: none;");
        auto* textLayout = new QVBoxLayout(textBox);
        textLayout->setContentsMargins(0, 0, 0, 0);
        textLayout->setSpacing(0);
        auto* name = new QLabel(QFileInfo(cand.path).fileName(), textBox);
        name->setStyleSheet(
            QString("color: %1; font-family: 'Segoe UI'; font-size: 12px; font-weight: 600; border: none; background: transparent;")
                .arg(kTextPrimary));
        auto* ago = new QLabel("Last opened " + relativeAgo(cand.mtime), textBox);
        ago->setStyleSheet(
            QString("color: %1; font-family: 'Segoe UI'; font-size: 10px; border: none; background: transparent;")
                .arg(kTextMuted));
        textLayout->addWidget(name);
        textLayout->addWidget(ago);
        rowLayout->addWidget(textBox, 1);
        QObject::connect(row, &QPushButton::clicked, this, [this, path = cand.path]() {
            emit projectTriggered(path);
        });
        rowsLayout_->addWidget(row);
    }
}

CurrentTaskPanel::CurrentTaskPanel(QWidget* parent) : QWidget(parent) {
    applyGlassCard(this);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 10, 12, 10);
    layout->setSpacing(8);

    auto* header = new QHBoxLayout();
    header->setSpacing(8);
    header->addWidget(iconBadge(this, "dialog-information", QStyle::SP_MessageBoxInformation, QColor(kAccentGreen)));
    auto* title = new QLabel("Current Task", this);
    title->setStyleSheet(panelTitleLabel());
    header->addWidget(title);
    header->addStretch();
    layout->addLayout(header);

    taskValue_ = new QLabel(QStringLiteral("Idle"), this);
    taskValue_->setStyleSheet(
        QString("color: %1; font-family: 'Segoe UI'; font-size: 15px; font-weight: 800; border: none; background: transparent;")
            .arg(kTextPrimary));
    taskSub_ = new QLabel(QStringLiteral("Ready for your command"), this);
    taskSub_->setStyleSheet(mutedLabel());
    layout->addWidget(taskValue_);
    layout->addWidget(taskSub_);
    layout->addStretch();
}

void CurrentTaskPanel::setCurrentTask(const QString& title, const QString& subtitle) {
    if (taskValue_ != nullptr) {
        taskValue_->setText(title);
    }
    if (taskSub_ != nullptr) {
        taskSub_->setText(subtitle);
    }
}

MemoryCardPanel::MemoryCardPanel(QWidget* parent) : QWidget(parent) {
    applyGlassCard(this);
    setCursor(Qt::PointingHandCursor);
    setToolTip(QStringLiteral("Open Knowledge Base"));
    installEventFilter(this);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 10, 12, 10);
    layout->setSpacing(8);

    auto* header = new QHBoxLayout();
    header->setSpacing(8);
    header->addWidget(iconBadge(this, "text-x-generic", QStyle::SP_FileIcon, QColor(kAccentPurple)));
    auto* title = new QLabel("Memory", this);
    title->setStyleSheet(panelTitleLabel());
    header->addWidget(title);
    header->addStretch();
    layout->addLayout(header);

    notesLabel_ = new QLabel(this);
    notesLabel_->setStyleSheet(
        QString("color: %1; font-family: 'Segoe UI'; font-size: 12px; border: none; background: transparent;")
            .arg(kTextPrimary));
    goalsLabel_ = new QLabel(this);
    goalsLabel_->setStyleSheet(mutedLabel());
    layout->addWidget(notesLabel_);
    layout->addWidget(goalsLabel_);
    layout->addStretch();
    setMemoryInfo(0, 0);
}

void MemoryCardPanel::setMemoryInfo(int notes, int goals) {
    if (notesLabel_ != nullptr) {
        notesLabel_->setText(QStringLiteral("You have %1 note%2").arg(notes).arg(notes == 1 ? "" : "s"));
    }
    if (goalsLabel_ != nullptr) {
        goalsLabel_->setText(QStringLiteral("%1 active goal%2").arg(goals).arg(goals == 1 ? "" : "s"));
    }
}

bool MemoryCardPanel::eventFilter(QObject* watched, QEvent* event) {
    if (watched == this && event->type() == QEvent::MouseButtonRelease) {
        emit memoryCardClicked();
        return true;
    }
    return QWidget::eventFilter(watched, event);
}
