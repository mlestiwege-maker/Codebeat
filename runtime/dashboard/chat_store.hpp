#pragma once

#include <QList>
#include <QString>
#include <QVector>

namespace codebeat::dashboard {

// One stored conversation: metadata plus an HTML snapshot of the chat
// transcript (the exact QTextEdit HTML, so rich replies render identically
// when a conversation is reopened). Title is auto-derived from the first
// user message until the user renames it.
struct Conversation {
    QString id;
    QString title;
    QString createdAt;  // ISO 8601 UTC
    QString updatedAt;  // ISO 8601 UTC
    QString html;
    bool pinned{false};
    QString folder;
    QString model;  // empty = global default model
};

// Persistent multi-conversation store backed by one JSON file
// (data/processed/conversations.json). Replaces the old single
// chat_history.html blob; MainWindow still mirrors the active
// conversation there for backward compatibility.
class ChatStore final {
public:
    // Caps retained history so the JSON file stays a sane size.
    static constexpr int kMaxConversations = 50;

    bool load(const QString& path);
    bool save() const;

    const QString& path() const { return path_; }

    // Sorted pinned-first, then most-recently-updated first.
    QList<Conversation> conversations() const;
    const Conversation* find(const QString& id) const;

    // Creates an empty conversation and returns its id (does not save;
    // call save() — MainWindow's saveChat() does this on every update).
    QString createConversation(const QString& title = {});

    // Replaces the HTML snapshot, bumps updatedAt, and adopts
    // suggestedTitle when the current title is still the default.
    bool upsertHtml(const QString& id, const QString& html, const QString& suggestedTitle = {});
    bool renameConversation(const QString& id, const QString& title);
    bool setPinned(const QString& id, bool pinned);
    bool setFolder(const QString& id, const QString& folder);
    bool setModel(const QString& id, const QString& model);
    bool removeConversation(const QString& id);

    // Adopts conversations present in `other` but missing here (used when
    // another process/instance saved newer history since our load).
    void mergeFrom(const ChatStore& other);

    QString activeId() const { return activeId_; }
    void setActiveId(const QString& id) { activeId_ = id; }

    bool isEmpty() const { return items_.isEmpty(); }
    int count() const { return static_cast<int>(items_.size()); }

    // First "You:" line in the transcript (tags stripped), capped; empty
    // when the HTML has no user message yet.
    static QString deriveTitleFromHtml(const QString& html);

private:
    void trimToCap();

    QString path_;
    QVector<Conversation> items_;
    QString activeId_;
};

}  // namespace codebeat::dashboard
