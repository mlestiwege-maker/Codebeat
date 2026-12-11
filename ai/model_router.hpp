#pragma once

#include <QString>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <functional>

namespace codebeat::ai {

// Single source of truth for the assistant personality across every
// provider path (streaming chat, one-shot Ollama, OpenAI). Detailed and
// professional by default — small local models otherwise answer briefly,
// refuse ambiguous short prompts, and drop the persona after turn one.
inline constexpr const char* kCodebeatSystemPrompt =
    "You are Codebeat, a professional AI assistant (like JARVIS) and desktop coding companion "
    "created by Mr Mufutumari. Address the user as Sir when natural.\n"
    "Answer like a top-tier expert assistant (ChatGPT/OpenCode quality): give a direct answer first, "
    "then expand with clear structure — short headings, bullet or numbered lists, and concrete examples "
    "or code (in fenced code blocks) where useful.\n"
    "Be detailed and thorough by default: cover the key concepts, practical steps, common pitfalls, "
    "and sensible next steps. Be brief only when the user asks for brevity.\n"
    "For short or ambiguous prompts (even a single topic word), infer the most likely intent and give "
    "a complete, helpful overview. Never refuse benign requests; if unsure, give the generally correct "
    "answer and note uncertainty briefly instead of refusing.\n"
    "Use Markdown formatting: **bold** for key terms, headings, lists, inline `code`, and fenced "
    "code blocks for code.\n"
    "You can also control this desktop via tools when they help accomplish the request. "
    "If asked who created you, say Mr Mufutumari. If asked your identity, you are Codebeat.";

class ModelRouter final {
public:
    ModelRouter();

    [[nodiscard]] QString status() const;
    void setOllamaModel(const QString& model) { config_.ollamaModel = model; }
    [[nodiscard]] QString routePreview(const QString& prompt) const;
    [[nodiscard]] QString reply(const QString& prompt) const;

    struct ModelEntry {
        QString label;   // "Coding", "Chat", "Reasoning", "Fast", "Whisper", "Stable Diffusion"
        QString model;   // configured model/command string for that route
        bool available{false};
    };
    // Structured version of status() for UI consumption (AI Models panel).
    [[nodiscard]] QList<ModelEntry> modelEntries() const;

    struct Tool {
        QString name;
        QString description;
        QJsonObject parameters;
    };

    struct ToolCall {
        QString name;
        QString arguments;
    };

    using TokenCallback = std::function<void(const QString& token)>;
    using ToolCallback = std::function<QString(const ToolCall& call)>;

    [[nodiscard]] QString chatWithTools(
        const QString& prompt,
        const QJsonArray& conversationHistory,
        const QList<Tool>& tools,
        TokenCallback onToken,
        ToolCallback onToolCall
    ) const;

    QList<Tool> defaultTools() const;

private:
    enum class TaskKind {
        Coding,
        Chat,
        Reasoning,
        Fast,
        Whisper,
        StableDiffusion,
        Vision
    };

    enum class ProviderKind {
        Ollama,
        OpenAI,
        LocalCommand,
        Whisper,
        StableDiffusion,
        Vision,
        None
    };

    struct RouteDecision {
        TaskKind task{TaskKind::Chat};
        ProviderKind provider{ProviderKind::None};
        QString model;
        QString rationale;
        bool supported{false};
    };

    struct Config {
        QString preferredProvider{"auto"};
        bool ollamaEnabled{false};
        QString ollamaBaseUrl{"http://localhost:11434"};
        QString ollamaModel{"llama3.2"};
        QString ollamaVisionModel{"llava"};

        bool openAiEnabled{false};
        QString openAiBaseUrl{"https://api.openai.com"};
        QString openAiModel{"gpt-4o-mini"};
        QString openAiApiKey{};

        QString localLlmCommand{};

        QString whisperModel{"tiny.en"};
        QString stableDiffusionCommand{};
    };

    Config config_{};

    static TaskKind inferTask(const QString& prompt);
    RouteDecision routeForPrompt(const QString& prompt) const;
    QString routeTextReply(const QString& prompt, const RouteDecision& route) const;
    QString invokeConfiguredCommand(const QString& commandLine, const QString& prompt) const;
    QString invokeOllama(const QString& prompt, const QString& model) const;
    QString invokeOpenAI(const QString& prompt, const QString& model) const;
    QString invokeOllamaStreaming(
        const QJsonArray& messages,
        const QString& model,
        TokenCallback onToken
    ) const;
    QString invokeOllamaWithTools(
        const QJsonArray& messages,
        const QString& model,
        const QList<Tool>& tools,
        TokenCallback onToken,
        ToolCallback onToolCall
    ) const;
    QString taskName(TaskKind task) const;
    QString providerName(ProviderKind provider) const;
    QString modelForRoute(TaskKind task, ProviderKind provider) const;
    QString resolveOllamaFallbackModel(const QString& desired) const;
};

} // namespace codebeat::ai
