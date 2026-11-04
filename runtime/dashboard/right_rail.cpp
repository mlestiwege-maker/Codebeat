#include "runtime/dashboard/right_rail.hpp"

#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLayout>
#include <QLayoutItem>
#include <QProgressBar>
#include <QScrollArea>
#include <QStyle>
#include <QVBoxLayout>
#include <vector>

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
    setFixedWidth(256);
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

        monCpuValue_ = addRow("CPU");
        monCpuSpark_ = new SparklineWidget(panel);
        monCpuSpark_->setLineColor(QColor(kAccentGreen));
        monCpuSpark_->setFixedHeight(28);
        col->addWidget(monCpuSpark_);

        monRamValue_ = addRow("RAM");
        monRamBar_ = new SegmentedBar(panel);
        monRamBar_->setFillColor(QColor(kAccentPurple));
        col->addWidget(monRamBar_);

        monDiskValue_ = addRow("Disk");
        monDiskBar_ = new SegmentedBar(panel);
        monDiskBar_->setFillColor(QColor(kAccentOrange));
        col->addWidget(monDiskBar_);

        monNetValue_ = addRow("Network");
        monNetSpark_ = new SparklineWidget(panel);
        monNetSpark_->setLineColor(QColor(kAccentPink));
        monNetSpark_->setFixedHeight(28);
        col->addWidget(monNetSpark_);

        monGpuValue_ = addRow("GPU");
        monGpuSpark_ = new SparklineWidget(panel);
        monGpuSpark_->setLineColor(QColor(kAccentPurple));
        monGpuSpark_->setFixedHeight(28);
        col->addWidget(monGpuSpark_);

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
    }
    return QWidget::eventFilter(watched, event);
}

void RightRail::updateSystemStats(const SystemStats::Snapshot& snap) {
    auto pushCap = [](QVector<qreal>& history, qreal value) {
        history.push_back(value);
        while (history.size() > 24) {
            history.pop_front();
        }
    };

    monCpuValue_->setText(QString("%1%").arg(qRound(snap.cpuPercent)));
    pushCap(monCpuHistory_, snap.cpuPercent);
    monCpuSpark_->setData(monCpuHistory_);

    monRamValue_->setText(QString("%1%").arg(qRound(snap.ramPercent)));
    monRamBar_->setPercent(qRound(snap.ramPercent));

    monDiskValue_->setText(QString("%1%").arg(qRound(snap.diskPercent)));
    monDiskBar_->setPercent(qRound(snap.diskPercent));

    monNetValue_->setText(
        QString("↓ %1  ↑ %2 KB/s").arg(snap.netDownKBs, 0, 'f', 0).arg(snap.netUpKBs, 0, 'f', 0));
    pushCap(monNetHistory_, snap.netDownKBs);
    monNetSpark_->setData(monNetHistory_);

    if (snap.gpuAvailable) {
        monGpuValue_->setText(QString("%1°C").arg(qRound(snap.gpuTempC)));
        pushCap(monGpuHistory_, snap.gpuPercent);
        monGpuSpark_->setData(monGpuHistory_);
    } else {
        monGpuValue_->setText("n/a");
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
