#pragma once

#include <QStringList>
#include <QVector>
#include <QWidget>

#include "runtime/dashboard/system_stats.hpp"

QT_BEGIN_NAMESPACE
class QLabel;
class QScrollArea;
class QVBoxLayout;
class RingGauge;
QT_END_NAMESPACE
class SparklineWidget;

// The persistent right-hand rail, in mockup order: System Monitor (ring
// gauges + network chart, real live data), Running Applications (real top
// processes), Notifications, Quick Tools — followed by Tasks (real
// reminders) and Memory (real learned facts) below the fold.
class RightRail final : public QWidget {
    Q_OBJECT

public:
    explicit RightRail(QWidget* parent = nullptr);

    void updateSystemStats(const SystemStats::Snapshot& snap);
    // Each entry is "title\twhen" (see MainWindow::reminderSummaries()).
    void setTasks(const QStringList& taskLines);
    void setMemoryFacts(const QStringList& facts);
    void setNotifications(const QStringList& items);

    // Used by the nav sidebar's Knowledge Base item (which has no dedicated
    // tab of its own) to bring the matching panel into view when the rail
    // is scrolled.
    void scrollToMemory();
    void scrollToNotifications();

signals:
    void addMemoryRequested();
    void markNotificationsReadRequested();
    // "screenshot" | "lock" | "restart" | "shutdown" | "show processes"
    void quickToolTriggered(const QString& id);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void refreshRunningApps();

    QLabel* addMemoryLink_{nullptr};
    QLabel* markReadLink_{nullptr};
    QLabel* viewAllAppsLink_{nullptr};

    RingGauge* gaugeCpu_{nullptr};
    RingGauge* gaugeRam_{nullptr};
    RingGauge* gaugeGpu_{nullptr};
    RingGauge* gaugeDisk_{nullptr};
    QLabel* subCpu_{nullptr};
    QLabel* subRam_{nullptr};
    QLabel* subGpu_{nullptr};
    QLabel* subDisk_{nullptr};
    QLabel* monNetValue_{nullptr};
    SparklineWidget* monNetSpark_{nullptr};
    QVector<qreal> monNetHistory_;

    QVBoxLayout* appsLayout_{nullptr};
    QVBoxLayout* tasksLayout_{nullptr};
    QVBoxLayout* memoryLayout_{nullptr};
    QVBoxLayout* notificationsLayout_{nullptr};

    QScrollArea* scroll_{nullptr};
    QWidget* memoryPanel_{nullptr};
    QWidget* notificationsPanel_{nullptr};
};
