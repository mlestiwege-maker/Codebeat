#pragma once

#include <QStringList>
#include <QVector>
#include <QWidget>

#include "runtime/dashboard/system_stats.hpp"

QT_BEGIN_NAMESPACE
class QLabel;
class QScrollArea;
class QVBoxLayout;
QT_END_NAMESPACE
class SegmentedBar;
class SparklineWidget;

// The persistent right-hand rail: System Monitor (real, live), Tasks (real
// reminders), Memory (real learned facts) and Notifications (real recent
// voice activity) panels.
class RightRail final : public QWidget {
    Q_OBJECT

public:
    explicit RightRail(QWidget* parent = nullptr);

    void updateSystemStats(const SystemStats::Snapshot& snap);
    // Each entry is "title\twhen" (see MainWindow::reminderSummaries()).
    void setTasks(const QStringList& taskLines);
    void setMemoryFacts(const QStringList& facts);
    void setNotifications(const QStringList& items);

    // Used by the nav sidebar's Memory/Notifications/Plugins/Models items
    // (which have no dedicated tab of their own) to bring the matching
    // panel into view when the rail is scrolled.
    void scrollToMemory();
    void scrollToNotifications();

signals:
    void addMemoryRequested();
    void markNotificationsReadRequested();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    QLabel* addMemoryLink_{nullptr};
    QLabel* markReadLink_{nullptr};

    QLabel* monCpuValue_{nullptr};
    QLabel* monRamValue_{nullptr};
    QLabel* monDiskValue_{nullptr};
    QLabel* monNetValue_{nullptr};
    QLabel* monGpuValue_{nullptr};
    SparklineWidget* monCpuSpark_{nullptr};
    SegmentedBar* monRamBar_{nullptr};
    SegmentedBar* monDiskBar_{nullptr};
    SparklineWidget* monNetSpark_{nullptr};
    SparklineWidget* monGpuSpark_{nullptr};
    QVector<qreal> monCpuHistory_;
    QVector<qreal> monNetHistory_;
    QVector<qreal> monGpuHistory_;

    QVBoxLayout* tasksLayout_{nullptr};
    QVBoxLayout* memoryLayout_{nullptr};
    QVBoxLayout* notificationsLayout_{nullptr};

    QScrollArea* scroll_{nullptr};
    QWidget* memoryPanel_{nullptr};
    QWidget* notificationsPanel_{nullptr};
};
