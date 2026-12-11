#include "runtime/dashboard/conversations_panel.hpp"

#include <QDateTime>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QLayout>
#include <QLayoutItem>
#include <QLineEdit>
#include <QPushButton>
#include <QComboBox>
#include <QScrollArea>
#include <QTextDocument>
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

QString groupNameFor(const QDateTime& updatedLocal, const QDate& today) {
    const QDate d = updatedLocal.date();
    if (d == today) {
        return QStringLiteral("Today");
    }
    if (d == today.addDays(-1)) {
        return QStringLiteral("Yesterday");
    }
    if (d >= today.addDays(-7)) {
        return QStringLiteral("Previous 7 days");
    }
    return QStringLiteral("Older");
}

QString timeLabelFor(const QDateTime& updatedLocal, const QDate& today) {
    if (updatedLocal.date() == today) {
        return updatedLocal.toString(QStringLiteral("HH:mm"));
    }
    return updatedLocal.toString(QStringLiteral("MMM d"));
}

}  // namespace

ConversationsPanel::ConversationsPanel(QWidget* parent) : QWidget(parent) {
    setFixedWidth(272);
    setAttribute(Qt::WA_StyledBackground, true);
    setStyleSheet(
        QStringLiteral("QWidget { background-color: rgba(7, 12, 22, 205); }"));

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(10, 10, 10, 10);
    layout->setSpacing(8);

    auto* newChatBtn = new QPushButton(QStringLiteral("+  New Chat"), this);
    newChatBtn->setFixedHeight(38);
    newChatBtn->setCursor(Qt::PointingHandCursor);
    newChatBtn->setStyleSheet(
        QStringLiteral(
            "QPushButton {"
            "  background-color: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #1d4ed8, stop:1 #0284c7);"
            "  color: #ffffff; border: 1px solid rgba(125,211,252,140); border-radius: 10px;"
            "  font-family: 'Segoe UI'; font-size: 12px; font-weight: 700; text-align: left; padding-left: 14px;"
            "}"
            "QPushButton:hover { background-color: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #2563eb, stop:1 #0ea5e9); }"));
    QObject::connect(newChatBtn, &QPushButton::clicked, this, [this]() { emit newChatRequested(); });
    layout->addWidget(newChatBtn);

    searchInput_ = new QLineEdit(this);
    searchInput_->setPlaceholderText(QStringLiteral("Search chats"));
    searchInput_->setMinimumHeight(32);
    searchInput_->setStyleSheet(
        QString("QLineEdit {"
                "  background-color: rgba(13,20,32,220); color: %1; border: 1px solid rgba(255,255,255,36);"
                "  border-radius: 9px; padding: 4px 12px; font-family: 'Segoe UI'; font-size: 11px;"
                "}"
                "QLineEdit:focus { border: 1px solid %2; }"
                "QLineEdit::placeholder { color: %3; }")
            .arg(kTextPrimary, kAccentCyan, kTextMuted));
    QObject::connect(searchInput_, &QLineEdit::textChanged, this, [this](const QString&) { rebuild(); });
    layout->addWidget(searchInput_);

    folderCombo_ = new QComboBox(this);
    folderCombo_->addItems({QStringLiteral("All chats"), QStringLiteral("Pinned"), QStringLiteral("Unfiled")});
    folderCombo_->setStyleSheet(
        QString("QComboBox {"
                "  background-color: rgba(13,20,32,220); color: %1; border: 1px solid rgba(255,255,255,36);"
                "  border-radius: 9px; padding: 4px 10px; font-family: 'Segoe UI'; font-size: 11px;"
                "}"
                "QComboBox::drop-down { border: none; width: 22px; }"
                "QComboBox QAbstractItemView { background-color: #0d1420; color: %1; selection-background-color: #123a52; }")
            .arg(kTextPrimary));
    QObject::connect(folderCombo_, &QComboBox::currentTextChanged, this,
                     [this](const QString&) { rebuild(); });
    layout->addWidget(folderCombo_);

    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setStyleSheet(
        "QScrollArea { background: transparent; border: none; }"
        "QScrollArea > QWidget > QWidget { background: transparent; }");
    auto* container = new QWidget(scroll);
    container->setStyleSheet(QStringLiteral("background: transparent; border: none;"));
    listLayout_ = new QVBoxLayout(container);
    listLayout_->setContentsMargins(0, 0, 0, 0);
    listLayout_->setSpacing(3);
    scroll->setWidget(container);
    layout->addWidget(scroll, 1);
}

void ConversationsPanel::setConversations(const QList<codebeat::dashboard::Conversation>& items,
                                          const QString& activeId) {
    items_ = items;
    activeId_ = activeId;
    // Cache searchable plain text per conversation (keyed by updatedAt so
    // unchanged chats are not re-parsed on every save).
    for (const auto& conv : items_) {
        if (plainCacheAt_.value(conv.id) != conv.updatedAt) {
            QTextDocument doc;
            doc.setHtml(conv.html);
            plainCache_[conv.id] = doc.toPlainText().toLower();
            plainCacheAt_[conv.id] = conv.updatedAt;
        }
    }
    rebuild();
}

void ConversationsPanel::rebuild() {
    if (listLayout_ == nullptr) {
        return;
    }
    clearLayout(listLayout_);

    const QString filter = searchInput_ != nullptr ? searchInput_->text().trimmed().toLower() : QString{};
    const QDate today = QDate::currentDate();

    // Refresh folder filter items from the data (preserving selection).
    if (folderCombo_ != nullptr) {
        QStringList folders{QStringLiteral("All chats"), QStringLiteral("Pinned"), QStringLiteral("Unfiled")};
        for (const auto& conv : items_) {
            if (!conv.folder.isEmpty() && !folders.contains(conv.folder)) {
                folders.append(conv.folder);
            }
        }
        const QString currentSel = folderCombo_->currentText();
        QStringList existing;
        for (int i = 0; i < folderCombo_->count(); ++i) {
            existing.append(folderCombo_->itemText(i));
        }
        if (existing != folders) {
            folderCombo_->blockSignals(true);
            folderCombo_->clear();
            folderCombo_->addItems(folders);
            folderCombo_->setCurrentText(folders.contains(currentSel) ? currentSel : QStringLiteral("All chats"));
            folderCombo_->blockSignals(false);
        }
    }
    const QString folderSel = folderCombo_ != nullptr ? folderCombo_->currentText() : QStringLiteral("All chats");
    auto passesFolder = [&folderSel](const codebeat::dashboard::Conversation& c) {
        if (folderSel == QStringLiteral("All chats")) {
            return true;
        }
        if (folderSel == QStringLiteral("Pinned")) {
            return c.pinned;
        }
        if (folderSel == QStringLiteral("Unfiled")) {
            return c.folder.isEmpty();
        }
        return c.folder == folderSel;
    };

    QString currentGroup;
    int shown = 0;
    for (const auto& conv : items_) {
        if (!passesFolder(conv)) {
            continue;
        }
        if (!filter.isEmpty() && !conv.title.toLower().contains(filter) &&
            !plainCache_.value(conv.id).contains(filter)) {
            continue;
        }
        ++shown;
        const QDateTime updated = QDateTime::fromString(conv.updatedAt, Qt::ISODate).toLocalTime();
        const QString group = (folderSel == QStringLiteral("All chats") && conv.pinned)
            ? QStringLiteral("Pinned")
            : (updated.isValid() ? groupNameFor(updated, today) : QStringLiteral("Older"));
        if (group != currentGroup) {
            currentGroup = group;
            auto* groupLabel = new QLabel(group, this);
            groupLabel->setStyleSheet(
                QString("color: %1; font-family: 'Segoe UI'; font-size: 9px; font-weight: 700; border: none; background: transparent; margin-top: 6px; padding-left: 4px;")
                    .arg(kTextMuted));
            listLayout_->addWidget(groupLabel);
        }

        const bool active = (conv.id == activeId_);
        auto* row = new QWidget(this);
        row->setProperty("convId", conv.id);
        row->installEventFilter(this);
        auto* rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(2, 1, 2, 1);
        rowLayout->setSpacing(4);

        auto* titleBtn = new QPushButton(row);
        titleBtn->setProperty("convId", conv.id);
        titleBtn->installEventFilter(this);
        titleBtn->setCursor(Qt::PointingHandCursor);
        const QString shownTitle = conv.title.isEmpty() ? QStringLiteral("New Chat") : conv.title;
        titleBtn->setText(shownTitle);
        titleBtn->setToolTip(shownTitle);
        titleBtn->setStyleSheet(
            active
                ? QStringLiteral(
                      "QPushButton {"
                      "  background-color: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #1d4ed8, stop:1 #0284c7);"
                      "  color: #ffffff; border: 1px solid rgba(125,211,252,120); border-radius: 8px;"
                      "  text-align: left; padding: 6px 10px; font-family: 'Segoe UI'; font-size: 11px; font-weight: 600;"
                      "}")
                : QStringLiteral(
                      "QPushButton { background-color: transparent; color: #c3d4e8; border: 1px solid transparent; border-radius: 8px;"
                      "  text-align: left; padding: 6px 10px; font-family: 'Segoe UI'; font-size: 11px; }"
                      "QPushButton:hover { background-color: rgba(56,189,248,26); color: #ffffff; }"));
        QObject::connect(titleBtn, &QPushButton::clicked, this, [this, id = conv.id]() {
            emit conversationSelected(id);
        });
        rowLayout->addWidget(titleBtn, 1);

        auto* timeLabel = new QLabel(updated.isValid() ? timeLabelFor(updated, today) : QString{}, row);
        timeLabel->setStyleSheet(
            QString("color: %1; font-size: 9px; border: none; background: transparent;").arg(kTextMuted));
        rowLayout->addWidget(timeLabel);

        auto* pinBtn = new QToolButton(row);
        pinBtn->setText(QStringLiteral("📌"));
        pinBtn->setFixedSize(22, 22);
        pinBtn->setCursor(Qt::PointingHandCursor);
        pinBtn->setToolTip(conv.pinned ? QStringLiteral("Unpin chat") : QStringLiteral("Pin chat"));
        pinBtn->setStyleSheet(
            QString("QToolButton { background: transparent; color: %1; border: none; font-size: 11px; }"
                    "QToolButton:hover { color: #38bdf8; }")
                .arg(conv.pinned ? QStringLiteral("#38bdf8") : kTextMuted));
        QObject::connect(pinBtn, &QToolButton::clicked, this, [this, id = conv.id]() {
            emit pinRequested(id);
        });
        rowLayout->addWidget(pinBtn);

        auto* folderBtn = new QToolButton(row);
        folderBtn->setText(QStringLiteral("📁"));
        folderBtn->setFixedSize(22, 22);
        folderBtn->setCursor(Qt::PointingHandCursor);
        folderBtn->setToolTip(conv.folder.isEmpty() ? QStringLiteral("Move to folder…")
                                                    : QStringLiteral("Folder: ") + conv.folder);
        folderBtn->setStyleSheet(
            QString("QToolButton { background: transparent; color: %1; border: none; font-size: 11px; }"
                    "QToolButton:hover { color: #38bdf8; }")
                .arg(conv.folder.isEmpty() ? kTextMuted : QStringLiteral("#38bdf8")));
        QObject::connect(folderBtn, &QToolButton::clicked, this, [this, id = conv.id]() {
            emit folderRequested(id);
        });
        rowLayout->addWidget(folderBtn);

        auto* exportBtn = new QToolButton(row);
        exportBtn->setText(QStringLiteral("⬇"));
        exportBtn->setFixedSize(20, 20);
        exportBtn->setCursor(Qt::PointingHandCursor);
        exportBtn->setToolTip(QStringLiteral("Export chat"));
        exportBtn->setStyleSheet(
            QString("QToolButton { background: transparent; color: %1; border: none; font-size: 11px; }"
                    "QToolButton:hover { color: #38bdf8; }")
                .arg(kTextMuted));
        QObject::connect(exportBtn, &QToolButton::clicked, this, [this, id = conv.id]() {
            emit exportRequested(id);
        });
        rowLayout->addWidget(exportBtn);

        auto* delBtn = new QToolButton(row);
        delBtn->setText(QStringLiteral("✕"));
        delBtn->setFixedSize(20, 20);
        delBtn->setCursor(Qt::PointingHandCursor);
        delBtn->setToolTip(QStringLiteral("Delete chat"));
        delBtn->setStyleSheet(
            QString("QToolButton { background: transparent; color: %1; border: none; font-size: 10px; }"
                    "QToolButton:hover { color: #f87171; }")
                .arg(kTextMuted));
        QObject::connect(delBtn, &QToolButton::clicked, this, [this, id = conv.id]() {
            emit conversationDeleted(id);
        });
        rowLayout->addWidget(delBtn);

        listLayout_->addWidget(row);
    }

    if (shown == 0) {
        auto* empty = new QLabel(items_.isEmpty() ? QStringLiteral("No conversations yet.\nStart a new chat above.")
                                                  : QStringLiteral("No chats match your search."),
                                 this);
        empty->setWordWrap(true);
        empty->setStyleSheet(
            QString("color: %1; font-size: 11px; border: none; background: transparent; padding: 8px 4px;")
                .arg(kTextMuted));
        listLayout_->addWidget(empty);
    }
    listLayout_->addStretch();
}

bool ConversationsPanel::eventFilter(QObject* watched, QEvent* event) {
    if (event->type() == QEvent::MouseButtonDblClick) {
        const QString id = watched->property("convId").toString();
        if (!id.isEmpty()) {
            emit renameRequested(id);
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}
