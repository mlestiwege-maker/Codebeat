#pragma once

#include <QList>
#include <QMap>
#include <QString>
#include <QWidget>

#include "runtime/dashboard/chat_store.hpp"

QT_BEGIN_NAMESPACE
class QComboBox;
class QLineEdit;
class QVBoxLayout;
QT_END_NAMESPACE

// ChatGPT-style conversation history sidebar for the Chat tab: New Chat
// button, title search, and conversations grouped Today / Yesterday /
// Previous 7 days / Older. Click switches, double-click renames, ✕ deletes.
// Data comes from MainWindow's ChatStore via setConversations().
class ConversationsPanel final : public QWidget {
    Q_OBJECT

public:
    explicit ConversationsPanel(QWidget* parent = nullptr);

    void setConversations(const QList<codebeat::dashboard::Conversation>& items,
                          const QString& activeId);

signals:
    void conversationSelected(const QString& id);
    void conversationDeleted(const QString& id);
    void exportRequested(const QString& id);
    void pinRequested(const QString& id);
    void folderRequested(const QString& id);
    void renameRequested(const QString& id);
    void newChatRequested();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void rebuild();

    QList<codebeat::dashboard::Conversation> items_;
    QString activeId_;
    QMap<QString, QString> plainCache_;
    QMap<QString, QString> plainCacheAt_;
    QLineEdit* searchInput_{nullptr};
    QComboBox* folderCombo_{nullptr};
    QVBoxLayout* listLayout_{nullptr};
};
