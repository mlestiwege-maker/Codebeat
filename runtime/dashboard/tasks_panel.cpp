#include "runtime/dashboard/tasks_panel.hpp"

#include <QCalendarWidget>
#include <QDateTimeEdit>
#include <QHBoxLayout>
#include <QLabel>
#include <QLayout>
#include <QLayoutItem>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QTextCharFormat>
#include <QToolButton>
#include <QVBoxLayout>

#include "runtime/dashboard/theme.hpp"

using namespace codebeat::dashboard::theme;

namespace {

void clearLayout(QLayout* layout) {
    while (auto* item = layout->takeAt(0)) {
        if (auto* w = item->widget()) {
            w->deleteLater();
        } else if (auto* child = item->layout()) {
            clearLayout(child);
        }
        delete item;
    }
}

QString pillButtonStyle() {
    return QStringLiteral(
        "QPushButton { background-color: rgba(2,132,199,160); color: #ffffff; border: 1px solid rgba(56,189,248,130);"
        " border-radius: 9px; padding: 6px 14px; font-family: 'Segoe UI'; font-size: 11px; font-weight: 600; }"
        "QPushButton:hover { background-color: rgba(2,160,220,190); }");
}

}  // namespace

TasksPanel::TasksPanel(QWidget* parent) : QWidget(parent) {
    setStyleSheet(QStringLiteral("background: transparent; border: none;"));

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);

    // --- Left: task list + add form ---
    auto* left = new QWidget(this);
    left->setStyleSheet(QStringLiteral("background: transparent; border: none;"));
    auto* leftLayout = new QVBoxLayout(left);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    leftLayout->setSpacing(8);

    auto* title = new QLabel(QStringLiteral("Tasks"), left);
    title->setStyleSheet(panelTitleLabel());
    leftLayout->addWidget(title);

    auto* scroll = new QScrollArea(left);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setStyleSheet(
        "QScrollArea { background: transparent; border: none; }"
        "QScrollArea > QWidget > QWidget { background: transparent; }");
    auto* listContainer = new QWidget(scroll);
    listContainer->setStyleSheet(QStringLiteral("background: transparent; border: none;"));
    listLayout_ = new QVBoxLayout(listContainer);
    listLayout_->setContentsMargins(0, 0, 0, 0);
    listLayout_->setSpacing(6);
    scroll->setWidget(listContainer);
    leftLayout->addWidget(scroll, 1);

    auto* addRow = new QHBoxLayout();
    addRow->setSpacing(8);
    taskText_ = new QLineEdit(left);
    taskText_->setPlaceholderText(QStringLiteral("New task…"));
    taskText_->setMinimumHeight(34);
    taskText_->setStyleSheet(
        QString("QLineEdit { background-color: rgba(13,20,32,220); color: %1; border: 1px solid rgba(255,255,255,36); border-radius: 9px; padding: 4px 12px; font-family: 'Segoe UI'; font-size: 12px; }"
                "QLineEdit:focus { border: 1px solid %2; } QLineEdit::placeholder { color: %3; }")
            .arg(kTextPrimary, kAccentCyan, kTextMuted));
    addRow->addWidget(taskText_, 1);
    dueEdit_ = new QDateTimeEdit(left);
    dueEdit_->setCalendarPopup(true);
    dueEdit_->setDisplayFormat(QStringLiteral("yyyy-MM-dd HH:mm"));
    {
        // Default to TODAY 09:00 (tomorrow if already past): users setting an
        // alarm for later today only change the time, so a tomorrow-default
        // date silently puts the alarm a day late.
        QDateTime def(QDate::currentDate(), QTime(9, 0));
        if (def <= QDateTime::currentDateTime()) {
            def = def.addDays(1);
        }
        dueEdit_->setDateTime(def);
    }
    dueEdit_->setStyleSheet(
        QString("QDateTimeEdit { background-color: rgba(13,20,32,220); color: %1; border: 1px solid rgba(255,255,255,36); border-radius: 9px; padding: 4px 10px; font-family: 'Segoe UI'; font-size: 12px; }"
                "QDateTimeEdit:focus { border: 1px solid %2; }")
            .arg(kTextPrimary, kAccentCyan));
    addRow->addWidget(dueEdit_);
    auto* addBtn = new QPushButton(QStringLiteral("+ Add"), left);
    addBtn->setCursor(Qt::PointingHandCursor);
    addBtn->setStyleSheet(pillButtonStyle());
    addRow->addWidget(addBtn);
    leftLayout->addLayout(addRow);
    layout->addWidget(left, 3);

    auto submitAdd = [this]() {
        const QString text = taskText_->text().trimmed();
        if (text.isEmpty()) {
            return;
        }
        QDateTime due = dueEdit_->dateTime();
        const QDateTime now = QDateTime::currentDateTime();
        // A stale/past picker date (e.g. panel left open overnight) must not
        // create an instantly-OVERDUE task: roll to the same time tomorrow.
        while (due <= now) {
            due = due.addDays(1);
        }
        dueEdit_->setDateTime(due);
        emit addTaskRequested(text, due.toSecsSinceEpoch());
        taskText_->clear();
        taskText_->setFocus();
    };
    QObject::connect(addBtn, &QPushButton::clicked, this, submitAdd);
    QObject::connect(taskText_, &QLineEdit::returnPressed, this, submitAdd);

    // --- Right: calendar + import ---
    auto* right = new QWidget(this);
    right->setStyleSheet(QStringLiteral("background: transparent; border: none;"));
    auto* rightLayout = new QVBoxLayout(right);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->setSpacing(8);

    auto* calTitle = new QLabel(QStringLiteral("Calendar"), right);
    calTitle->setStyleSheet(panelTitleLabel());
    rightLayout->addWidget(calTitle);

    calendar_ = new QCalendarWidget(right);
    calendar_->setGridVisible(false);
    calendar_->setStyleSheet(
        QString("QCalendarWidget { background-color: rgba(9,16,30,205); color: %1; border: 1px solid rgba(56,189,248,62); border-radius: 12px; }"
                "QCalendarWidget QWidget { alternate-background-color: rgba(13,20,32,220); }"
                "#qt_calendar_navigationbar { background-color: rgba(13,20,32,220); border-bottom: 1px solid rgba(255,255,255,30); }"
                "QCalendarWidget QAbstractItemView:enabled { color: %1; selection-background-color: #0284c7; selection-color: #ffffff; }")
            .arg(kTextPrimary));
    rightLayout->addWidget(calendar_, 1);

    auto* importBtn = new QPushButton(QStringLiteral("📅 Import .ics calendar"), right);
    importBtn->setCursor(Qt::PointingHandCursor);
    importBtn->setStyleSheet(pillButtonStyle());
    QObject::connect(importBtn, &QPushButton::clicked, this, [this]() { emit importIcsRequested(); });
    rightLayout->addWidget(importBtn);

    auto* worklogTitle = new QLabel(QStringLiteral("Screen Worklog"), right);
    worklogTitle->setStyleSheet(panelTitleLabel());
    rightLayout->addWidget(worklogTitle);

    auto* worklogScroll = new QScrollArea(right);
    worklogScroll->setWidgetResizable(true);
    worklogScroll->setFrameShape(QFrame::NoFrame);
    worklogScroll->setFixedHeight(170);
    worklogScroll->setStyleSheet(
        "QScrollArea { background: transparent; border: none; }"
        "QScrollArea > QWidget > QWidget { background: transparent; }");
    auto* worklogContainer = new QWidget(worklogScroll);
    worklogContainer->setStyleSheet(QStringLiteral("background: transparent; border: none;"));
    worklogLayout_ = new QVBoxLayout(worklogContainer);
    worklogLayout_->setContentsMargins(0, 0, 0, 0);
    worklogLayout_->setSpacing(4);
    worklogScroll->setWidget(worklogContainer);
    rightLayout->addWidget(worklogScroll);

    auto* clearWorklogBtn = new QPushButton(QStringLiteral("Clear worklog"), right);
    clearWorklogBtn->setCursor(Qt::PointingHandCursor);
    clearWorklogBtn->setStyleSheet(
        QString("QPushButton { background: transparent; color: %1; border: 1px solid rgba(255,255,255,36); border-radius: 9px; padding: 5px 12px; font-family: 'Segoe UI'; font-size: 11px; }"
                "QPushButton:hover { color: #f87171; border-color: rgba(248,113,113,120); }")
            .arg(kTextSecondary));
    QObject::connect(clearWorklogBtn, &QPushButton::clicked, this,
                     [this]() { emit clearWorklogRequested(); });
    rightLayout->addWidget(clearWorklogBtn, 0, Qt::AlignLeft);

    layout->addWidget(right, 2);
}

void TasksPanel::setTasks(const QList<TaskItemInfo>& tasks) {
    items_ = tasks;
    rebuild();
}

void TasksPanel::rebuild() {
    if (listLayout_ == nullptr) {
        return;
    }
    clearLayout(listLayout_);

    if (items_.isEmpty()) {
        auto* empty = new QLabel(QStringLiteral("No tasks yet — add one below, or import a calendar."), this);
        empty->setWordWrap(true);
        empty->setStyleSheet(mutedLabel());
        listLayout_->addWidget(empty);
    }

    for (const auto& task : items_) {
        auto* row = new QWidget(this);
        row->setProperty("reminderIndex", task.reminderIndex);
        row->setAttribute(Qt::WA_StyledBackground, true);
        row->setStyleSheet(
            QStringLiteral("QWidget { background-color: rgba(9,16,30,185); border: 1px solid rgba(56,189,248,45); border-radius: 10px; }"));
        auto* rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(10, 6, 10, 6);
        rowLayout->setSpacing(8);

        auto* doneBtn = new QToolButton(row);
        doneBtn->setText(QStringLiteral("✓"));
        doneBtn->setFixedSize(26, 26);
        doneBtn->setCursor(Qt::PointingHandCursor);
        doneBtn->setToolTip(QStringLiteral("Complete task"));
        doneBtn->setStyleSheet(
            QStringLiteral("QToolButton { background-color: rgba(52,211,153,40); color: #34d399; border: 1px solid rgba(52,211,153,110); border-radius: 13px; font-size: 12px; font-weight: 700; }"
                           "QToolButton:hover { background-color: rgba(52,211,153,90); color: #ffffff; }"));
        QObject::connect(doneBtn, &QToolButton::clicked, this, [this, idx = task.reminderIndex]() {
            emit completeTaskRequested(idx);
        });
        rowLayout->addWidget(doneBtn);

        auto* textBox = new QWidget(row);
        textBox->setStyleSheet(QStringLiteral("background: transparent; border: none;"));
        auto* textLayout = new QVBoxLayout(textBox);
        textLayout->setContentsMargins(0, 0, 0, 0);
        textLayout->setSpacing(1);
        auto* textLabel = new QLabel(task.text, textBox);
        textLabel->setWordWrap(true);
        textLabel->setStyleSheet(
            QString("color: %1; font-family: 'Segoe UI'; font-size: 12px; font-weight: 600; border: none; background: transparent;")
                .arg(kTextPrimary));
        auto* dueLabel = new QLabel(QDateTime::fromSecsSinceEpoch(task.dueEpoch).toString(QStringLiteral("yyyy-MM-dd HH:mm")) +
                                        (task.overdue ? QStringLiteral(" · OVERDUE") : QString{}),
                                    textBox);
        dueLabel->setStyleSheet(
            QString("color: %1; font-size: 10px; border: none; background: transparent;")
                .arg(task.overdue ? QStringLiteral("#f87171") : kTextMuted));
        textLayout->addWidget(textLabel);
        textLayout->addWidget(dueLabel);
        rowLayout->addWidget(textBox, 1);

        auto* delBtn = new QToolButton(row);
        delBtn->setText(QStringLiteral("✕"));
        delBtn->setFixedSize(22, 22);
        delBtn->setCursor(Qt::PointingHandCursor);
        delBtn->setToolTip(QStringLiteral("Delete task"));
        delBtn->setStyleSheet(
            QString("QToolButton { background: transparent; color: %1; border: none; font-size: 11px; }"
                    "QToolButton:hover { color: #f87171; }")
                .arg(kTextMuted));
        QObject::connect(delBtn, &QToolButton::clicked, this, [this, idx = task.reminderIndex]() {
            emit deleteTaskRequested(idx);
        });
        rowLayout->addWidget(delBtn);

        listLayout_->addWidget(row);
    }
    listLayout_->addStretch();

    // Mark due dates on the calendar (clear previous marks first).
    if (calendar_ != nullptr) {
        const QTextCharFormat plain;
        for (const auto& d : markedDates_) {
            calendar_->setDateTextFormat(d, plain);
        }
        markedDates_.clear();
        QTextCharFormat mark;
        mark.setFontWeight(QFont::Bold);
        mark.setBackground(QColor(2, 132, 199, 120));
        mark.setForeground(QColor(255, 255, 255));
        for (const auto& task : items_) {
            const QDate d = QDateTime::fromSecsSinceEpoch(task.dueEpoch).date();
            calendar_->setDateTextFormat(d, mark);
            if (!markedDates_.contains(d)) {
                markedDates_.append(d);
            }
        }
    }
}

void TasksPanel::setWorklogEntries(const QList<WorklogEntryInfo>& entries) {
    if (worklogLayout_ == nullptr) {
        return;
    }
    clearLayout(worklogLayout_);
    if (entries.isEmpty()) {
        auto* empty = new QLabel(QStringLiteral("No entries yet — enable Screen worklog in Settings."), this);
        empty->setWordWrap(true);
        empty->setStyleSheet(mutedLabel());
        worklogLayout_->addWidget(empty);
        return;
    }
    for (const auto& entry : entries) {
        auto* entryBox = new QWidget(this);
        entryBox->setStyleSheet(QStringLiteral("background: transparent; border: none;"));
        auto* entryLayout = new QVBoxLayout(entryBox);
        entryLayout->setContentsMargins(2, 1, 2, 1);
        entryLayout->setSpacing(0);
        auto* head = new QLabel(QStringLiteral("%1  %2").arg(entry.time, entry.window.isEmpty() ? QStringLiteral("(no window)") : entry.window), entryBox);
        head->setStyleSheet(
            QString("color: %1; font-family: 'Segoe UI'; font-size: 11px; font-weight: 600; border: none; background: transparent;")
                .arg(kTextPrimary));
        entryLayout->addWidget(head);
        if (!entry.snippet.isEmpty()) {
            auto* snippet = new QLabel(entry.snippet, entryBox);
            snippet->setWordWrap(true);
            snippet->setStyleSheet(
                QString("color: %1; font-size: 10px; border: none; background: transparent;").arg(kTextMuted));
            entryLayout->addWidget(snippet);
        }
        worklogLayout_->addWidget(entryBox);
    }
    worklogLayout_->addStretch();
}
