#include "runtime/dashboard/workflow_builder.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLayout>
#include <QLayoutItem>
#include <QLineEdit>
#include <QPushButton>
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

QString fieldStyle() {
    return QString("QLineEdit, QComboBox {"
                   "  background-color: rgba(13,20,32,220); color: %1; border: 1px solid rgba(255,255,255,36);"
                   "  border-radius: 8px; padding: 5px 10px; font-family: 'Segoe UI'; font-size: 12px;"
                   "}"
                   "QComboBox::drop-down { border: none; width: 22px; }"
                   "QComboBox QAbstractItemView { background-color: #0d1420; color: %1; selection-background-color: #123a52; }"
                   "QLineEdit:focus, QComboBox:focus { border: 1px solid %2; }"
                   "QLineEdit::placeholder { color: %3; }")
        .arg(kTextPrimary, kAccentCyan, kTextMuted);
}

QString triggerSummary(const CustomWorkflowDef& def) {
    if (def.triggerType == QStringLiteral("schedule_daily")) {
        return QStringLiteral("Daily at ") + (def.triggerParam.isEmpty() ? QStringLiteral("09:00") : def.triggerParam);
    }
    if (def.triggerType == QStringLiteral("file_watch")) {
        return QStringLiteral("File watch: ") + (def.triggerParam.isEmpty() ? QStringLiteral("~/Downloads") : def.triggerParam);
    }
    if (def.triggerType == QStringLiteral("wake_phrase")) {
        return QStringLiteral("Wake phrase: “") + def.triggerParam + QStringLiteral("”");
    }
    return QStringLiteral("Manual");
}

QString actionSummary(const CustomWorkflowDef& def) {
    const QString verbs =
        def.actionType == QStringLiteral("open_app")    ? QStringLiteral("Open app")
        : def.actionType == QStringLiteral("speak")     ? QStringLiteral("Speak")
        : def.actionType == QStringLiteral("remind")    ? QStringLiteral("Remind")
        : def.actionType == QStringLiteral("run_command") ? QStringLiteral("Run")
        : def.actionType == QStringLiteral("open_url")  ? QStringLiteral("Open URL")
                                                        : def.actionType;
    return verbs + QStringLiteral(": ") + def.actionParam;
}

}  // namespace

WorkflowBuilderPanel::WorkflowBuilderPanel(QWidget* parent) : QWidget(parent) {
    setAttribute(Qt::WA_StyledBackground, true);
    setObjectName(QStringLiteral("workflowBuilderCard"));
    setStyleSheet(
        QStringLiteral("#workflowBuilderCard { background-color: rgba(9,16,30,188); border: 1px solid rgba(56,189,248,62); border-radius: 14px; }"));

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(14, 12, 14, 12);
    layout->setSpacing(8);

    auto* title = new QLabel(QStringLiteral("Workflow Builder"), this);
    title->setStyleSheet(panelTitleLabel());
    layout->addWidget(title);

    auto* hint = new QLabel(QStringLiteral("Create automations: a trigger (schedule, file watch, or wake phrase) runs an action. “{file}” in the action is replaced with the triggering file path."), this);
    hint->setWordWrap(true);
    hint->setStyleSheet(mutedLabel());
    layout->addWidget(hint);

    auto makeRow = [&](const QString& labelText) {
        auto* row = new QHBoxLayout();
        row->setSpacing(10);
        auto* label = new QLabel(labelText, this);
        label->setFixedWidth(110);
        label->setStyleSheet(
            QString("color: %1; font-family: 'Segoe UI'; font-size: 12px; border: none; background: transparent;")
                .arg(kTextSecondary));
        row->addWidget(label);
        layout->addLayout(row);
        return row;
    };

    nameEdit_ = new QLineEdit(this);
    nameEdit_->setPlaceholderText(QStringLiteral("e.g. Morning briefing"));
    nameEdit_->setStyleSheet(fieldStyle());
    makeRow(QStringLiteral("Name"))->addWidget(nameEdit_, 1);

    triggerCombo_ = new QComboBox(this);
    triggerCombo_->addItem(QStringLiteral("Manual (button)"), QStringLiteral("manual"));
    triggerCombo_->addItem(QStringLiteral("Schedule (daily)"), QStringLiteral("schedule_daily"));
    triggerCombo_->addItem(QStringLiteral("File watch (folder)"), QStringLiteral("file_watch"));
    triggerCombo_->addItem(QStringLiteral("Wake phrase"), QStringLiteral("wake_phrase"));
    triggerCombo_->setStyleSheet(fieldStyle());
    makeRow(QStringLiteral("Trigger"))->addWidget(triggerCombo_, 1);

    triggerParamEdit_ = new QLineEdit(this);
    triggerParamEdit_->setPlaceholderText(QStringLiteral("09:00  ·  ~/Downloads  ·  phrase to listen for"));
    triggerParamEdit_->setStyleSheet(fieldStyle());
    makeRow(QStringLiteral("Trigger value"))->addWidget(triggerParamEdit_, 1);

    actionCombo_ = new QComboBox(this);
    actionCombo_->addItem(QStringLiteral("Open app"), QStringLiteral("open_app"));
    actionCombo_->addItem(QStringLiteral("Speak"), QStringLiteral("speak"));
    actionCombo_->addItem(QStringLiteral("Remind me"), QStringLiteral("remind"));
    actionCombo_->addItem(QStringLiteral("Run command"), QStringLiteral("run_command"));
    actionCombo_->addItem(QStringLiteral("Open URL"), QStringLiteral("open_url"));
    actionCombo_->setStyleSheet(fieldStyle());
    makeRow(QStringLiteral("Action"))->addWidget(actionCombo_, 1);

    actionParamEdit_ = new QLineEdit(this);
    actionParamEdit_->setPlaceholderText(QStringLiteral("app name / text to speak / command / URL"));
    actionParamEdit_->setStyleSheet(fieldStyle());
    makeRow(QStringLiteral("Action value"))->addWidget(actionParamEdit_, 1);

    auto* saveBtn = new QPushButton(QStringLiteral("Save workflow"), this);
    saveBtn->setCursor(Qt::PointingHandCursor);
    saveBtn->setStyleSheet(
        QStringLiteral(
            "QPushButton { background-color: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #1d4ed8, stop:1 #0284c7);"
            " color: #ffffff; border: 1px solid rgba(125,211,252,140); border-radius: 9px; padding: 7px 16px;"
            " font-family: 'Segoe UI'; font-size: 12px; font-weight: 700; }"
            "QPushButton:hover { background-color: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #2563eb, stop:1 #0ea5e9); }"));
    QObject::connect(saveBtn, &QPushButton::clicked, this, [this]() {
        const QString name = nameEdit_->text().trimmed();
        if (name.isEmpty()) {
            nameEdit_->setFocus();
            return;
        }
        CustomWorkflowDef def;
        def.name = name;
        def.triggerType = triggerCombo_->currentData().toString();
        def.triggerParam = triggerParamEdit_->text().trimmed();
        def.actionType = actionCombo_->currentData().toString();
        def.actionParam = actionParamEdit_->text().trimmed();
        def.enabled = true;
        emit saveRequested(def);
        nameEdit_->clear();
        triggerParamEdit_->clear();
        actionParamEdit_->clear();
    });
    layout->addWidget(saveBtn, 0, Qt::AlignLeft);

    auto* listTitle = new QLabel(QStringLiteral("My workflows"), this);
    listTitle->setStyleSheet(panelTitleLabel());
    layout->addWidget(listTitle);

    listLayout_ = new QVBoxLayout();
    listLayout_->setSpacing(6);
    layout->addLayout(listLayout_);
    layout->addStretch();
}

void WorkflowBuilderPanel::setWorkflows(const QList<CustomWorkflowDef>& defs) {
    defs_ = defs;
    rebuild();
}

void WorkflowBuilderPanel::rebuild() {
    if (listLayout_ == nullptr) {
        return;
    }
    clearLayout(listLayout_);

    if (defs_.isEmpty()) {
        auto* empty = new QLabel(QStringLiteral("No custom workflows yet — create your first one above."), this);
        empty->setStyleSheet(mutedLabel());
        listLayout_->addWidget(empty);
        return;
    }

    for (const auto& def : defs_) {
        auto* row = new QWidget(this);
        row->setAttribute(Qt::WA_StyledBackground, true);
        row->setStyleSheet(
            QStringLiteral("QWidget { background-color: rgba(13,20,32,170); border: 1px solid rgba(255,255,255,28); border-radius: 10px; }"));
        auto* rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(10, 6, 10, 6);
        rowLayout->setSpacing(8);

        auto* textBox = new QWidget(row);
        textBox->setStyleSheet(QStringLiteral("background: transparent; border: none;"));
        auto* textLayout = new QVBoxLayout(textBox);
        textLayout->setContentsMargins(0, 0, 0, 0);
        textLayout->setSpacing(1);
        auto* nameLabel = new QLabel(def.name, textBox);
        nameLabel->setStyleSheet(
            QString("color: %1; font-family: 'Segoe UI'; font-size: 12px; font-weight: 700; border: none; background: transparent;")
                .arg(kTextPrimary));
        auto* summaryLabel = new QLabel(triggerSummary(def) + QStringLiteral("  →  ") + actionSummary(def), textBox);
        summaryLabel->setWordWrap(true);
        summaryLabel->setStyleSheet(
            QString("color: %1; font-family: 'Segoe UI'; font-size: 10px; border: none; background: transparent;")
                .arg(kTextSecondary));
        textLayout->addWidget(nameLabel);
        textLayout->addWidget(summaryLabel);
        rowLayout->addWidget(textBox, 1);

        auto* enabledBox = new QCheckBox(row);
        enabledBox->setChecked(def.enabled);
        enabledBox->setToolTip(QStringLiteral("Enabled"));
        QObject::connect(enabledBox, &QCheckBox::toggled, this, [this, id = def.id](bool on) {
            emit enabledToggled(id, on);
        });
        rowLayout->addWidget(enabledBox);

        auto* runBtn = new QToolButton(row);
        runBtn->setText(QStringLiteral("▶"));
        runBtn->setFixedSize(26, 26);
        runBtn->setCursor(Qt::PointingHandCursor);
        runBtn->setToolTip(QStringLiteral("Run now"));
        runBtn->setStyleSheet(
            QStringLiteral("QToolButton { background-color: rgba(52,211,153,40); color: #34d399; border: 1px solid rgba(52,211,153,110); border-radius: 13px; font-size: 11px; }"
                           "QToolButton:hover { background-color: rgba(52,211,153,90); color: #ffffff; }"));
        QObject::connect(runBtn, &QToolButton::clicked, this, [this, id = def.id]() { emit runRequested(id); });
        rowLayout->addWidget(runBtn);

        auto* delBtn = new QToolButton(row);
        delBtn->setText(QStringLiteral("✕"));
        delBtn->setFixedSize(26, 26);
        delBtn->setCursor(Qt::PointingHandCursor);
        delBtn->setToolTip(QStringLiteral("Delete workflow"));
        delBtn->setStyleSheet(
            QString("QToolButton { background: transparent; color: %1; border: none; font-size: 12px; }"
                    "QToolButton:hover { color: #f87171; }")
                .arg(kTextMuted));
        QObject::connect(delBtn, &QToolButton::clicked, this, [this, id = def.id]() { emit deleteRequested(id); });
        rowLayout->addWidget(delBtn);

        listLayout_->addWidget(row);
    }
}
