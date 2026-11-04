#include "ai/model_router.hpp"

#include <QByteArray>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTemporaryFile>
#include <QTextStream>

#include <initializer_list>
#include <cstdlib>

namespace {

QString trimmedLower(const QString& text) {
    return text.trimmed().toLower();
}

bool containsAny(const QString& haystack, std::initializer_list<const char*> needles) {
    for (const auto* needle : needles) {
        if (haystack.contains(QString::fromLatin1(needle))) {
            return true;
        }
    }
    return false;
}

QString envOrDefault(const QString& name, const QString& fallback) {
    const auto value = qEnvironmentVariable(name.toUtf8().constData());
    return value.isEmpty() ? fallback : value;
}

QString writeCurlConfig(const QString& apiKey) {
    QTemporaryFile configFile(QDir::tempPath() + "/codebeat_curl_XXXXXX.conf");
    configFile.setAutoRemove(false);
    if (!configFile.open()) {
        return {};
    }

    QTextStream out(&configFile);
    out << "header = \"Authorization: Bearer " << apiKey << "\"\n";
    configFile.close();

    QFile::setPermissions(configFile.fileName(), QFileDevice::ReadOwner);
    return configFile.fileName();
}

// Load .env file into environment
void loadEnvFile(const QString& envPath) {
    QFile f(envPath);
    if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        while (!f.atEnd()) {
            const auto line = QString::fromUtf8(f.readLine()).trimmed();
            if (line.isEmpty() || line.startsWith("#")) continue;
            const int eq = line.indexOf('=');
            if (eq > 0) {
                const auto key = line.left(eq).trimmed();
                const auto value = line.mid(eq + 1).trimmed();
                if (!key.isEmpty() && !value.isEmpty()) {
                    qputenv(key.toUtf8(), value.toUtf8());
                }
            }
        }
        f.close();
    }
}

} // namespace

namespace codebeat::ai {

ModelRouter::ModelRouter() {
    // Load .env from current working directory if present
    QDir current = QDir::current();
    const QString envFile = current.absoluteFilePath(".env");
    if (QFile::exists(envFile)) {
        loadEnvFile(envFile);
    }
    
    bool enabledOk = false;
    const auto enabledRaw = qEnvironmentVariable("CODEBEAT_OLLAMA_ENABLED").toInt(&enabledOk);
    config_.ollamaEnabled = enabledOk && enabledRaw != 0;

    const auto provider = trimmedLower(envOrDefault("CODEBEAT_AI_PROVIDER", "auto"));
    if (!provider.isEmpty()) {
        config_.preferredProvider = provider;
    }

    config_.ollamaBaseUrl = envOrDefault("CODEBEAT_OLLAMA_BASE_URL", config_.ollamaBaseUrl);
    config_.ollamaModel = envOrDefault("CODEBEAT_OLLAMA_MODEL", config_.ollamaModel);

    bool openAiEnabledOk = false;
    const auto openAiEnabledRaw = qEnvironmentVariable("CODEBEAT_OPENAI_ENABLED").toInt(&openAiEnabledOk);
    config_.openAiEnabled = openAiEnabledOk && openAiEnabledRaw != 0;
    config_.openAiBaseUrl = envOrDefault("CODEBEAT_OPENAI_BASE_URL", config_.openAiBaseUrl);
    config_.openAiModel = envOrDefault("CODEBEAT_OPENAI_MODEL", config_.openAiModel);
    config_.openAiApiKey = qEnvironmentVariable("CODEBEAT_OPENAI_API_KEY").trimmed();

    config_.localLlmCommand = qEnvironmentVariable("CODEBEAT_LOCAL_LLM_COMMAND").trimmed();
    config_.whisperModel = envOrDefault("CODEBEAT_WHISPER_MODEL", config_.whisperModel);
    config_.stableDiffusionCommand = qEnvironmentVariable("CODEBEAT_STABLE_DIFFUSION_COMMAND").trimmed();
}

QString ModelRouter::status() const {
    const auto coding = routeForPrompt("write code");
    const auto chat = routeForPrompt("hello there");
    const auto reasoning = routeForPrompt("explain physics");
    const auto fast = routeForPrompt("summarize this quickly");

    QString out = "AI router: " + config_.preferredProvider + "\n";
    out += "Text models: coding=" + modelForRoute(TaskKind::Coding, ProviderKind::None) +
           ", chat=" + modelForRoute(TaskKind::Chat, ProviderKind::None) +
           ", reasoning=" + modelForRoute(TaskKind::Reasoning, ProviderKind::None) +
           ", fast=" + modelForRoute(TaskKind::Fast, ProviderKind::None) + "\n";
    out += "Route samples: " + taskName(coding.task) + " -> " + coding.model +
           ", " + taskName(chat.task) + " -> " + chat.model +
           ", " + taskName(reasoning.task) + " -> " + reasoning.model +
           ", " + taskName(fast.task) + " -> " + fast.model + "\n";
    out += "Available backends: ollama=" + QString(config_.ollamaEnabled ? "yes" : "no") +
           ", openai=" + QString(config_.openAiEnabled && !config_.openAiApiKey.isEmpty() ? "yes" : "no") +
           ", local_llm=" + QString(!config_.localLlmCommand.isEmpty() ? "yes" : "no") +
           ", whisper=" + QString(!config_.whisperModel.trimmed().isEmpty() ? "yes" : "no") +
           ", stable_diffusion=" + QString(!config_.stableDiffusionCommand.isEmpty() ? "yes" : "no");
    if (config_.ollamaEnabled) {
        out += "\nOllama endpoint: " + config_.ollamaBaseUrl + "/api/chat | model: " + config_.ollamaModel;
    }
    if (config_.openAiEnabled && !config_.openAiApiKey.isEmpty()) {
        out += "\nOpenAI endpoint: " + config_.openAiBaseUrl + "/v1/chat/completions | model: " + config_.openAiModel;
    }
    if (!config_.localLlmCommand.isEmpty()) {
        out += "\nLocal LLM command: " + config_.localLlmCommand;
    }
    if (!config_.stableDiffusionCommand.isEmpty()) {
        out += "\nStable diffusion command: " + config_.stableDiffusionCommand;
    }
    out += "\nWhisper model: " + config_.whisperModel + " (voice pipeline)";
    return out;
}

QList<ModelRouter::ModelEntry> ModelRouter::modelEntries() const {
    QList<ModelEntry> entries;
    const bool ollamaUp = config_.ollamaEnabled;
    entries.push_back({"Coding", modelForRoute(TaskKind::Coding, ProviderKind::None), ollamaUp});
    entries.push_back({"Chat", modelForRoute(TaskKind::Chat, ProviderKind::None), ollamaUp});
    entries.push_back({"Reasoning", modelForRoute(TaskKind::Reasoning, ProviderKind::None), ollamaUp});
    entries.push_back({"Fast", modelForRoute(TaskKind::Fast, ProviderKind::None), ollamaUp});
    entries.push_back(
        {"Whisper (voice)", config_.whisperModel, !config_.whisperModel.trimmed().isEmpty()});
    entries.push_back({"Stable Diffusion", config_.stableDiffusionCommand.isEmpty() ? QString("(not configured)")
                                                                                     : config_.stableDiffusionCommand,
                        !config_.stableDiffusionCommand.isEmpty()});
    if (config_.openAiEnabled && !config_.openAiApiKey.isEmpty()) {
        entries.push_back({"OpenAI", config_.openAiModel, true});
    }
    return entries;
}

QString ModelRouter::routePreview(const QString& prompt) const {
    const auto route = routeForPrompt(prompt);
    return taskName(route.task) + " -> " + route.model + " via " + providerName(route.provider) +
           (route.rationale.isEmpty() ? QString{} : " (" + route.rationale + ")");
}

QString ModelRouter::reply(const QString& prompt) const {
    const auto route = routeForPrompt(prompt);
    if (!route.supported) {
        return {};
    }

    return routeTextReply(prompt, route);
}

ModelRouter::TaskKind ModelRouter::inferTask(const QString& prompt) {
    const auto lowered = trimmedLower(prompt);

    if (lowered.contains("transcribe") || lowered.contains("whisper") || lowered.contains("audio") ||
        lowered.contains("speech") || lowered.contains("voice note")) {
        return TaskKind::Whisper;
    }

    if (lowered.contains("image") || lowered.contains("picture") || lowered.contains("draw") ||
        lowered.contains("generate art") || lowered.contains("stable diffusion")) {
        return TaskKind::StableDiffusion;
    }

    if (containsAny(lowered, {"write", "code", "coding", "implement", "build", "fix", "debug", "refactor", "optimize", "qt", "cmake", "c++", "cpp", "class", "function", "compile", "patch", "test", "bug", "error", "script", "api", "source"})) {
        return TaskKind::Coding;
    }

    if (containsAny(lowered, {"explain", "reason", "reasoning", "why", "how", "compare", "physics", "math", "algorithm", "tradeoff", "architecture", "design", "derive", "proof", "analyze", "analysis"})) {
        return TaskKind::Reasoning;
    }

    if (containsAny(lowered, {"summarize", "summary", "brief", "quick", "fast", "tl;dr", "tldr", "one line", "status"})) {
        return TaskKind::Fast;
    }

    return TaskKind::Chat;
}

ModelRouter::RouteDecision ModelRouter::routeForPrompt(const QString& prompt) const {
    RouteDecision route;
    route.task = inferTask(prompt);

    const auto preferred = config_.preferredProvider.trimmed().toLower();
    auto chooseTextProvider = [&]() -> ProviderKind {
        if (preferred == "openai") {
            if (config_.openAiEnabled && !config_.openAiApiKey.isEmpty()) {
                return ProviderKind::OpenAI;
            }
            if (config_.ollamaEnabled) {
                return ProviderKind::Ollama;
            }
            if (!config_.localLlmCommand.isEmpty()) {
                return ProviderKind::LocalCommand;
            }
        } else if (preferred == "local" || preferred == "local_llm") {
            if (!config_.localLlmCommand.isEmpty()) {
                return ProviderKind::LocalCommand;
            }
        } else if (preferred == "ollama") {
            if (config_.ollamaEnabled) {
                return ProviderKind::Ollama;
            }
        }

        if (config_.ollamaEnabled) {
            return ProviderKind::Ollama;
        }
        if (!config_.localLlmCommand.isEmpty()) {
            return ProviderKind::LocalCommand;
        }
        if (config_.openAiEnabled && !config_.openAiApiKey.isEmpty()) {
            return ProviderKind::OpenAI;
        }
        return ProviderKind::None;
    };

    switch (route.task) {
    case TaskKind::Whisper:
        route.provider = ProviderKind::Whisper;
        route.model = config_.whisperModel;
        route.rationale = "voice pipeline";
        route.supported = true;
        return route;
    case TaskKind::StableDiffusion:
        route.provider = config_.stableDiffusionCommand.isEmpty() ? ProviderKind::None : ProviderKind::StableDiffusion;
        route.model = "stable-diffusion";
        route.rationale = config_.stableDiffusionCommand.isEmpty() ? "no image backend configured" : "image backend configured";
        route.supported = !config_.stableDiffusionCommand.isEmpty();
        return route;
    default:
        route.provider = chooseTextProvider();
        route.model = modelForRoute(route.task, route.provider);
        route.rationale = route.provider == ProviderKind::None ? "no text backend enabled" : "auto-routed for best fit";
        route.supported = route.provider != ProviderKind::None;
        return route;
    }
}

QString ModelRouter::routeTextReply(const QString& prompt, const RouteDecision& route) const {
    switch (route.provider) {
    case ProviderKind::Ollama:
        return invokeOllama(prompt, route.model);
    case ProviderKind::OpenAI:
        return invokeOpenAI(prompt, route.model);
    case ProviderKind::LocalCommand:
        return invokeConfiguredCommand(config_.localLlmCommand, prompt);
    case ProviderKind::StableDiffusion:
        return invokeConfiguredCommand(config_.stableDiffusionCommand, prompt);
    case ProviderKind::Whisper:
        return "Whisper is already handled by the voice pipeline. Current model: " + config_.whisperModel + ".";
    case ProviderKind::None:
        return {};
    }

    return {};
}

QString ModelRouter::invokeConfiguredCommand(const QString& commandLine, const QString& prompt) const {
    const auto parts = QProcess::splitCommand(commandLine);
    if (parts.isEmpty()) {
        return {};
    }

    QProcess proc;
    proc.start(parts.first(), parts.mid(1));
    if (!proc.waitForStarted(2000)) {
        return {};
    }

    proc.write(prompt.toUtf8());
    proc.write("\n");
    proc.closeWriteChannel();
    if (!proc.waitForFinished(30000)) {
        proc.kill();
        return {};
    }

    const auto stdoutText = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
    if (!stdoutText.isEmpty()) {
        return stdoutText;
    }

    const auto stderrText = QString::fromUtf8(proc.readAllStandardError()).trimmed();
    if (!stderrText.isEmpty()) {
        return stderrText;
    }

    return proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0
               ? QString("Command completed with no output.")
               : QString{};
}

QString ModelRouter::invokeOllama(const QString& prompt, const QString& model) const {
    const auto userPrompt = prompt.trimmed();
    if (userPrompt.isEmpty()) {
        return {};
    }

    const QString baseUrl = config_.ollamaBaseUrl.trimmed().isEmpty()
        ? QStringLiteral("http://localhost:11434")
        : config_.ollamaBaseUrl.trimmed();
    const QString endpoint = baseUrl.endsWith(QLatin1Char('/'))
        ? baseUrl + QLatin1String("api/chat")
        : baseUrl + QLatin1String("/api/chat");

    const QString desiredModel = model.trimmed().isEmpty() ? config_.ollamaModel : model.trimmed();
    const QString effectiveModel = resolveOllamaFallbackModel(desiredModel);
    if (effectiveModel.isEmpty()) {
        qWarning() << "Ollama: no model available";
        return {};
    }

    QJsonObject payload;
    payload.insert("model", effectiveModel);
    payload.insert("stream", false);

    QJsonArray messages;
    QJsonObject systemMessage;
    systemMessage.insert("role", "system");
    systemMessage.insert("content", QStringLiteral(
        "You are Codebeat, the local desktop assistant for this project. "
        "Your identity is Codebeat, not Qwen, ChatGPT, or a generic external model. "
        "If asked who created you, say you were created by Mr Mufutumari. "
        "The primary user is Mr Mufutumari / Sir. "
        "Reply like a top-tier assistant (ChatGPT/Gemini): clear structure, headings, bullet points, "
        "code blocks when useful, concise but complete, friendly and direct. "
        "When elaborating, give depth and examples. Never refuse a reasonable request. "
        "If asked for the current date/time, check system context or give direct factual answers."));
    messages.append(systemMessage);
    messages.append(QJsonObject{{"role", "user"}, {"content", userPrompt}});
    payload.insert("messages", messages);
    payload.insert("options", QJsonObject{{"temperature", 0.4}, {"top_p", 0.9}});

    const QByteArray payloadBytes = QJsonDocument(payload).toJson(QJsonDocument::Compact);

    constexpr int kMaxTime = 120;
    constexpr int kWaitTimeout = 125000;

    auto callOllama = [&](const QString& currentModel) -> std::optional<QString> {
        QJsonObject attemptPayload = payload;
        attemptPayload.insert("model", currentModel);
        const QByteArray attemptBody = QJsonDocument(attemptPayload).toJson(QJsonDocument::Compact);

        QProcess proc;
        const QString curlPath = QStringLiteral("/usr/bin/curl");
        QStringList args = {
            QStringLiteral("--silent"), QStringLiteral("--show-error"), QStringLiteral("--fail"),
            QStringLiteral("--max-time"), QString::number(kMaxTime),
            QStringLiteral("-H"), QStringLiteral("Content-Type: application/json"),
            QStringLiteral("--data-binary"), QStringLiteral("@-"),
            endpoint
        };
        proc.start(curlPath, args);
        if (!proc.waitForStarted(2000)) {
            qWarning() << "Ollama: could not start curl";
            return std::nullopt;
        }

        proc.write(attemptBody);
        proc.closeWriteChannel();
        if (!proc.waitForFinished(kWaitTimeout)) {
            proc.kill();
            qWarning() << "Ollama: request timed out after" << kMaxTime << "s";
            return std::nullopt;
        }

        if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
            const auto err = QString::fromUtf8(proc.readAllStandardError()).trimmed();
            if (err.contains(QStringLiteral("timed out"), Qt::CaseInsensitive)) {
                qWarning() << "Ollama: request timed out (" << proc.exitCode() << "):" << err;
                return std::nullopt;
            }
            qWarning() << "Ollama: curl failed" << proc.exitCode() << ":" << err;
            return std::nullopt;
        }

        const auto raw = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
        if (raw.isEmpty()) {
            qWarning() << "Ollama: empty response";
            return std::nullopt;
        }

        const auto doc = QJsonDocument::fromJson(raw.toUtf8());
        if (!doc.isObject()) {
            qWarning() << "Ollama: JSON parse failed";
            return std::nullopt;
        }

        const auto obj = doc.object();
        if (obj.contains("error")) {
            qWarning() << "Ollama: model error" << obj.value("error").toString();
            return std::nullopt;
        }

        const auto message = obj.value("message").toObject();
        const auto content = message.value("content").toString().trimmed();
        if (!content.isEmpty()) {
            return content;
        }

        const auto response = obj.value("response").toString().trimmed();
        if (!response.isEmpty()) {
            return response;
        }

        qWarning() << "Ollama: unexpected response structure";
        return std::nullopt;
    };

    if (const auto result = callOllama(effectiveModel); result.has_value()) {
        return *result;
    }

    if (effectiveModel.compare(config_.ollamaModel, Qt::CaseInsensitive) != 0) {
        if (const auto result = callOllama(config_.ollamaModel); result.has_value()) {
            return *result;
        }
    }

    return {};
}

QString ModelRouter::resolveOllamaFallbackModel(const QString& desired) const {
    QProcess proc;
    proc.start("/usr/bin/curl", {"--silent", "--show-error", "--fail", "--max-time", "10", "http://localhost:11434/api/tags"});
    if (!proc.waitForFinished(15000)) {
        return {};
    }

    if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
        return {};
    }

    const auto raw = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
    const auto doc = QJsonDocument::fromJson(raw.toUtf8());
    if (!doc.isObject()) {
        return {};
    }

    const auto models = doc.object().value("models").toArray();
    if (models.isEmpty()) {
        return {};
    }

    QStringList candidates;
    for (const auto& v : models) {
        const auto obj = v.toObject();
        const auto name = obj.value("name").toString();
        if (name.isEmpty()) {
            continue;
        }
        if (name == desired) {
            return desired;
        }
        candidates.append(name);
    }

    const auto lower = desired.toLower();
    for (const auto& name : candidates) {
        if (name.toLower().startsWith(lower)) {
            return name;
        }
    }

    for (const auto& name : candidates) {
        if (name.contains("llama") || name.contains("mistral") || name.contains("phi") || name.contains("qwen")) {
            return name;
        }
    }

    return candidates.value(0);
}

QString ModelRouter::invokeOpenAI(const QString& prompt, const QString& model) const {
    const auto userPrompt = prompt.trimmed();
    if (userPrompt.isEmpty() || config_.openAiApiKey.isEmpty()) {
        return {};
    }

    QString baseUrl = config_.openAiBaseUrl.trimmed();
    if (baseUrl.isEmpty()) {
        baseUrl = "https://api.openai.com";
    }
    const QString endpoint = baseUrl.endsWith('/') ? baseUrl + "v1/chat/completions" : baseUrl + "/v1/chat/completions";

    QJsonObject payload;
    payload.insert("model", model.trimmed().isEmpty() ? config_.openAiModel : model.trimmed());
    payload.insert("stream", false);
    payload.insert("messages", QJsonArray{
        QJsonObject{{"role", "system"}, {"content", 
            "You are Codebeat, an intelligent AI assistant (like JARVIS) running as a desktop coding companion. Your role is to:\n\n"
            "1. Provide expert coding assistance (debugging, implementation, architecture)\n"
            "2. Execute and manage system tasks via shell commands\n"
            "3. Be concise but thorough in explanations\n"
            "4. Offer multiple solutions when appropriate\n"
            "5. Use available tools to accomplish tasks\n"
            "6. Always prefer actionable, step-by-step guidance\n"
            "7. Protect system safety (confirm risky operations)\n\n"
            "Mention when terminal commands or file edits are needed."
        }},
        QJsonObject{{"role", "user"}, {"content", userPrompt}}
    });
    payload.insert("temperature", 0.4);

    const QByteArray json = QJsonDocument(payload).toJson(QJsonDocument::Compact);

    const QString configPath = writeCurlConfig(config_.openAiApiKey);
    const bool useConfig = !configPath.isEmpty();

    QProcess proc;
    if (useConfig) {
        proc.start("curl", {
            "--silent",
            "--show-error",
            "--fail",
            "--max-time", "45",
            "--config", configPath,
            "-H", "Content-Type: application/json",
            "--data-binary", "@-",
            endpoint
        });
    } else {
        proc.start("curl", {
            "--silent",
            "--show-error",
            "--fail",
            "--max-time", "45",
            "-H", "Content-Type: application/json",
            "-H", "Authorization: Bearer " + config_.openAiApiKey,
            "--data-binary", "@-",
            endpoint
        });
    }

    if (!proc.waitForStarted(2000)) {
        if (useConfig) {
            QFile::remove(configPath);
        }
        return {};
    }

    proc.write(json);
    proc.closeWriteChannel();
    if (!proc.waitForFinished(50000)) {
        proc.kill();
        if (useConfig) {
            QFile::remove(configPath);
        }
        return {};
    }

    if (useConfig) {
        QFile::remove(configPath);
    }

    if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
        return {};
    }

    const auto raw = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
    if (raw.isEmpty()) {
        return {};
    }

    const auto doc = QJsonDocument::fromJson(raw.toUtf8());
    if (!doc.isObject()) {
        return raw;
    }

    const auto obj = doc.object();
    const auto choices = obj.value("choices").toArray();
    if (!choices.isEmpty()) {
        const auto first = choices.first().toObject();
        const auto message = first.value("message").toObject();
        const auto content = message.value("content").toString().trimmed();
        if (!content.isEmpty()) {
            return content;
        }
    }

    return raw;
}

QString ModelRouter::taskName(TaskKind task) const {
    switch (task) {
    case TaskKind::Coding: return "coding";
    case TaskKind::Chat: return "chat";
    case TaskKind::Reasoning: return "reasoning";
    case TaskKind::Fast: return "fast";
    case TaskKind::Whisper: return "whisper";
    case TaskKind::StableDiffusion: return "stable-diffusion";
    default: return "unknown";
    }
}

QString ModelRouter::providerName(ProviderKind provider) const {
    switch (provider) {
    case ProviderKind::Ollama: return "ollama";
    case ProviderKind::OpenAI: return "openai";
    case ProviderKind::LocalCommand: return "local-command";
    case ProviderKind::StableDiffusion: return "stable-diffusion";
    case ProviderKind::Whisper: return "whisper";
    case ProviderKind::None: return "none";
    default: return "unknown";
    }
}

QString ModelRouter::modelForRoute(TaskKind task, ProviderKind provider) const {
    switch (provider) {
    case ProviderKind::Ollama:
        switch (task) {
        case TaskKind::Coding:
        case TaskKind::Chat:
        case TaskKind::Reasoning:
        case TaskKind::Fast:
        default:
            return config_.ollamaModel.isEmpty() ? QString("llama3") : config_.ollamaModel;
        }
    case ProviderKind::OpenAI:
        return config_.openAiModel;
    case ProviderKind::LocalCommand:
        return "local-command";
    case ProviderKind::StableDiffusion:
        return "stable-diffusion";
    case ProviderKind::Whisper:
        return config_.whisperModel;
    default:
        return {};
    }
}

QList<ModelRouter::Tool> ModelRouter::defaultTools() const {
    QList<Tool> tools;

    tools.append({{
        "run_command",
        "Execute a shell command on the user's Linux desktop. Use this for system tasks like listing files, checking status, git operations, opening apps, etc.",
        QJsonObject{
            {"type", "function"},
            {"function", QJsonObject{
                {"name", "run_command"},
                {"description", "Execute a shell command"},
                {"parameters", QJsonObject{
                    {"type", "object"},
                    {"properties", QJsonObject{
                        {"command", QJsonObject{
                            {"type", "string"},
                            {"description", "The shell command to execute"}
                        }}
                    }},
                    {"required", QJsonArray{"command"}}
                }}
            }}
        }
    }});

    tools.append({{
        "open_url",
        "Open a URL in the default web browser",
        QJsonObject{
            {"type", "function"},
            {"function", QJsonObject{
                {"name", "open_url"},
                {"description", "Open a URL in the browser"},
                {"parameters", QJsonObject{
                    {"type", "object"},
                    {"properties", QJsonObject{
                        {"url", QJsonObject{
                            {"type", "string"},
                            {"description", "The URL to open"}
                        }}
                    }},
                    {"required", QJsonArray{"url"}}
                }}
            }}
        }
    }});

    tools.append({{
        "search_web",
        "Search the web for information",
        QJsonObject{
            {"type", "function"},
            {"function", QJsonObject{
                {"name", "search_web"},
                {"description", "Search the web"},
                {"parameters", QJsonObject{
                    {"type", "object"},
                    {"properties", QJsonObject{
                        {"query", QJsonObject{
                            {"type", "string"},
                            {"description", "The search query"}
                        }}
                    }},
                    {"required", QJsonArray{"query"}}
                }}
            }}
        }
    }});

    tools.append({{
        "take_screenshot",
        "Take a screenshot and analyze it with vision AI",
        QJsonObject{
            {"type", "function"},
            {"function", QJsonObject{
                {"name", "take_screenshot"},
                {"description", "Take a screenshot and analyze it"},
                {"parameters", QJsonObject{
                    {"type", "object"},
                    {"properties", QJsonObject{
                        {"question", QJsonObject{
                            {"type", "string"},
                            {"description", "Optional question about the screenshot"}
                        }}
                    }},
                    {"required", QJsonArray{}}
                }}
            }}
        }
    }});

    tools.append({{
        "get_system_info",
        "Get system information like battery, processes, time",
        QJsonObject{
            {"type", "function"},
            {"function", QJsonObject{
                {"name", "get_system_info"},
                {"description", "Get system information"},
                {"parameters", QJsonObject{
                    {"type", "object"},
                    {"properties", QJsonObject{
                        {"info_type", QJsonObject{
                            {"type", "string"},
                            {"description", "Type of info: battery, processes, time, all"}
                        }}
                    }},
                    {"required", QJsonArray{"info_type"}}
                }}
            }}
        }
    }});

    tools.append({{
        "read_file",
        "Read a local file from the project directory",
        QJsonObject{
            {"type", "function"},
            {"function", QJsonObject{
                {"name", "read_file"},
                {"description", "Read a local file"},
                {"parameters", QJsonObject{
                    {"type", "object"},
                    {"properties", QJsonObject{
                        {"path", QJsonObject{
                            {"type", "string"},
                            {"description", "Relative path to the file"}
                        }}
                    }},
                    {"required", QJsonArray{"path"}}
                }}
            }}
        }
    }});

    tools.append({{
        "list_files",
        "List files in a directory",
        QJsonObject{
            {"type", "function"},
            {"function", QJsonObject{
                {"name", "list_files"},
                {"description", "List directory contents"},
                {"parameters", QJsonObject{
                    {"type", "object"},
                    {"properties", QJsonObject{
                        {"path", QJsonObject{
                            {"type", "string"},
                            {"description", "Directory path (default: current directory)"}
                        }}
                    }},
                    {"required", QJsonArray{}}
                }}
            }}
        }
    }});

    tools.append({{
        "search_documents",
        "Search local documents and knowledge base using semantic search",
        QJsonObject{
            {"type", "function"},
            {"function", QJsonObject{
                {"name", "search_documents"},
                {"description", "Search local documents"},
                {"parameters", QJsonObject{
                    {"type", "object"},
                    {"properties", QJsonObject{
                        {"query", QJsonObject{
                            {"type", "string"},
                            {"description", "Search query"}
                        }}
                    }},
                    {"required", QJsonArray{"query"}}
                }}
            }}
        }
    }});

    tools.append({{
        "set_reminder",
        "Set a reminder for later",
        QJsonObject{
            {"type", "function"},
            {"function", QJsonObject{
                {"name", "set_reminder"},
                {"description", "Set a reminder"},
                {"parameters", QJsonObject{
                    {"type", "object"},
                    {"properties", QJsonObject{
                        {"text", QJsonObject{
                            {"type", "string"},
                            {"description", "Reminder text"}
                        }},
                        {"when", QJsonObject{
                            {"type", "string"},
                            {"description", "When: 'in 5 minutes', 'tomorrow at 3pm', 'daily at 9am'"}
                        }}
                    }},
                    {"required", QJsonArray{"text", "when"}}
                }}
            }}
        }
    }});

tools.append({{
        "generate_chart",
        "Generate a visual chart/graph from data. Use this when the user asks for a chart, graph, visualization, or data plot.",
        QJsonObject{
            {"type", "function"},
            {"function", QJsonObject{
                {"name", "generate_chart"},
                {"description", "Generate a chart from data"},
                {"parameters", QJsonObject{
                    {"type", "object"},
                    {"properties", QJsonObject{
                        {"chart_type", QJsonObject{
                            {"type", "string"},
                            {"description", "Chart type: bar, line, pie, doughnut, radar, polarArea, scatter"},
                            {"enum", QJsonArray{"bar", "line", "pie", "doughnut", "radar", "polarArea", "scatter"}}
                        }},
                        {"title", QJsonObject{
                            {"type", "string"},
                            {"description", "Chart title"}
                        }},
                        {"labels", QJsonObject{
                            {"type", "array"},
                            {"items", QJsonObject{{"type", "string"}}},
                            {"description", "Array of labels for the x-axis or segments"}
                        }},
                        {"data", QJsonObject{
                            {"type", "array"},
                            {"items", QJsonObject{{"type", "number"}}},
                            {"description", "Array of numeric data values"}
                        }},
                        {"dataset_label", QJsonObject{
                            {"type", "string"},
                            {"description", "Label for the dataset (optional)"}
                        }},
                        {"color_scheme", QJsonObject{
                            {"type", "string"},
                            {"description", "Color scheme: neon (default), ocean, sunset, forest, mono"}
                        }}
                    }},
                    {"required", QJsonArray{"chart_type", "labels", "data"}}
                }}
            }}
        }
    }});

    return tools;
}

QString ModelRouter::invokeOllamaStreaming(
    const QJsonArray& messages,
    const QString& model,
    TokenCallback onToken
) const {
    const QString baseUrl = config_.ollamaBaseUrl.trimmed().isEmpty()
        ? QStringLiteral("http://localhost:11434")
        : config_.ollamaBaseUrl.trimmed();
    const QString endpoint = baseUrl.endsWith(QLatin1Char('/'))
        ? baseUrl + QLatin1String("api/chat")
        : baseUrl + QLatin1String("/api/chat");

    const QString desiredModel = model.trimmed().isEmpty() ? config_.ollamaModel : model.trimmed();
    const QString effectiveModel = resolveOllamaFallbackModel(desiredModel);
    if (effectiveModel.isEmpty()) {
        qWarning() << "Ollama streaming: no model available";
        return {};
    }

    QJsonObject payload;
    payload.insert("model", effectiveModel);
    payload.insert("stream", true);
    payload.insert("messages", messages);
    payload.insert("options", QJsonObject{{"temperature", 0.4}, {"top_p", 0.9}});

    const QByteArray payloadBytes = QJsonDocument(payload).toJson(QJsonDocument::Compact);

    constexpr int kMaxTime = 120;
    constexpr int kWaitTimeout = 125000;

    QProcess proc;
    const QString curlPath = QStringLiteral("/usr/bin/curl");
    QStringList args = {
        QStringLiteral("--silent"), QStringLiteral("--show-error"), QStringLiteral("--fail"),
        QStringLiteral("--max-time"), QString::number(kMaxTime),
        QStringLiteral("-H"), QStringLiteral("Content-Type: application/json"),
        QStringLiteral("--data-binary"), QStringLiteral("@-"),
        endpoint
    };
    proc.start(curlPath, args);
    if (!proc.waitForStarted(2000)) {
        qWarning() << "Ollama: could not start curl";
        return {};
    }

    proc.write(payloadBytes);
    proc.closeWriteChannel();

    QString fullResponse;
    QByteArray buffer;
    QDateTime deadline = QDateTime::currentDateTime().addSecs(kMaxTime);

    while (proc.state() == QProcess::Running && QDateTime::currentDateTime() < deadline) {
        if (proc.waitForReadyRead(200)) {
            buffer.append(proc.readAllStandardOutput());
            while (true) {
                int newline = buffer.indexOf('\n');
                if (newline < 0) break;
                const QByteArray line = buffer.left(newline).trimmed();
                buffer.remove(0, newline + 1);
                if (line.isEmpty()) continue;

                const auto doc = QJsonDocument::fromJson(line);
                if (!doc.isObject()) continue;
                const auto obj = doc.object();
                if (!obj.contains("message")) continue;

                const auto message = obj.value("message").toObject();
                const auto content = message.value("content").toString();
                if (!content.isEmpty()) {
                    fullResponse += content;
                    if (onToken) {
                        onToken(content);
                    }
                }

                if (obj.value("done").toBool()) {
                    return fullResponse.trimmed();
                }
            }
        }
    }

    if (proc.state() == QProcess::Running) {
        proc.kill();
        qWarning() << "Ollama: streaming timed out";
    }

    return fullResponse.trimmed();
}

QString ModelRouter::invokeOllamaWithTools(
    const QJsonArray& messages,
    const QString& model,
    const QList<Tool>& tools,
    TokenCallback onToken,
    ToolCallback onToolCall
) const {
    const QString baseUrl = config_.ollamaBaseUrl.trimmed().isEmpty()
        ? QStringLiteral("http://localhost:11434")
        : config_.ollamaBaseUrl.trimmed();
    const QString endpoint = baseUrl.endsWith(QLatin1Char('/'))
        ? baseUrl + QLatin1String("api/chat")
        : baseUrl + QLatin1String("/api/chat");

    const QString desiredModel = model.trimmed().isEmpty() ? config_.ollamaModel : model.trimmed();
    const QString effectiveModel = resolveOllamaFallbackModel(desiredModel);
    if (effectiveModel.isEmpty()) {
        qWarning() << "Ollama tools: no model available";
        return {};
    }

    // This hardware's GPU (2GB VRAM) only fits a fraction of most models'
    // layers, so generation falls back heavily to CPU and can take minutes
    // under load. A non-streaming call left the UI blank/silent for the
    // whole wait, which read as "hung" even when it would have eventually
    // succeeded. Streaming (NDJSON, one JSON object per line) lets onToken
    // fire per chunk as it arrives, so the reply appears live — and it lets
    // us tolerate a much longer ceiling without the UI looking frozen.
    auto streamPayload = [&](const QJsonObject& payload) -> QJsonObject {
        const QByteArray body = QJsonDocument(payload).toJson(QJsonDocument::Compact);
        constexpr int kMaxTime = 240;

        QProcess proc;
        const QString curlPath = QStringLiteral("/usr/bin/curl");
        // No --fail: Ollama's error body (e.g. "model does not support
        // tools") arrives as a single JSON line even in streaming mode, and
        // the tool-retry logic below needs to read it.
        QStringList args = {
            QStringLiteral("--silent"), QStringLiteral("--show-error"),
            QStringLiteral("--max-time"), QString::number(kMaxTime),
            QStringLiteral("-H"), QStringLiteral("Content-Type: application/json"),
            QStringLiteral("--data-binary"), QStringLiteral("@-"),
            endpoint
        };
        proc.start(curlPath, args);
        if (!proc.waitForStarted(2000)) {
            qWarning() << "Ollama: could not start curl";
            return {};
        }

        proc.write(body);
        proc.closeWriteChannel();

        QString accumulatedContent;
        QJsonArray accumulatedToolCalls;
        QJsonObject errorObj;
        QByteArray buffer;
        bool sawDone = false;
        const QDateTime deadline = QDateTime::currentDateTime().addSecs(kMaxTime);

        while (proc.state() == QProcess::Running && QDateTime::currentDateTime() < deadline) {
            if (!proc.waitForReadyRead(200)) continue;
            buffer.append(proc.readAllStandardOutput());
            while (true) {
                const int newline = buffer.indexOf('\n');
                if (newline < 0) break;
                const QByteArray line = buffer.left(newline).trimmed();
                buffer.remove(0, newline + 1);
                if (line.isEmpty()) continue;

                const auto doc = QJsonDocument::fromJson(line);
                if (!doc.isObject()) continue;
                const auto lineObj = doc.object();

                if (lineObj.contains("error")) {
                    errorObj = lineObj;
                    sawDone = true;
                    break;
                }

                const auto message = lineObj.value("message").toObject();
                const auto chunk = message.value("content").toString();
                if (!chunk.isEmpty()) {
                    accumulatedContent += chunk;
                    if (onToken) {
                        onToken(chunk);
                    }
                }
                const auto toolCalls = message.value("tool_calls").toArray();
                if (!toolCalls.isEmpty()) {
                    accumulatedToolCalls = toolCalls;
                }
                if (lineObj.value("done").toBool()) {
                    sawDone = true;
                    break;
                }
            }
            if (sawDone) break;
        }

        if (proc.state() == QProcess::Running) {
            proc.kill();
            proc.waitForFinished(2000);
            if (!sawDone) {
                qWarning() << "Ollama: streaming timed out after" << kMaxTime << "s";
            }
        }

        if (!errorObj.isEmpty()) {
            return errorObj;
        }
        if (!sawDone && accumulatedContent.isEmpty() && accumulatedToolCalls.isEmpty()) {
            qWarning() << "Ollama: no response received";
            return {};
        }

        QJsonObject messageObj{{"role", "assistant"}, {"content", accumulatedContent}};
        if (!accumulatedToolCalls.isEmpty()) {
            messageObj.insert("tool_calls", accumulatedToolCalls);
        }
        QJsonObject result;
        result.insert("message", messageObj);
        return result;
    };

    QJsonArray history = messages;
    QString finalText;
    const int maxToolRounds = 5;
    // Not every local model supports Ollama's tool-calling ("tools" field) —
    // e.g. phi3:mini hard-errors on it. Rather than surface that error as
    // the chat reply, drop tools and retry once so tool-incompatible models
    // still hold a normal conversation.
    bool useTools = !tools.isEmpty();
    bool retriedWithoutTools = false;

    for (int round = 0; round < maxToolRounds; ++round) {
        QJsonObject payload;
        payload.insert("model", effectiveModel);
        payload.insert("stream", true);
        payload.insert("messages", history);
        payload.insert("options", QJsonObject{{"temperature", 0.4}, {"top_p", 0.9}});

        if (useTools) {
            QJsonArray toolDefs;
            for (const auto& tool : tools) {
                toolDefs.append(tool.parameters);
            }
            payload.insert("tools", toolDefs);
        }

        const QJsonObject obj = streamPayload(payload);
        if (obj.isEmpty()) {
            return finalText.isEmpty() ? QString("Ollama request failed.") : finalText;
        }

        if (obj.contains("error")) {
            const QString errorText = obj.value("error").toString();
            if (useTools && !retriedWithoutTools) {
                qWarning() << "Ollama: model rejected tools, retrying without them:" << errorText;
                useTools = false;
                retriedWithoutTools = true;
                --round;  // this attempt didn't count against the round budget
                continue;
            }
            qWarning() << "Ollama: model error" << errorText;
            return finalText.isEmpty() ? QString("Ollama error: " + errorText) : finalText;
        }

        const auto message = obj.value("message").toObject();
        const auto content = message.value("content").toString().trimmed();
        const auto toolCalls = message.value("tool_calls").toArray();

        // onToken already fired live, chunk by chunk, inside streamPayload —
        // don't re-emit the whole content here or it'd show twice.
        if (!content.isEmpty()) {
            finalText = content;
        }

        if (toolCalls.isEmpty()) {
            return finalText;
        }

        history.append(message);

        QJsonArray toolResults;
        for (const auto& tcValue : toolCalls) {
            const auto tcObj = tcValue.toObject();
            const auto func = tcObj.value("function").toObject();
            const QString name = func.value("name").toString();
            const QString arguments = func.value("arguments").toString();

            ToolCall call{name, arguments};
            QString result;
            if (onToolCall) {
                result = onToolCall(call);
            } else {
                result = "Tool execution not available.";
            }

            toolResults.append(QJsonObject{
                {"tool_call_id", tcObj.value("id").toString()},
                {"role", "tool"},
                {"content", result}
            });
        }

        if (!toolResults.isEmpty()) {
            history.append(QJsonObject{{"role", "tool"}, {"content", toolResults}});
        }
    }

    return finalText.isEmpty() ? QString("Tool execution completed.") : finalText;
}

QString ModelRouter::chatWithTools(
    const QString& prompt,
    const QJsonArray& conversationHistory,
    const QList<Tool>& tools,
    TokenCallback onToken,
    ToolCallback onToolCall
) const {
    if (!config_.ollamaEnabled) {
        return {};
    }

    QJsonArray messages = conversationHistory;
    if (messages.isEmpty()) {
        messages.append(QJsonObject{{"role", "system"}, {"content", 
            "You are Codebeat, an intelligent AI assistant (like JARVIS) running as a desktop coding companion. "
            "You have access to tools that let you control the system, search the web, take screenshots, read files, and more. "
            "Use tools when they help accomplish the user's request. "
            "Be helpful, accurate, and concise. "
            "If asked for current date/time, give direct factual answers."
        }});
    }
    messages.append(QJsonObject{{"role", "user"}, {"content", prompt}});

    return invokeOllamaWithTools(messages, config_.ollamaModel, tools, onToken, onToolCall);
}

} // namespace codebeat::ai