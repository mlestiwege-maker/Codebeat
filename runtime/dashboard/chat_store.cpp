#include "runtime/dashboard/chat_store.hpp"

#include <QDateTime>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QTextDocument>
#include <QUuid>

#include <algorithm>

namespace codebeat::dashboard {

namespace {

QString nowIso() {
    return QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
}

}  // namespace

bool ChatStore::load(const QString& path) {
    path_ = path;
    items_.clear();
    activeId_.clear();

    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return false;
    }
    QJsonParseError err;
    const auto doc = QJsonDocument::fromJson(f.readAll(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        return false;
    }
    const auto root = doc.object();
    activeId_ = root.value(QStringLiteral("activeId")).toString();
    for (const auto& v : root.value(QStringLiteral("conversations")).toArray()) {
        const auto o = v.toObject();
        Conversation c;
        c.id = o.value(QStringLiteral("id")).toString();
        c.title = o.value(QStringLiteral("title")).toString();
        c.createdAt = o.value(QStringLiteral("createdAt")).toString();
        c.updatedAt = o.value(QStringLiteral("updatedAt")).toString();
        c.html = o.value(QStringLiteral("html")).toString();
        c.pinned = o.value(QStringLiteral("pinned")).toBool(false);
        c.folder = o.value(QStringLiteral("folder")).toString();
        c.model = o.value(QStringLiteral("model")).toString();
        if (!c.id.isEmpty()) {
            items_.push_back(c);
        }
    }
    trimToCap();
    return true;
}

bool ChatStore::save() const {
    if (path_.isEmpty()) {
        return false;
    }
    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("activeId"), activeId_);
    QJsonArray arr;
    for (const auto& c : items_) {
        QJsonObject o;
        o.insert(QStringLiteral("id"), c.id);
        o.insert(QStringLiteral("title"), c.title);
        o.insert(QStringLiteral("createdAt"), c.createdAt);
        o.insert(QStringLiteral("updatedAt"), c.updatedAt);
        o.insert(QStringLiteral("html"), c.html);
        o.insert(QStringLiteral("pinned"), c.pinned);
        o.insert(QStringLiteral("folder"), c.folder);
        o.insert(QStringLiteral("model"), c.model);
        arr.append(o);
    }
    root.insert(QStringLiteral("conversations"), arr);

    QSaveFile f(path_);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        return false;
    }
    f.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
    return f.commit();
}

QList<Conversation> ChatStore::conversations() const {
    QList<Conversation> out(items_.begin(), items_.end());
    std::sort(out.begin(), out.end(), [](const Conversation& a, const Conversation& b) {
        if (a.pinned != b.pinned) {
            return a.pinned;
        }
        return a.updatedAt > b.updatedAt;
    });
    return out;
}

const Conversation* ChatStore::find(const QString& id) const {
    for (const auto& c : items_) {
        if (c.id == id) {
            return &c;
        }
    }
    return nullptr;
}

QString ChatStore::createConversation(const QString& title) {
    Conversation c;
    c.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    c.title = title.trimmed().isEmpty() ? QStringLiteral("New Chat") : title.trimmed();
    c.createdAt = nowIso();
    c.updatedAt = c.createdAt;
    items_.push_back(c);
    trimToCap();
    return c.id;
}

bool ChatStore::upsertHtml(const QString& id, const QString& html, const QString& suggestedTitle) {
    for (auto& c : items_) {
        if (c.id != id) {
            continue;
        }
        c.html = html;
        c.updatedAt = nowIso();
        const QString sug = suggestedTitle.trimmed();
        if (!sug.isEmpty() && (c.title.isEmpty() || c.title == QStringLiteral("New Chat"))) {
            c.title = sug;
        }
        trimToCap();
        return true;
    }
    return false;
}

bool ChatStore::renameConversation(const QString& id, const QString& title) {
    for (auto& c : items_) {
        if (c.id == id) {
            const QString t = title.trimmed();
            if (!t.isEmpty()) {
                c.title = t;
            }
            return true;
        }
    }
    return false;
}

void ChatStore::mergeFrom(const ChatStore& other) {
    for (const auto& c : other.items_) {
        if (find(c.id) == nullptr) {
            items_.push_back(c);
        }
    }
}

bool ChatStore::setPinned(const QString& id, bool pinned) {
    for (auto& c : items_) {
        if (c.id == id) {
            c.pinned = pinned;
            return true;
        }
    }
    return false;
}

bool ChatStore::setFolder(const QString& id, const QString& folder) {
    for (auto& c : items_) {
        if (c.id == id) {
            c.folder = folder.trimmed();
            return true;
        }
    }
    return false;
}

bool ChatStore::setModel(const QString& id, const QString& model) {
    for (auto& c : items_) {
        if (c.id == id) {
            c.model = model.trimmed();
            return true;
        }
    }
    return false;
}

bool ChatStore::removeConversation(const QString& id) {
    for (int i = 0; i < items_.size(); ++i) {
        if (items_.at(i).id == id) {
            items_.removeAt(i);
            if (activeId_ == id) {
                activeId_.clear();
            }
            return true;
        }
    }
    return false;
}

QString ChatStore::deriveTitleFromHtml(const QString& html) {
    if (html.trimmed().isEmpty()) {
        return {};
    }
    QTextDocument doc;
    doc.setHtml(html);
    const QString plain = doc.toPlainText();
    const auto lines = plain.split('\n', Qt::SkipEmptyParts);
    for (const auto& line : lines) {
        const QString t = line.trimmed();
        const int idx = t.indexOf(QStringLiteral("You:"));
        if (idx >= 0) {
            const QString msg = t.mid(idx + 4).trimmed();
            // Skip raw voice-server JSON that older builds stored as a
            // user message — never a sane chat title.
            if (!msg.isEmpty() && !msg.startsWith(QStringLiteral("{")) &&
                !msg.contains(QStringLiteral("\"event\""))) {
                return msg.size() > 48 ? msg.left(47) + QStringLiteral("…") : msg;
            }
        }
    }
    for (const auto& line : lines) {
        const QString t = line.trimmed();
        // Skip the new-chat banner lines — they are not user content.
        if (t.isEmpty() || t.startsWith(QStringLiteral("[")) ||
            t.contains(QStringLiteral("NEW CHAT")) ||
            t.startsWith(QStringLiteral("New conversation started")) ||
            t.contains(QStringLiteral("Codebeat:"))) {
            continue;
        }
        return t.size() > 48 ? t.left(47) + QStringLiteral("…") : t;
    }
    return {};
}

void ChatStore::trimToCap() {
    if (items_.size() <= kMaxConversations) {
        return;
    }
    QList<Conversation> sorted = conversations();
    QVector<Conversation> kept;
    for (int i = 0; i < sorted.size() && kept.size() < kMaxConversations; ++i) {
        kept.push_back(sorted.at(i));
    }
    // Never drop the active conversation, even if it is stale.
    bool hasActive = false;
    for (const auto& c : kept) {
        hasActive = hasActive || (c.id == activeId_);
    }
    if (!hasActive && !activeId_.isEmpty()) {
        for (const auto& c : items_) {
            if (c.id == activeId_) {
                kept.push_back(c);
                break;
            }
        }
    }
    items_ = kept;
}

}  // namespace codebeat::dashboard
