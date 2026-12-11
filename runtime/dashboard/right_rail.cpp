#include "runtime/dashboard/right_rail.hpp"

#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLayout>
#include <QLayoutItem>
#include <QGridLayout>
#include <QProcess>
#include <QProgressBar>
#include <QToolButton>
#include <algorithm>
#include <QScrollArea>
#include <QStyle>
#include <QVBoxLayout>
#include <vector>

#include "runtime/dashboard/brain_icon.hpp"
#include "runtime/dashboard/ring_gauge.hpp"
#include "runtime/dashboard/segmented_bar.hpp"
#include "runtime/dashboard/sparkline.hpp"
#include "runtime/dashboard/theme.hpp"

using namespace codebeat::dashboard::theme;

namespace {

QFrame* makePanel(QWidget* parent) {
    auto* panel = new QFrame(parent);
    panel->setStyleSheet(cardFrame(QColor(kBorder)));
    return panel;
}

QLabel* addHeaderTitle(QHBoxLayout* header, QWidget* panel, const QString& title) {
    auto* titleLabel = new QLabel(title, panel);
    titleLabel->setStyleSheet(panelTitleLabel());
    header->addWidget(titleLabel);
    return titleLabel;
}

QLabel* iconBadge(QWidget* parent, const QString& themeIcon, QStyle::StandardPixmap fallback,
                   const QColor& tint) {
    auto* icon = new QLabel(parent);
    icon->setPixmap(themedIcon(themeIcon, fallback).pixmap(14, 14));
    icon->setFixedSize(22, 22);
    icon->setAlignment(Qt::AlignCenter);
    icon->setStyleSheet(QString("background-color: rgba(%1,%2,%3,35); border-radius: 11px; border: none;")
                             .arg(tint.red())
                             .arg(tint.green())
                             .arg(tint.blue()));
    return icon;
}

// Removes and deletes every item a dynamic panel body previously added, so
// it can be repopulated with fresh live/real data without leaking widgets.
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

void addEmptyState(QVBoxLayout* layout, QWidget* parent, const QString& text) {
    auto* label = new QLabel(text, parent);
    label->setWordWrap(true);
    label->setStyleSheet(mutedLabel());
    layout->addWidget(label);
}

}  // namespace

RightRail::RightRail(QWidget* parent) : QWidget(parent) {
    setFixedWidth(318);
    setStyleSheet(QString("RightRail { background-color: %1; border-left: 1px solid %2; }")
                      .arg(kBgPanel, kBorder));

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setStyleSheet("QScrollArea { background: transparent; border: none; }");
    outer->addWidget(scroll);
scroll_ = scroll;

    auto* content = new QWidget(scroll);
    content->setStyleSheet(QString("background-color: %1;").arg(kBgPanel));
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(10, 12, 10, 12);
    layout->setSpacing(10);

    // System Monitor
    {
        auto* panel = makePanel(content);
        panel->setStyleSheet(cardFrame(QColor(kAccentCyan)));
        auto* col = new QVBoxLayout(panel);
        col->setContentsMargins(12, 10, 12, 10);
        col->setSpacing(8);
        auto* header = new QHBoxLayout();
        addHeaderTitle(header, panel, "System Monitor");
        header->addStretch();
        auto* livePill = new QLabel("LIVE", panel);
        livePill->setStyleSheet(pillLabel(kAccentGreen, "#061a15", kAccentGreen));
        header->addWidget(livePill);
        col->addLayout(header);

        auto addRow = [&](const QString& label) {
            auto* row = new QHBoxLayout();
            row->addWidget(new QLabel(label, panel));
            static_cast<QLabel*>(row->itemAt(0)->widget())
                ->setStyleSheet(QString("color: %1; font-family: 'Segoe UI'; font-size: 11px; border: none;")
                                    .arg(kTextSecondary));
            row->addStretch();
            auto* val = new QLabel("--", panel);
            val->setStyleSheet(
                QString("color: %1; font-family: Monospace; font-size: 11px; font-weight: 700; border: none;")
                    .arg(kTextPrimary));
            row->addWidget(val);
            col->addLayout(row);
            return val;
        };

        auto* gaugeGrid = new QGridLayout();
        gaugeGrid->setSpacing(8);
        auto makeGaugeCell = [&](const QString& name, const QColor& color, RingGauge*& gaugeOut,
                                 QLabel*& subOut) {
            auto* cell = new QWidget(panel);
            cell->setStyleSheet(QStringLiteral("background: transparent; border: none;"));
            auto* cellLayout = new QVBoxLayout(cell);
            cellLayout->setContentsMargins(0, 0, 0, 0);
            cellLayout->setSpacing(1);
            gaugeOut = new RingGauge(cell);
            gaugeOut->setLabel(name);
            gaugeOut->setColor(color);
            subOut = new QLabel(QStringLiteral("—"), cell);
            subOut->setAlignment(Qt::AlignCenter);
            subOut->setStyleSheet(mutedLabel());
            cellLayout->addWidget(gaugeOut, 0, Qt::AlignHCenter);
            cellLayout->addWidget(subOut);
            return cell;
        };
        gaugeGrid->addWidget(makeGaugeCell(QStringLiteral("CPU"), QColor(34, 211, 238), gaugeCpu_, subCpu_), 0, 0);
        if (subCpu_ != nullptr) {
            subCpu_->setVisible(false);  // no frequency in Snapshot; ring + % is enough
        }
        gaugeGrid->addWidget(makeGaugeCell(QStringLiteral("RAM"), QColor(167, 139, 250), gaugeRam_, subRam_), 0, 1);
        gaugeGrid->addWidget(makeGaugeCell(QStringLiteral("GPU"), QColor(96, 165, 250), gaugeGpu_, subGpu_), 1, 0);
        gaugeGrid->addWidget(makeGaugeCell(QStringLiteral("Disk"), QColor(226, 232, 240), gaugeDisk_, subDisk_), 1, 1);
        col->addLayout(gaugeGrid);

        monNetValue_ = addRow("Network");
        monNetSpark_ = new SparklineWidget(panel);
        monNetSpark_->setLineColor(QColor(kAccentPink));
        monNetSpark_->setFixedHeight(28);
        col->addWidget(monNetSpark_);

        layout->addWidget(panel);
    }

    // Running Applications (real top processes, refreshed with stats)
    {
        auto* panel = makePanel(content);
        panel->setStyleSheet(cardFrame(QColor(kBorder)));
        auto* col = new QVBoxLayout(panel);
        col->setContentsMargins(12, 10, 12, 10);
        col->setSpacing(8);
        auto* header = new QHBoxLayout();
        addHeaderTitle(header, panel, "Running Applications");
        header->addStretch();
        auto* viewAll = new QLabel("View all", panel);
        viewAll->setStyleSheet(panelLinkLabel());
        viewAll->setCursor(Qt::PointingHandCursor);
        header->addWidget(viewAll);
        col->addLayout(header);
        appsLayout_ = new QVBoxLayout();
        appsLayout_->setSpacing(8);
        col->addLayout(appsLayout_);
        addEmptyState(appsLayout_, panel, "Scanning processes…");
        layout->addWidget(panel);
        viewAllAppsLink_ = viewAll;
        viewAll->installEventFilter(this);
    }

    // Notifications (real recent voice activity)
    {
        auto* panel = makePanel(content);
        panel->setStyleSheet(cardFrame(QColor(kAccentPink)));
        auto* col = new QVBoxLayout(panel);
        col->setContentsMargins(12, 10, 12, 10);
        col->setSpacing(8);
        auto* header = new QHBoxLayout();
        addHeaderTitle(header, panel, "Notifications");
        header->addStretch();
        auto* markLink = new QLabel("Mark all read ›", panel);
        markLink->setStyleSheet(panelLinkLabel());
        markLink->setCursor(Qt::PointingHandCursor);
        header->addWidget(markLink);
        col->addLayout(header);
        notificationsLayout_ = new QVBoxLayout();
        notificationsLayout_->setSpacing(8);
        col->addLayout(notificationsLayout_);
        addEmptyState(notificationsLayout_, panel, "No recent activity yet.");
        layout->addWidget(panel);

        markReadLink_ = markLink;
        markLink->installEventFilter(this);
        notificationsPanel_ = panel;
    }

    // Quick Tools
    {
        auto* panel = makePanel(content);
        panel->setStyleSheet(cardFrame(QColor(kBorder)));
        auto* col = new QVBoxLayout(panel);
        col->setContentsMargins(12, 10, 12, 10);
        col->setSpacing(8);
        auto* header = new QHBoxLayout();
        addHeaderTitle(header, panel, "Quick Tools");
        col->addLayout(header);

        auto* grid = new QGridLayout();
        grid->setSpacing(8);
        struct ToolDef {
            QString id;
            QString label;
            QString icon;
            QStyle::StandardPixmap fallback;
        };
        const std::vector<ToolDef> tools = {
            {QStringLiteral("screenshot"), QStringLiteral("Screenshot"), QStringLiteral("camera-photo"), QStyle::SP_DesktopIcon},
            {QStringLiteral("lock"), QStringLiteral("Lock Screen"), QStringLiteral("system-lock-screen"), QStyle::SP_DialogApplyButton},
            {QStringLiteral("restart"), QStringLiteral("Restart"), QStringLiteral("system-reboot"), QStyle::SP_ComputerIcon},
            {QStringLiteral("shutdown"), QStringLiteral("Shutdown"), QStringLiteral("system-shutdown"), QStyle::SP_ComputerIcon},
        };
        int idx = 0;
        for (const auto& tool : tools) {
            auto* btn = new QToolButton(panel);
            btn->setCursor(Qt::PointingHandCursor);
            btn->setIcon(themedIcon(tool.icon, tool.fallback));
            btn->setIconSize(QSize(20, 20));
            btn->setText(tool.label);
            btn->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
            btn->setFixedHeight(58);
            btn->setStyleSheet(
                QString("QToolButton {"
                        "  background-color: rgba(56,189,248,14);"
                        "  color: %1;"
                        "  border: 1px solid rgba(255,255,255,22);"
                        "  border-radius: 10px;"
                        "  font-family: 'Segoe UI'; font-size: 9px;"
                        "}"
                        "QToolButton:hover { background-color: rgba(56,189,248,36); border-color: rgba(56,189,248,110); }")
                    .arg(kTextPrimary));
            QObject::connect(btn, &QToolButton::clicked, this, [this, id = tool.id]() {
                emit quickToolTriggered(id);
            });
            grid->addWidget(btn, 0, idx++);
        }
        col->addLayout(grid);
        layout->addWidget(panel);
    }

    // Tasks (real reminders)
    {
        auto* panel = makePanel(content);
        panel->setStyleSheet(cardFrame(QColor(kAccentOrange)));
        auto* col = new QVBoxLayout(panel);
        col->setContentsMargins(12, 10, 12, 10);
        col->setSpacing(8);
        auto* header = new QHBoxLayout();
        addHeaderTitle(header, panel, "Tasks");
        col->addLayout(header);
        tasksLayout_ = new QVBoxLayout();
        tasksLayout_->setSpacing(8);
        col->addLayout(tasksLayout_);
        addEmptyState(tasksLayout_, panel, "No reminders yet — try \"remind me to take a break in 10 minutes\".");
        layout->addWidget(panel);
    }

    // Memory (real learned facts)
    {
        auto* panel = makePanel(content);
        panel->setStyleSheet(cardFrame(QColor(kAccentGreen)));
        auto* col = new QVBoxLayout(panel);
        col->setContentsMargins(12, 10, 12, 10);
        col->setSpacing(8);
        auto* header = new QHBoxLayout();
        addHeaderTitle(header, panel, "Memory");
        header->addStretch();
        auto* addLink = new QLabel("Add Memory ›", panel);
        addLink->setStyleSheet(panelLinkLabel());
        addLink->setCursor(Qt::PointingHandCursor);
        header->addWidget(addLink);
        col->addLayout(header);
        memoryLayout_ = new QVBoxLayout();
        memoryLayout_->setSpacing(8);
        col->addLayout(memoryLayout_);
        addEmptyState(memoryLayout_, panel, "Nothing learned yet — try \"learn: <fact>\" in Chat.");
        layout->addWidget(panel);

        addMemoryLink_ = addLink;
        addLink->installEventFilter(this);
        memoryPanel_ = panel;
    }

    layout->addStretch();
    scroll->setWidget(content);
}

void RightRail::scrollToMemory() {
    if (scroll_ && memoryPanel_) {
        scroll_->ensureWidgetVisible(memoryPanel_);
    }
}

void RightRail::scrollToNotifications() {
    if (scroll_ && notificationsPanel_) {
        scroll_->ensureWidgetVisible(notificationsPanel_);
    }
}

bool RightRail::eventFilter(QObject* watched, QEvent* event) {
    if (event->type() == QEvent::MouseButtonRelease) {
        if (watched == addMemoryLink_) {
            emit addMemoryRequested();
            return true;
        }
        if (watched == markReadLink_) {
            emit markNotificationsReadRequested();
            return true;
        }
        if (watched == viewAllAppsLink_) {
            emit quickToolTriggered(QStringLiteral("show processes"));
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void RightRail::updateSystemStats(const SystemStats::Snapshot& snap) {
    if (gaugeCpu_ != nullptr) {
        gaugeCpu_->setPercent(snap.cpuPercent);
    }
    if (gaugeRam_ != nullptr) {
        gaugeRam_->setPercent(snap.ramPercent);
    }
    if (subRam_ != nullptr) {
        subRam_->setText(QStringLiteral("%1 / %2 GB").arg(snap.ramUsedGb, 0, 'f', 1).arg(snap.ramTotalGb, 0, 'f', 1));
    }
    if (gaugeDisk_ != nullptr) {
        gaugeDisk_->setPercent(snap.diskPercent);
    }
    if (subDisk_ != nullptr) {
        subDisk_->setText(QStringLiteral("%1 / %2 GB").arg(snap.diskUsedGb, 0, 'f', 1).arg(snap.diskTotalGb, 0, 'f', 1));
    }
    if (gaugeGpu_ != nullptr) {
        if (snap.gpuAvailable) {
            gaugeGpu_->setPercent(snap.gpuPercent);
            if (subGpu_ != nullptr) {
                subGpu_->setText(QStringLiteral("%1°C").arg(qRound(snap.gpuTempC)));
            }
        } else {
            gaugeGpu_->setPercent(0);
            if (subGpu_ != nullptr) {
                subGpu_->setText(QStringLiteral("Not detected"));
            }
        }
    }

    if (monNetValue_ != nullptr) {
        auto fmtRate = [](double kb) {
            return kb >= 1024.0 ? QStringLiteral("%1 MB/s").arg(kb / 1024.0, 0, 'f', 1)
                                : QStringLiteral("%1 KB/s").arg(kb, 0, 'f', 0);
        };
        monNetValue_->setText(QStringLiteral("↓ %1  ↑ %2").arg(fmtRate(snap.netDownKBs), fmtRate(snap.netUpKBs)));
    }
    monNetHistory_.push_back(snap.netDownKBs);
    while (monNetHistory_.size() > 24) {
        monNetHistory_.pop_front();
    }
    if (monNetSpark_ != nullptr) {
        monNetSpark_->setData(monNetHistory_);
    }

    refreshRunningApps();
}

void RightRail::refreshRunningApps() {
    if (appsLayout_ == nullptr) {
        return;
    }
    struct Acc {
        double cpu{0};
        qint64 rssKb{0};
    };
    struct KnownApp {
        QString display;
        QString icon;
    };
    static const QMap<QString, KnownApp> known = {
        {QStringLiteral("codebeat_gui"), {QStringLiteral("Codebeat"), QString()}},
        {QStringLiteral("code"), {QStringLiteral("Visual Studio Code"), QStringLiteral("code")}},
        {QStringLiteral("firefox"), {QStringLiteral("Firefox"), QStringLiteral("firefox")}},
        {QStringLiteral("spotify"), {QStringLiteral("Spotify"), QStringLiteral("spotify")}},
        {QStringLiteral("chrome"), {QStringLiteral("Google Chrome"), QStringLiteral("google-chrome")}},
        {QStringLiteral("chromium"), {QStringLiteral("Chromium"), QStringLiteral("chromium")}},
        {QStringLiteral("discord"), {QStringLiteral("Discord"), QStringLiteral("discord")}},
        {QStringLiteral("gnome-terminal"), {QStringLiteral("Terminal"), QStringLiteral("utilities-terminal")}},
        {QStringLiteral("kitty"), {QStringLiteral("Terminal"), QStringLiteral("utilities-terminal")}},
        {QStringLiteral("alacritty"), {QStringLiteral("Terminal"), QStringLiteral("utilities-terminal")}},
        {QStringLiteral("konsole"), {QStringLiteral("Terminal"), QStringLiteral("utilities-terminal")}},
        {QStringLiteral("xterm"), {QStringLiteral("Terminal"), QStringLiteral("utilities-terminal")}},
        {QStringLiteral("soffice.bin"), {QStringLiteral("LibreOffice"), QStringLiteral("libreoffice")}},
    };

    QMap<QString, Acc> byComm;
    QProcess proc;
    proc.start(QStringLiteral("ps"), {QStringLiteral("-eo"), QStringLiteral("comm=,%cpu=,rss=")});
    if (proc.waitForFinished(1500) && proc.exitStatus() == QProcess::NormalExit) {
        const auto lines = QString::fromUtf8(proc.readAllStandardOutput()).split('\n', Qt::SkipEmptyParts);
        for (const auto& line : lines) {
            const auto parts = line.simplified().split(' ');
            if (parts.size() < 3) {
                continue;
            }
            const QString comm = parts.at(0);
            if (!known.contains(comm)) {
                continue;
            }
            Acc& acc = byComm[comm];
            acc.cpu += parts.at(1).toDouble();
            acc.rssKb += parts.at(2).toLongLong();
        }
    }

    struct RowApp {
        QString display;
        QString icon;
        double cpu;
        qint64 rssKb;
    };
    QVector<RowApp> rows;
    for (auto it = byComm.constBegin(); it != byComm.constEnd(); ++it) {
        rows.push_back({known.value(it.key()).display, known.value(it.key()).icon, it.value().cpu, it.value().rssKb});
    }
    std::sort(rows.begin(), rows.end(), [](const RowApp& a, const RowApp& b) { return a.cpu > b.cpu; });

    clearLayout(appsLayout_);
    if (rows.isEmpty()) {
        addEmptyState(appsLayout_, this, "No tracked apps running.");
        return;
    }
    int shown = 0;
    for (const auto& row : rows) {
        if (shown++ >= 4) {
            break;
        }
        auto* rowLayout = new QHBoxLayout();
        rowLayout->setSpacing(8);
        if (row.display == QStringLiteral("Codebeat")) {
            auto* icon = new QLabel(this);
            icon->setPixmap(codebeat::dashboard::brainicon::renderBrainPixmap(18));
            icon->setFixedSize(22, 22);
            icon->setAlignment(Qt::AlignCenter);
            icon->setStyleSheet(QStringLiteral("background: transparent; border: none;"));
            rowLayout->addWidget(icon);
        } else {
            rowLayout->addWidget(iconBadge(this, row.icon, QStyle::SP_ComputerIcon, QColor(kAccentCyan)));
        }
        auto* name = new QLabel(row.display, this);
        name->setStyleSheet(
            QString("color: %1; font-family: 'Segoe UI'; font-size: 11px; font-weight: 600; border: none; background: transparent;")
                .arg(kTextPrimary));
        rowLayout->addWidget(name, 1);
        auto* statsBox = new QWidget(this);
        statsBox->setStyleSheet(QStringLiteral("background: transparent; border: none;"));
        auto* statsLayout = new QVBoxLayout(statsBox);
        statsLayout->setContentsMargins(0, 0, 0, 0);
        statsLayout->setSpacing(0);
        auto* cpuLabel = new QLabel(QStringLiteral("CPU %1%").arg(row.cpu, 0, 'f', 1), statsBox);
        cpuLabel->setAlignment(Qt::AlignRight);
        cpuLabel->setStyleSheet(
            QString("color: %1; font-family: 'Segoe UI'; font-size: 9px; border: none; background: transparent;")
                .arg(kTextSecondary));
        auto* ramLabel = new QLabel(QStringLiteral("RAM %1 MB").arg(row.rssKb / 1024), statsBox);
        ramLabel->setAlignment(Qt::AlignRight);
        ramLabel->setStyleSheet(
            QString("color: %1; font-family: 'Segoe UI'; font-size: 9px; border: none; background: transparent;")
                .arg(kTextMuted));
        statsLayout->addWidget(cpuLabel);
        statsLayout->addWidget(ramLabel);
        rowLayout->addWidget(statsBox);
        appsLayout_->addLayout(rowLayout);
    }
}

void RightRail::setTasks(const QStringList& taskLines) {
    clearLayout(tasksLayout_);
    if (taskLines.isEmpty()) {
        addEmptyState(tasksLayout_, this, "No reminders yet — try \"remind me to take a break in 10 minutes\".");
        return;
    }
    for (const auto& line : taskLines) {
        const auto parts = line.split('\t');
        const QString title = parts.value(0);
        const QString when = parts.value(1, "");
        auto* row = new QHBoxLayout();
        row->setSpacing(8);
        row->addWidget(iconBadge(this, "appointment-soon", QStyle::SP_DialogApplyButton, QColor(kAccentOrange)));
        auto* titleLabel = new QLabel(title, this);
        titleLabel->setWordWrap(true);
        titleLabel->setStyleSheet(
            QString("color: %1; font-family: 'Segoe UI'; font-size: 11px; font-weight: 600; border: none;")
                .arg(kTextPrimary));
        row->addWidget(titleLabel, 1);
        auto* whenLabel = new QLabel(when, this);
        whenLabel->setStyleSheet(
            QString("color: %1; font-family: Monospace; font-size: 10px; border: none;")
                .arg(when == "Overdue" ? kAccentPink : kTextSecondary));
        row->addWidget(whenLabel);
        tasksLayout_->addLayout(row);
    }
}

void RightRail::setMemoryFacts(const QStringList& facts) {
    clearLayout(memoryLayout_);
    if (facts.isEmpty()) {
        addEmptyState(memoryLayout_, this, "Nothing learned yet — try \"learn: <fact>\" in Chat.");
        return;
    }
    for (const auto& fact : facts) {
        auto* row = new QHBoxLayout();
        row->setSpacing(8);
        row->addWidget(iconBadge(this, "text-x-generic", QStyle::SP_FileIcon, QColor(kAccentGreen)));
        auto* label = new QLabel(fact, this);
        label->setWordWrap(true);
        label->setStyleSheet(
            QString("color: %1; font-family: 'Segoe UI'; font-size: 11px; border: none;").arg(kTextPrimary));
        row->addWidget(label, 1);
        memoryLayout_->addLayout(row);
    }
}

void RightRail::setNotifications(const QStringList& items) {
    clearLayout(notificationsLayout_);
    if (items.isEmpty()) {
        addEmptyState(notificationsLayout_, this, "No recent activity yet.");
        return;
    }
    for (const auto& item : items) {
        auto* row = new QHBoxLayout();
        row->setSpacing(8);
        row->addWidget(
            iconBadge(this, "audio-input-microphone", QStyle::SP_MediaVolume, QColor(kAccentBlue)));
        auto* label = new QLabel(item, this);
        label->setWordWrap(true);
        label->setStyleSheet(
            QString("color: %1; font-family: 'Segoe UI'; font-size: 11px; border: none;").arg(kTextPrimary));
        row->addWidget(label, 1);
        notificationsLayout_->addLayout(row);
    }
}
