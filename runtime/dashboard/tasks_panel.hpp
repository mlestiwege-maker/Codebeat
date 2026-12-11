#pragma once

#include <QList>
#include <QString>
#include <QWidget>

QT_BEGIN_NAMESPACE
class QCalendarWidget;
class QDateTimeEdit;
class QLineEdit;
class QVBoxLayout;
QT_END_NAMESPACE

struct TaskItemInfo {
    QString text;
    qint64 dueEpoch{0};
    bool overdue{false};
    int reminderIndex{-1};  // index into MainWindow's reminders_ vector
};

struct WorklogEntryInfo {
    QString time;
    QString window;
    QString snippet;
};

// Tasks & Calendar page: the reminder engine rendered as a real task list
// (complete/delete/add with due dates) beside a month calendar that marks
// due dates, plus .ics import (events become reminders).
class TasksPanel final : public QWidget {
    Q_OBJECT

public:
    explicit TasksPanel(QWidget* parent = nullptr);

    void setTasks(const QList<TaskItemInfo>& tasks);
    void setWorklogEntries(const QList<WorklogEntryInfo>& entries);

signals:
    void addTaskRequested(const QString& text, qint64 dueEpoch);
    void completeTaskRequested(int reminderIndex);
    void deleteTaskRequested(int reminderIndex);
    void importIcsRequested();
    void clearWorklogRequested();

private:
    void rebuild();

    QList<TaskItemInfo> items_;
    QVBoxLayout* listLayout_{nullptr};
    QVBoxLayout* worklogLayout_{nullptr};
    QCalendarWidget* calendar_{nullptr};
    QLineEdit* taskText_{nullptr};
    QDateTimeEdit* dueEdit_{nullptr};
    QList<QDate> markedDates_;
};
