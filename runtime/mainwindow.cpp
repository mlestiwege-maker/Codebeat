#include "runtime/mainwindow.hpp"

#if defined(CODEBEAT_HAS_QT) && __has_include(<QWidget>)
#include <QHBoxLayout>
#include <QLineEdit>
#include <QIcon>
#include <QPushButton>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextEdit>
#include <QKeyEvent>
#include <QVBoxLayout>
#include <QWidget>
#include <QLabel>
#include <QCoreApplication>
#include <QDir>
#include <QProcess>
#include <QProcessEnvironment>
#include <QTimer>
#include <QTimeZone>
#include <QRegularExpression>
#include <QFrame>
#include <QFileInfo>
#include <QFile>
#include <QTextStream>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QStandardPaths>
#include <QProcess>
#include <QStyle>
#include <QFutureWatcher>
#include <QtConcurrent>
#include <QTemporaryFile>
#include <QMetaObject>
#include <QTextCursor>
#include <QTabBar>
#include <QStackedWidget>
#include <QApplication>
#include <QClipboard>
#include <QFileDialog>
#include <QDirIterator>
#include <QPointer>
#include <QFileSystemWatcher>
#include <QUuid>
#include <QMenu>
#include <QInputDialog>
#include <QSaveFile>
#include <QMessageBox>
#include <QStorageInfo>
#include <QUdpSocket>
#include <QNetworkInterface>
#include <QShortcut>
#include <QToolButton>
#include <QMouseEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QMap>

#include <utility>
#include <vector>

#include "runtime/dashboard/theme.hpp"
#include "runtime/dashboard/title_bar.hpp"
#include "runtime/dashboard/nav_sidebar.hpp"
#include "runtime/dashboard/stat_strip.hpp"
#include "runtime/dashboard/right_rail.hpp"
#include "runtime/dashboard/bottom_panels.hpp"
#include "runtime/dashboard/status_bar.hpp"
#include "runtime/dashboard/files_panel.hpp"
#include "runtime/dashboard/charts_panel.hpp"
#include "runtime/dashboard/terminal_panel.hpp"
#include "runtime/dashboard/system_stats.hpp"
#include "runtime/dashboard/editor_panel.hpp"
#include "runtime/dashboard/monitor_panel.hpp"
#include "runtime/dashboard/info_pages.hpp"
#include "runtime/dashboard/browser_panel.hpp"
#include "runtime/dashboard/brain_icon.hpp"
#include "runtime/dashboard/brain_orb.hpp"
#include "runtime/dashboard/home_backdrop.hpp"
#include "runtime/dashboard/conversations_panel.hpp"
#include "runtime/dashboard/markdown_html.hpp"
#include "runtime/dashboard/tasks_panel.hpp"
#include "runtime/dashboard/phone_sync_server.hpp"
#include "runtime/dashboard/setup_wizard.hpp"
#include "runtime/dashboard/workflow_builder.hpp"
#include "runtime/dashboard/dock_bar.hpp"

#include <pwd.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <set>

bool MainWindow::launchAny(const QStringList& executables, const QStringList& args) {
    for (const auto& exe : executables) {
        if (QProcess::startDetached(exe, args)) {
            return true;
        }
    }
    return false;
}

bool MainWindow::applyTtsStyle(const QString& styleName, QString* normalizedStyle) {
    const auto s = styleName.trimmed().toLower();
    if (s.isEmpty()) {
        return false;
    }

    if (s == "default" || s == "standard" || s == "assistant") {
        tts_rate_ = 165;
        tts_pitch_ = 45;
        tts_chunk_chars_ = 150;
        tts_pause_ms_ = 90;
        tts_style_ = "default";
    } else if (s == "calm" || s == "soft") {
        tts_rate_ = 150;
        tts_pitch_ = 42;
        tts_chunk_chars_ = 135;
        tts_pause_ms_ = 120;
        tts_style_ = "calm";
    } else if (s == "warm" || s == "friendly") {
        tts_rate_ = 160;
        tts_pitch_ = 48;
        tts_chunk_chars_ = 145;
        tts_pause_ms_ = 100;
        tts_style_ = "warm";
    } else if (s == "clear" || s == "precise") {
        tts_rate_ = 176;
        tts_pitch_ = 50;
        tts_chunk_chars_ = 165;
        tts_pause_ms_ = 70;
        tts_style_ = "clear";
    } else if (s == "broadcast" || s == "presenter") {
        tts_rate_ = 188;
        tts_pitch_ = 54;
        tts_chunk_chars_ = 175;
        tts_pause_ms_ = 55;
        tts_style_ = "broadcast";
    } else {
        return false;
    }

    if (normalizedStyle != nullptr) {
        *normalizedStyle = tts_style_;
    }
    return true;
}

bool MainWindow::containsShellMetacharacters(const QString& cmd) {
    static const QRegularExpression dangerous(R"([;|&`$(){}[\]<>!\n\r])");
    return dangerous.match(cmd).hasMatch();
}

namespace {

// Short refusal-shaped replies from small local models on benign prompts
// ("Assembly language" -> "I can't assist with that") trigger one retry
// with an explicit educational framing. Length-capped so genuine long
// answers that merely contain "I cannot" mid-text are never retried.
bool looksLikeRefusalText(const QString& text) {
    const QString t = text.trimmed().toLower();
    if (t.isEmpty() || t.size() > 500) {
        return false;
    }
    return t.startsWith(QStringLiteral("i'm sorry")) || t.startsWith(QStringLiteral("i am sorry")) ||
           t.startsWith(QStringLiteral("i cannot")) || t.startsWith(QStringLiteral("i can't")) ||
           t.startsWith(QStringLiteral("i cant")) || t.startsWith(QStringLiteral("i am unable")) ||
           t.startsWith(QStringLiteral("i'm unable")) || t.startsWith(QStringLiteral("as an ai")) ||
           t.contains(QStringLiteral("can't assist")) || t.contains(QStringLiteral("cannot assist")) ||
           t.contains(QStringLiteral("cant assist")) || t.contains(QStringLiteral("unable to assist")) ||
           t.contains(QStringLiteral("unable to help"));
}

}  // namespace

QString MainWindow::ollamaChatWithTools(const QString& prompt) {
    if (!ollama_enabled_) {
        return {};
    }

    QList<codebeat::ai::ModelRouter::Tool> tools = model_router_.defaultTools();

    QString fullResponse;
    streaming_in_progress_ = true;
    streaming_response_.clear();
    assistant_reply_rendered_ = false;

    QMetaObject::invokeMethod(this, [this]() {
        if (chatView_ != nullptr) {
            chatView_->append("<span style='color: #ff7ab8; font-weight: bold;'>Codebeat:</span> "
                             "<span style='color: #bfe9ff; font-style: italic;'>Replying…</span>");
            assistant_reply_rendered_ = true;
            auto cursor = chatView_->textCursor();
            cursor.movePosition(QTextCursor::End);
            chatView_->setTextCursor(cursor);
        }
    }, Qt::QueuedConnection);

    {
        const auto* activeConv = chatStore_.find(activeConversationId_);
        QString chosenModel = activeConv != nullptr ? activeConv->model : QString{};
        if (chosenModel.isEmpty()) {
            chosenModel = pickAutoModel(prompt);  // Coding/Fast route by prompt shape
        }
        model_router_.setOllamaModel(!chosenModel.isEmpty() ? chosenModel : ollama_model_);
    }
    const QString effectivePrompt = concise_mode_
        ? prompt + QStringLiteral("\n\nPlease answer very concisely: at most 2-3 short sentences, no lists or examples.")
        : prompt;
    auto result = model_router_.chatWithTools(
        effectivePrompt,
        conversation_history_,
        tools,
        [this](const QString& token) {
            streaming_response_ += token;
            QMetaObject::invokeMethod(this, [this, token]() {
                if (chatView_ != nullptr) {
                    if (!assistant_reply_rendered_) {
                        chatView_->append("<span style='color: #ff7ab8; font-weight: bold;'>Codebeat:</span> "
                                         "<span style='color: #bfe9ff; font-style: italic;'>Replying…</span>");
                        assistant_reply_rendered_ = true;
                    }
                    chatView_->insertPlainText(token);
                    auto cursor = chatView_->textCursor();
                    cursor.movePosition(QTextCursor::End);
                    chatView_->setTextCursor(cursor);
                }
            }, Qt::QueuedConnection);
        },
        [this](const codebeat::ai::ModelRouter::ToolCall& call) -> QString {
            return handleToolCall(call.name, call.arguments);
        }
    );

    if (looksLikeRefusalText(result)) {
        const QString retryPrompt =
            QStringLiteral("This is a benign educational topic. Explain it helpfully, clearly and in detail:\n\n") + prompt;
        const QString retry = model_router_.chatWithTools(
            retryPrompt, conversation_history_, tools, codebeat::ai::ModelRouter::TokenCallback{},
            [this](const codebeat::ai::ModelRouter::ToolCall& call) -> QString {
                return handleToolCall(call.name, call.arguments);
            });
        if (!retry.isEmpty() && !looksLikeRefusalText(retry)) {
            result = retry;
        }
    }

    streaming_in_progress_ = false;
    fullResponse = result;
    streaming_response_ = fullResponse;

    if (!fullResponse.isEmpty()) {
        conversation_history_.append(QJsonObject{{"role", "user"}, {"content", prompt}});
        conversation_history_.append(QJsonObject{{"role", "assistant"}, {"content", fullResponse}});
        while (conversation_history_.size() > 20) {
            conversation_history_.removeFirst();
        }
    }

    return fullResponse;
}

QString MainWindow::handleToolCall(const QString& toolName, const QString& arguments) {
    pushNotification("Codebeat used: " + toolName + (arguments.trimmed().isEmpty() ? "" : " (" + arguments.left(60) + ")"));
    if (toolName == "run_command") {
        if (containsShellMetacharacters(arguments)) {
            return "Error: command contains blocked shell characters.";
        }
        QProcess proc;
        proc.start("/bin/sh", {"-c", arguments});
        if (!proc.waitForStarted(2000)) {
            return "Error: failed to start command.";
        }
        if (!proc.waitForFinished(15000)) {
            proc.kill();
            return "Error: command timed out.";
        }
        const auto out = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
        const auto err = QString::fromUtf8(proc.readAllStandardError()).trimmed();
        if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
            return err.isEmpty() ? QString("Command failed with exit code %1").arg(proc.exitCode()) : err.left(500);
        }
        return out.isEmpty() ? "Command completed (no output)." : out.left(2000);
    }

    if (toolName == "open_url") {
        const bool ok = QProcess::startDetached("xdg-open", {arguments});
        return ok ? "Opened URL." : "Failed to open URL.";
    }

    if (toolName == "search_web") {
        const auto encoded = QString(arguments).replace(" ", "+");
        const auto url = "https://www.google.com/search?q=" + encoded;
        const bool ok = QProcess::startDetached("xdg-open", {url});
        return ok ? QString("Searched web for: %1").arg(arguments) : "Failed to open web search.";
    }

    if (toolName == "take_screenshot") {
        return takeScreenshotAndAnalyze(arguments);
    }

    if (toolName == "get_system_info") {
        const auto infoType = arguments.trimmed().toLower();
        if (infoType == "battery" || infoType == "all") {
            QProcess proc;
            proc.start("bash", {"-lc", "upower -i $(upower -e | grep BAT | head -1) 2>/dev/null | grep -E 'state|percentage|time to empty|time to full'"});
            if (proc.waitForFinished(5000)) {
                const auto out = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
                if (!out.isEmpty()) {
                    return "Battery: " + out;
                }
            }
            return "Battery info unavailable.";
        }
        if (infoType == "processes") {
            QProcess proc;
            proc.start("bash", {"-lc", "ps aux --sort=-%cpu | head -20"});
            if (proc.waitForFinished(5000)) {
                const auto out = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
                return out.isEmpty() ? "No process output." : out.left(2000);
            }
            return "Process listing timed out.";
        }
        if (infoType == "time") {
            return QString::fromStdString(tools_.now_time().output);
        }
        return "Unknown info_type. Use: battery, processes, time, all.";
    }

    if (toolName == "read_file") {
        const QString appDir = QCoreApplication::applicationDirPath();
        QDir d(appDir);
        d.cdUp();
        const auto absPath = d.absoluteFilePath(arguments);
        QFile f(absPath);
        if (!f.exists()) {
            return "File not found: " + arguments;
        }
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            return "Cannot read file: " + arguments;
        }
        QTextStream in(&f);
        QString content = in.readAll().trimmed();
        if (content.size() > 5000) {
            content = content.left(5000) + "\n... (truncated)";
        }
        return content;
    }

    if (toolName == "list_files") {
        const QString appDir = QCoreApplication::applicationDirPath();
        QDir d(appDir);
        d.cdUp();
        const auto target = arguments.trimmed().isEmpty() ? d.absolutePath() : d.absoluteFilePath(arguments);
        QDir dir(target);
        if (!dir.exists()) {
            return "Directory not found: " + (arguments.trimmed().isEmpty() ? QString(".") : arguments);
        }
        const auto entries = dir.entryList(QDir::AllEntries | QDir::NoDotAndDotDot, QDir::DirsFirst);
        return entries.isEmpty() ? "Directory is empty." : entries.join("\n");
    }

    if (toolName == "search_documents") {
        return searchDocuments(arguments);
    }

    if (toolName == "set_reminder") {
        Reminder r;
        r.text = arguments;
        r.due_epoch_secs = QDateTime::currentDateTime().toSecsSinceEpoch() + 3600;
        reminders_.push_back(r);
        saveReminders();
        return QString("Reminder set: %1").arg(arguments);
    }

if (toolName == "generate_chart") {
        QJsonParseError err;
        QJsonDocument doc = QJsonDocument::fromJson(arguments.toUtf8(), &err);
        if (err.error != QJsonParseError::NoError || !doc.isObject()) {
            return "Error: invalid chart arguments.";
        }
        QJsonObject obj = doc.object();
        const QString chartType = obj.value("chart_type").toString("bar");
        const QString title = obj.value("title").toString("Chart");
        const QJsonArray labels = obj.value("labels").toArray();
        const QJsonArray data = obj.value("data").toArray();
        const QString datasetLabel = obj.value("dataset_label").toString("Dataset");
        const QString colorScheme = obj.value("color_scheme").toString("neon");

        if (labels.isEmpty() || data.isEmpty()) {
            return "Error: labels and data are required.";
        }

        // Save chart data to file
        const QString appDir = QCoreApplication::applicationDirPath();
        QDir d(appDir);
        d.cdUp();
        const QString chartDir = codebeatRootDir() + "/data/charts";
        QDir().mkpath(chartDir);
        const QString chartId = QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss");
        const QString chartFile = chartDir + "/chart_" + chartId + ".json";

        QJsonObject chartData;
        chartData["id"] = chartId;
        chartData["type"] = chartType;
        chartData["title"] = title;
        chartData["labels"] = labels;
        chartData["data"] = data;
        chartData["dataset_label"] = datasetLabel;
        chartData["color_scheme"] = colorScheme;
        chartData["created_at"] = QDateTime::currentDateTime().toString(Qt::ISODate);

        QFile f(chartFile);
        if (f.open(QIODevice::WriteOnly)) {
            f.write(QJsonDocument(chartData).toJson(QJsonDocument::Indented));
            f.close();
        }

        // Generate HTML chart file
        const QString htmlFile = chartDir + "/chart_" + chartId + ".html";
        QFile html(htmlFile);
        if (html.open(QIODevice::WriteOnly)) {
            QTextStream out(&html);

            // Color schemes
            QJsonArray colors;
            if (colorScheme == "ocean") {
                colors = QJsonArray{"#0ea5e9", "#38bdf8", "#7dd3fc", "#0284c7", "#0369a1"};
            } else if (colorScheme == "sunset") {
                colors = QJsonArray{"#f97316", "#fb923c", "#fdba74", "#ea580c", "#c2410c"};
            } else if (colorScheme == "forest") {
                colors = QJsonArray{"#22c55e", "#4ade80", "#86efac", "#16a34a", "#15803d"};
            } else if (colorScheme == "mono") {
                colors = QJsonArray{"#6b7280", "#9ca3af", "#d1d5db", "#4b5563", "#374151"};
            } else {
                colors = QJsonArray{"#00e5ff", "#a78bfa", "#34d399", "#f472b6", "#fbbf24", "#60a5fa"};
            }

            out << "<!DOCTYPE html>\n<html>\n<head>\n";
            out << "<meta charset=\"utf-8\">\n";
            out << "<title>" << title << "</title>\n";
            out << "<script src=\"https://cdn.jsdelivr.net/npm/chart.js\"></script>\n";
            out << "<style>\n";
            out << "body { background: #06090f; color: #e8f0f8; font-family: 'Segoe UI', sans-serif; margin: 0; padding: 20px; }\n";
            out << "h1 { font-size: 18px; margin-bottom: 20px; color: #00e5ff; }\n";
            out << ".chart-container { position: relative; height: 400px; width: 100%; max-width: 800px; }\n";
            out << "</style>\n</head>\n<body>\n";
            out << "<h1>" << title << "</h1>\n";
            out << "<div class=\"chart-container\"><canvas id=\"chart\"></canvas></div>\n";
            out << "<script>\n";
            out << "const ctx = document.getElementById('chart').getContext('2d');\n";
            out << "new Chart(ctx, {\n";
            out << "  type: '" << chartType << "',\n";
            out << "  data: {\n";
            out << "    labels: [";
            for (int i = 0; i < labels.size(); ++i) {
                if (i > 0) out << ",";
                out << "'" << labels[i].toString().replace("'", "\\'") << "'";
            }
            out << "],\n";
            out << "    datasets: [{\n";
            out << "      label: '" << datasetLabel << "',\n";
            out << "      data: [";
            for (int i = 0; i < data.size(); ++i) {
                if (i > 0) out << ",";
                out << data[i].toDouble();
            }
            out << "],\n";
            out << "      backgroundColor: [";
            for (int i = 0; i < data.size(); ++i) {
                if (i > 0) out << ",";
                out << "'" << colors[i % colors.size()].toString() << "'";
            }
            out << "],\n";
            out << "      borderColor: '" << colors[0].toString() << "',\n";
            out << "      borderWidth: 2,\n";
            out << "      fill: " << (chartType == "line" ? "true" : "false") << "\n";
            out << "    }]\n";
            out << "  },\n";
            out << "  options: {\n";
            out << "    responsive: true,\n";
            out << "    maintainAspectRatio: false,\n";
            out << "    plugins: { legend: { labels: { color: '#e8f0f8' } } },\n";
            out << "    scales: { x: { ticks: { color: '#8aa0b4' }, grid: { color: '#1e2a3a' } }, y: { ticks: { color: '#8aa0b4' }, grid: { color: '#1e2a3a' } } }\n";
            out << "  }\n";
            out << "});\n";
            out << "</script>\n</body>\n</html>\n";
            html.close();
        }

        // Display in chat view
        chatView_->append(QString("<span style='color: #ff6b9d; font-weight: bold;'>[Chart: %1]</span>").arg(title));
        chatView_->append(QString("<span style='color: #00ffff;'>Chart saved to: %1</span>").arg(htmlFile));
        chatView_->append(QString("<span style='color: #8aa0b4;'>Type: %1 | Data points: %2</span>").arg(chartType).arg(data.size()));

        // Display inline chart in chat view (ChatGPT-style)
        QString inlineChartHtml = "<div style='background-color: #0c131c; border: 1px solid #1e2a3a; border-radius: 12px; padding: 12px; margin: 8px 0;'>";
        inlineChartHtml += QString("<div style='color: #00e5ff; font-weight: 700; font-size: 13px; margin-bottom: 8px;'>%1</div>").arg(title);

        if (chartType == "bar" || chartType == "line") {
            // Render as HTML bar chart
            double maxVal = 0;
            for (int i = 0; i < data.size(); ++i) {
                maxVal = qMax(maxVal, data[i].toDouble());
            }
            if (maxVal == 0) maxVal = 1;

            const QStringList colors = {"#00e5ff", "#a78bfa", "#34d399", "#f472b6", "#fbbf24", "#60a5fa"};
            for (int i = 0; i < labels.size() && i < data.size(); ++i) {
                const double val = data[i].toDouble();
                const int pct = (int)((val / maxVal) * 100);
                const QString color = colors[i % colors.size()];
                inlineChartHtml += QString(
                    "<div style='display: flex; align-items: center; margin: 4px 0;'>"
                    "<span style='color: #8aa0b4; font-size: 11px; width: 80px; text-align: right; margin-right: 8px;'>%1</span>"
                    "<div style='flex: 1; background-color: #151d2b; border-radius: 4px; height: 16px; overflow: hidden;'>"
                    "<div style='width: %2%; background-color: %3; height: 100%; border-radius: 4px;'></div>"
                    "</div>"
                    "<span style='color: #e8f0f8; font-size: 11px; margin-left: 8px; min-width: 40px;'>%4</span>"
                    "</div>")
                    .arg(labels[i].toString().left(12))
                    .arg(pct)
                    .arg(color)
                    .arg(val);
            }
        } else if (chartType == "pie" || chartType == "doughnut") {
            // Render as text-based pie chart
            double total = 0;
            for (int i = 0; i < data.size(); ++i) total += data[i].toDouble();
            if (total == 0) total = 1;

            const QStringList colors = {"#00e5ff", "#a78bfa", "#34d399", "#f472b6", "#fbbf24", "#60a5fa"};
            for (int i = 0; i < labels.size() && i < data.size(); ++i) {
                const double val = data[i].toDouble();
                const double pct = (val / total) * 100;
                const QString color = colors[i % colors.size()];
                inlineChartHtml += QString(
                    "<div style='display: flex; align-items: center; margin: 2px 0;'>"
                    "<div style='width: 10px; height: 10px; background-color: %1; border-radius: 2px; margin-right: 8px;'></div>"
                    "<span style='color: #8aa0b4; font-size: 11px; flex: 1;'>%2</span>"
                    "<span style='color: #e8f0f8; font-size: 11px;'>%3 (%4%)</span>"
                    "</div>")
                    .arg(color)
                    .arg(labels[i].toString())
                    .arg(val)
                    .arg(QString::number(pct, 'f', 1));
            }
        } else {
            // For other types, show data as a simple list
            for (int i = 0; i < labels.size() && i < data.size(); ++i) {
                inlineChartHtml += QString(
                    "<div style='color: #8aa0b4; font-size: 11px; margin: 2px 0;'>%1: %2</div>")
                    .arg(labels[i].toString())
                    .arg(data[i].toDouble());
            }
        }

        inlineChartHtml += "</div>";
        chatView_->append(inlineChartHtml);

        if (chartsPanel_ != nullptr) {
            chartsPanel_->refreshCharts();
        }

        return QString("Chart generated: %1 (%2 data points). Saved to %3").arg(title).arg(data.size()).arg(htmlFile);
    }

    return QString("Unknown tool: %1").arg(toolName);
}

QString MainWindow::takeScreenshotAndAnalyze(const QString& question) const {
    const QString appDir = QCoreApplication::applicationDirPath();
    QDir d(appDir);
    d.cdUp();
    const QString shotPath = d.absoluteFilePath("data/processed/screenshot_" + QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss") + ".png");
    QDir().mkpath(d.absoluteFilePath("data/processed"));

    auto tryScreenshot = [&](const QString& tool, const QStringList& args) -> bool {
        return QProcess::startDetached(tool, args);
    };

    const bool ok = tryScreenshot("gnome-screenshot", {"-f", shotPath}) ||
                   tryScreenshot("grim", {shotPath}) ||
                   tryScreenshot("scrot", {shotPath});
    if (!ok) {
        return "Failed to take screenshot.";
    }

    QThread::msleep(500);

    if (!QFile::exists(shotPath)) {
        return "Screenshot file not created.";
    }

    const auto visionModel = ollama_model_.trimmed().isEmpty() ? QString("llava") : ollama_model_.trimmed();
    const QString baseUrl = ollama_base_url_.trimmed().isEmpty() ? QString("http://localhost:11434") : ollama_base_url_.trimmed();
    const QString endpoint = baseUrl.endsWith('/') ? baseUrl + "api/generate" : baseUrl + "/api/generate";

    QJsonObject payload;
    payload.insert("model", visionModel);
    payload.insert("prompt", question.isEmpty() ? "Describe what you see in this screenshot." : question);
    payload.insert("images", QJsonArray{shotPath});
    payload.insert("stream", false);
    payload.insert("options", QJsonObject{{"temperature", 0.6}, {"top_p", 0.9}, {"num_predict", 2048}});

    const QByteArray body = QJsonDocument(payload).toJson(QJsonDocument::Compact);

    QProcess proc;
    proc.start("curl", {
        "--silent", "--show-error", "--fail", "--max-time", "60",
        "-H", "Content-Type: application/json",
        "--data-binary", "@-",
        endpoint
    });
    if (!proc.waitForStarted(2000)) {
        return "Failed to start vision analysis.";
    }
    proc.write(body);
    proc.closeWriteChannel();
    if (!proc.waitForFinished(65000)) {
        proc.kill();
        return "Vision analysis timed out.";
    }
    if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
        return "Vision analysis failed.";
    }

    const auto raw = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
    const auto doc = QJsonDocument::fromJson(raw.toUtf8());
    if (!doc.isObject()) {
        return "Vision response parse failed.";
    }
    const auto obj = doc.object();
    const auto response = obj.value("response").toString().trimmed();
    return response.isEmpty() ? "Vision model returned empty response." : response;
}

QString MainWindow::profilePath() const {
    const QString appDir = QCoreApplication::applicationDirPath();
    QDir d(appDir);
    d.cdUp();
    return d.absoluteFilePath("data/processed/profile.json");
}

QString MainWindow::evaluateCurrentVoiceIdentity() {
    const QString appDir = QCoreApplication::applicationDirPath();
    QDir d(appDir);
    d.cdUp();
    const QString rootDir = d.absolutePath();
    const QString lastVoicePath = rootDir + "/data/processed/last_voice.wav";
    voice_owner_profile_path_ = rootDir + "/data/processed/voice_owner_profile.npz";
    voice_trusted_profile_path_ = rootDir + "/data/processed/voice_trusted_profile.npz";

    last_voice_score_ = 1.0;
    last_voice_label_ = "unknown";
    last_voice_role_ = "unknown";
    last_voice_is_owner_ = false;

    auto runCheck = [&](const QString& profilePath) -> QPair<bool, QString> {
        if (!QFileInfo::exists(profilePath)) {
            return {false, QString()};
        }
        if (!QFileInfo::exists(lastVoicePath)) {
            return {false, QString()};
        }

        QProcess proc;
        proc.setWorkingDirectory(rootDir);
        proc.start(resolvePythonBin(), {"runtime/voice_profile.py", "--profile", profilePath, "--wav", lastVoicePath, "--check"});
        if (!proc.waitForFinished(15000)) {
            proc.kill();
            return {false, QString()};
        }

        const auto output = QString::fromUtf8(proc.readAllStandardOutput() + proc.readAllStandardError()).trimmed();
        if (output.isEmpty()) {
            return {false, QString()};
        }

        const auto lines = output.split('\n', Qt::SkipEmptyParts);
        for (const auto& line : lines) {
            if (!line.contains("label=")) {
                continue;
            }
            const auto label = line.section("label=", 1).section(' ', 0, 0).trimmed().toLower();
            if (!label.isEmpty()) {
                const auto scorePart = line.section("score=", 1).section(' ', 0, 0).trimmed();
                bool ok = false;
                const double score = scorePart.toDouble(&ok);
                if (ok) {
                    return {true, label + QString("|") + QString::number(score, 'f', 5)};
                }
                return {true, label};
            }
        }
        return {false, QString()};
    };

    const auto ownerResult = runCheck(voice_owner_profile_path_);
    if (ownerResult.first && ownerResult.second.startsWith("owner")) {
        last_voice_label_ = "owner";
        last_voice_role_ = "owner";
        last_voice_is_owner_ = true;
        const auto scorePart = ownerResult.second.section('|', 1);
        if (!scorePart.isEmpty()) {
            last_voice_score_ = scorePart.toDouble();
        }
        return last_voice_role_;
    }

    if (voice_owner_mode_enabled_) {
        const auto trustedResult = runCheck(voice_trusted_profile_path_);
        if (trustedResult.first && trustedResult.second.startsWith("owner")) {
            last_voice_label_ = "trusted";
            last_voice_role_ = "trusted";
            last_voice_is_owner_ = false;
            const auto scorePart = trustedResult.second.section('|', 1);
            if (!scorePart.isEmpty()) {
                last_voice_score_ = scorePart.toDouble();
            }
            return last_voice_role_;
        }
    }

    return last_voice_role_;
}

QString MainWindow::enrollOwnerVoiceProfile() {
    const QString appDir = QCoreApplication::applicationDirPath();
    QDir d(appDir); d.cdUp();
    const QString rootDir = d.absolutePath();
    const QString scriptPath = rootDir + "/voice_recognize.sh";
    const QString profilePath = rootDir + "/data/processed/voice_owner_profile.npz";

    QProcess capture;
    capture.setWorkingDirectory(rootDir);
    capture.start(scriptPath, {});
    if (!capture.waitForFinished(120000)) {
        capture.kill();
        return "Owner enrollment timed out while capturing your voice.";
    }
    if (capture.exitStatus() != QProcess::NormalExit || capture.exitCode() != 0) {
        return "Owner enrollment failed: no usable voice sample was captured.";
    }

    const QString lastVoicePath = rootDir + "/data/processed/last_voice.wav";
    if (!QFileInfo::exists(lastVoicePath)) {
        return "Owner enrollment needs a captured voice sample before it can be saved.";
    }

    QProcess enroll;
    enroll.setWorkingDirectory(rootDir);
    enroll.start(resolvePythonBin(), {"runtime/voice_profile.py", "--profile", profilePath, "--wav", lastVoicePath, "--enroll"});
    if (!enroll.waitForFinished(20000)) {
        enroll.kill();
        return "Owner enrollment could not complete.";
    }

    const auto output = QString::fromUtf8(enroll.readAllStandardOutput() + enroll.readAllStandardError()).trimmed();
    if (enroll.exitStatus() != QProcess::NormalExit || enroll.exitCode() != 0) {
        return output.isEmpty() ? "Owner enrollment failed." : output.left(220);
    }

    last_voice_role_ = "owner";
    last_voice_label_ = "owner";
    last_voice_is_owner_ = true;
    last_voice_score_ = 0.0;
    requestVoiceRoleBadgeRefresh();
    return output.isEmpty() ? "Owner voice profile saved." : output.left(220);
}

QString MainWindow::enrollTrustedVoiceProfile() {
    const QString appDir = QCoreApplication::applicationDirPath();
    QDir d(appDir); d.cdUp();
    const QString rootDir = d.absolutePath();
    const QString scriptPath = rootDir + "/voice_recognize.sh";
    const QString profilePath = rootDir + "/data/processed/voice_trusted_profile.npz";

    QProcess capture;
    capture.setWorkingDirectory(rootDir);
    capture.start(scriptPath, {});
    if (!capture.waitForFinished(120000)) {
        capture.kill();
        return "Trusted voice enrollment timed out while capturing your voice.";
    }
    if (capture.exitStatus() != QProcess::NormalExit || capture.exitCode() != 0) {
        return "Trusted enrollment failed: no usable voice sample was captured.";
    }

    const QString lastVoicePath = rootDir + "/data/processed/last_voice.wav";
    if (!QFileInfo::exists(lastVoicePath)) {
        return "Trusted enrollment needs a captured voice sample before it can be saved.";
    }

    QProcess enroll;
    enroll.setWorkingDirectory(rootDir);
    enroll.start(resolvePythonBin(), {"runtime/voice_profile.py", "--profile", profilePath, "--wav", lastVoicePath, "--enroll"});
    if (!enroll.waitForFinished(20000)) {
        enroll.kill();
        return "Trusted enrollment could not complete.";
    }

    const auto output = QString::fromUtf8(enroll.readAllStandardOutput() + enroll.readAllStandardError()).trimmed();
    if (enroll.exitStatus() != QProcess::NormalExit || enroll.exitCode() != 0) {
        return output.isEmpty() ? "Trusted voice enrollment failed." : output.left(220);
    }

    last_voice_role_ = "trusted";
    last_voice_label_ = "trusted";
    last_voice_is_owner_ = false;
    last_voice_score_ = 0.0;
    requestVoiceRoleBadgeRefresh();
    return output.isEmpty() ? "Trusted voice profile saved." : output.left(220);
}

void MainWindow::requestVoiceRoleBadgeRefresh() {
    // Async: the identity check spawns Python (up to 15s timeout) — running
    // it on the GUI thread froze the window on every voice command/startup.
    if (voice_identity_refresh_in_progress_) {
        voice_identity_refresh_pending_ = true;
        return;
    }
    voice_identity_refresh_in_progress_ = true;

    const QString rootDir = codebeatRootDir();
    const QString lastVoicePath = rootDir + "/data/processed/last_voice.wav";
    const QString ownerPath = rootDir + "/data/processed/voice_owner_profile.npz";
    const QString trustedPath = rootDir + "/data/processed/voice_trusted_profile.npz";
    voice_owner_profile_path_ = ownerPath;
    voice_trusted_profile_path_ = trustedPath;
    const QString python = resolvePythonBin();
    const bool ownerMode = voice_owner_mode_enabled_;

    auto* watcher = new QFutureWatcher<QString>(this);
    QObject::connect(watcher, &QFutureWatcher<QString>::finished, this,
                     [this, watcher, ownerPath, trustedPath]() {
                         const QString result = watcher->result();
                         watcher->deleteLater();
                         last_voice_score_ = 1.0;
                         last_voice_label_ = QStringLiteral("unknown");
                         last_voice_role_ = QStringLiteral("unknown");
                         last_voice_is_owner_ = false;
                         voice_owner_profile_path_ = ownerPath;
                         voice_trusted_profile_path_ = trustedPath;
                         if (result.startsWith(QStringLiteral("owner|"))) {
                             last_voice_label_ = QStringLiteral("owner");
                             last_voice_role_ = QStringLiteral("owner");
                             last_voice_is_owner_ = true;
                             last_voice_score_ = result.section('|', 1).toDouble();
                         } else if (result.startsWith(QStringLiteral("trusted|"))) {
                             last_voice_label_ = QStringLiteral("trusted");
                             last_voice_role_ = QStringLiteral("trusted");
                             last_voice_score_ = result.section('|', 1).toDouble();
                         }
                         voice_identity_refresh_in_progress_ = false;
                         updateVoiceRoleBadge();
                         if (voice_identity_refresh_pending_) {
                             voice_identity_refresh_pending_ = false;
                             requestVoiceRoleBadgeRefresh();
                         }
                     });
    watcher->setFuture(QtConcurrent::run(
        [python, rootDir, lastVoicePath, ownerPath, trustedPath, ownerMode]() -> QString {
            auto runCheck = [&](const QString& profilePath) -> QString {
                if (!QFileInfo::exists(profilePath) || !QFileInfo::exists(lastVoicePath)) {
                    return {};
                }
                QProcess proc;
                proc.setWorkingDirectory(rootDir);
                proc.start(python, {QStringLiteral("runtime/voice_profile.py"), QStringLiteral("--profile"), profilePath,
                                    QStringLiteral("--wav"), lastVoicePath, QStringLiteral("--check")});
                if (!proc.waitForFinished(15000)) {
                    proc.kill();
                    return {};
                }
                const auto output = QString::fromUtf8(proc.readAllStandardOutput() + proc.readAllStandardError());
                for (const auto& line : output.split('\n', Qt::SkipEmptyParts)) {
                    if (!line.contains(QStringLiteral("label="))) {
                        continue;
                    }
                    const auto label = line.section("label=", 1).section(' ', 0, 0).trimmed().toLower();
                    if (label.isEmpty()) {
                        continue;
                    }
                    const auto scorePart = line.section("score=", 1).section(' ', 0, 0).trimmed();
                    bool ok = false;
                    const double score = scorePart.toDouble(&ok);
                    return ok ? label + "|" + QString::number(score, 'f', 5) : label;
                }
                return {};
            };
            const QString owner = runCheck(ownerPath);
            if (owner.startsWith(QStringLiteral("owner"))) {
                return QStringLiteral("owner|") + owner.section('|', 1);
            }
            if (ownerMode) {
                const QString trusted = runCheck(trustedPath);
                if (trusted.startsWith(QStringLiteral("owner"))) {
                    return QStringLiteral("trusted|") + trusted.section('|', 1);
                }
            }
            return {};
        }));
}

QJsonObject MainWindow::loadProfile() const {
    QFile f(profilePath());
    if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const auto doc = QJsonDocument::fromJson(f.readAll());
        if (doc.isObject()) {
            return doc.object();
        }
    }

    // First run: seed with facts we can actually detect on this machine,
    // rather than inventing anything.
    QJsonObject profile;
    QJsonArray skills;
    QJsonArray projects;

    QFile osRelease("/etc/os-release");
    if (osRelease.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const auto content = QString::fromUtf8(osRelease.readAll());
        if (content.contains("Kali", Qt::CaseInsensitive)) {
            skills.push_back("Uses Kali Linux");
        }
    }
    skills.push_back("Builds software in C++ (Qt6)");

    QProcess codeProbe;
    codeProbe.start("bash", {"-lc", "command -v code >/dev/null 2>&1"});
    if (codeProbe.waitForFinished(2000) && codeProbe.exitCode() == 0) {
        skills.push_back("Uses VS Code");
    }

    projects.push_back("Codebeat — C++/Qt neural assistant (this project)");

    profile["skills"] = skills;
    profile["projects"] = projects;
    profile["creator_name"] = "Mr Mufutumari";
    profile["creator_aliases"] = QJsonArray{"Mr Mufutumari", "Mr Lessy", "Mufutumari", "Lessy"};
    profile["owner_name"] = "Mr Mufutumari";
    profile["preferred_honorific"] = "Sir";
    profile["user_aliases"] = QJsonArray{"Sir", "Mr Mufutumari", "Mr Lessy"};
    profile["goals"] = QJsonArray{};
    profile["preferences"] = QJsonArray{};
    profile["activity"] = QJsonArray{};
    saveProfile(profile);
    return profile;
}

void MainWindow::saveProfile(const QJsonObject& profile) const {
    const QString path = profilePath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        f.write(QJsonDocument(profile).toJson());
    }
}

QString MainWindow::profileSummary() const {
    const auto profile = loadProfile();
    QStringList lines;
    lines << "I remember:";

    const auto ownerName = profile.value("owner_name").toString().trimmed();
    const auto creatorName = profile.value("creator_name").toString().trimmed();
    const auto honorific = profile.value("preferred_honorific").toString().trimmed();
    if (!ownerName.isEmpty()) {
        lines << ("  • You are " + ownerName + (honorific.isEmpty() ? QString() : (" (" + honorific + ")")));
    }
    if (!creatorName.isEmpty()) {
        lines << ("  • I was created by " + creatorName);
    }

    auto appendSection = [&](const QString& key) {
        const auto arr = profile.value(key).toArray();
        for (const auto& v : arr) {
            lines << ("  • " + v.toString());
        }
    };
    appendSection("skills");
    appendSection("projects");
    appendSection("goals");
    appendSection("preferences");

    if (lines.size() == 1) {
        return "I don't know much about you yet — try: remember project <name>, remember goal <text>, "
               "remember preference <text>.";
    }
    return lines.join("\n");
}

QString MainWindow::rememberProfileFact(const QString& category, const QString& fact) const {
    static const QMap<QString, QString> categoryKeys = {
        {"project", "projects"}, {"goal", "goals"}, {"preference", "preferences"}, {"skill", "skills"},
        {"user", "user_aliases"}, {"owner", "user_aliases"}, {"name", "owner_name"},
    };
    if (!categoryKeys.contains(category)) {
        return "Unknown category. Try: remember project|goal|preference|skill|user|name: <text>";
    }
    if (fact.trimmed().isEmpty()) {
        return "Nothing to remember — the fact was empty.";
    }

    auto profile = loadProfile();
    const auto key = categoryKeys.value(category);
    if (key == "owner_name" || key == "user_aliases") {
        if (key == "owner_name") {
            profile["owner_name"] = fact.trimmed();
            profile["preferred_honorific"] = profile.value("preferred_honorific").toString().trimmed().isEmpty() ? "Sir" : profile.value("preferred_honorific").toString().trimmed();
        } else {
            auto arr = profile.value(key).toArray();
            QString clean = fact.trimmed();
            if (!arr.contains(clean)) {
                arr.push_back(clean);
            }
            profile[key] = arr;
        }
    } else {
        auto arr = profile.value(key).toArray();
        arr.push_back(fact.trimmed());
        profile[key] = arr;
    }
    saveProfile(profile);
    logActivity(QString("Noted a %1: %2").arg(category, fact.trimmed()));
    return "Got it — I'll remember that " + category + ".";
}

QString MainWindow::logActivity(const QString& text) const {
    auto profile = loadProfile();
    auto activity = profile.value("activity").toArray();

    QJsonObject entry;
    entry["date"] = QDate::currentDate().toString(Qt::ISODate);
    entry["time"] = QTime::currentTime().toString("HH:mm");
    entry["text"] = text;
    activity.push_back(entry);
    while (activity.size() > 200) {
        activity.removeAt(0);
    }
    profile["activity"] = activity;
    saveProfile(profile);
    return "Logged.";
}

QString MainWindow::whatWasIWorkingOn(const QString& when) const {
    QDate target = QDate::currentDate();
    if (when == "yesterday") {
        target = target.addDays(-1);
    }
    const QString targetIso = target.toString(Qt::ISODate);

    const auto profile = loadProfile();
    const auto activity = profile.value("activity").toArray();
    QStringList matches;
    for (const auto& v : activity) {
        const auto obj = v.toObject();
        if (obj.value("date").toString() == targetIso) {
            matches << ("  " + obj.value("time").toString() + " — " + obj.value("text").toString());
        }
    }
    if (matches.isEmpty()) {
        return "I don't have any logged activity for " + when + " yet.";
    }
    return "On " + targetIso + ", here's what I have logged:\n" + matches.join("\n");
}

QString MainWindow::codebeatRootDir() const {
    const QString fromEnv = qEnvironmentVariable("CODEBEAT_ROOT").trimmed();
    if (!fromEnv.isEmpty() && QFileInfo::exists(fromEnv + "/voice_recognize.sh")) {
        return fromEnv;
    }
    QDir dir(QCoreApplication::applicationDirPath());
    for (int i = 0; i < 5; ++i) {
        if (QFileInfo::exists(dir.absoluteFilePath("voice_recognize.sh"))) {
            return dir.absolutePath();
        }
        if (!dir.cdUp()) {
            break;
        }
    }
    QDir cwd(QDir::current());
    for (int i = 0; i < 5; ++i) {
        if (QFileInfo::exists(cwd.absoluteFilePath("voice_recognize.sh"))) {
            return cwd.absolutePath();
        }
        if (!cwd.cdUp()) {
            break;
        }
    }
    QDir d(QCoreApplication::applicationDirPath());
    d.cdUp();
    return d.absolutePath();
}

void MainWindow::loadWakeAliases() {
    wake_aliases_.clear();
    QString raw = qEnvironmentVariable("CODEBEAT_WAKE_ALIASES").trimmed();
    if (raw.isEmpty()) {
        QFile f(codebeatRootDir() + "/.env");
        if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            while (!f.atEnd()) {
                const auto line = QString::fromUtf8(f.readLine()).trimmed();
                if (line.startsWith("CODEBEAT_WAKE_ALIASES=")) {
                    raw = line.mid(line.indexOf('=') + 1).trimmed();
                    raw.remove('"');
                    break;
                }
            }
        }
    }
    const auto addAlias = [this](const QString& alias) {
        const auto a = alias.trimmed();
        if (a.isEmpty()) {
            return;
        }
        for (const auto& existing : wake_aliases_) {
            if (existing.compare(a, Qt::CaseInsensitive) == 0) {
                return;
            }
        }
        wake_aliases_.push_back(a);
    };
    if (!raw.isEmpty()) {
        for (const auto& part : raw.split(',')) {
            addAlias(part);
        }
    }
    for (const char* def : {"codebeat", "hey codebeat", "hello codebeat", "ok codebeat",
                            "okay codebeat", "hello friend"}) {
        addAlias(QString::fromLatin1(def));
    }

    // Follow-up window after a wake word (CODEBEAT_WAKE_WINDOW_SECONDS).
    QString rawWindow = qEnvironmentVariable("CODEBEAT_WAKE_WINDOW_SECONDS").trimmed();
    if (rawWindow.isEmpty()) {
        QFile f(codebeatRootDir() + "/.env");
        if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            while (!f.atEnd()) {
                const auto line = QString::fromUtf8(f.readLine()).trimmed();
                if (line.startsWith("CODEBEAT_WAKE_WINDOW_SECONDS=")) {
                    rawWindow = line.mid(line.indexOf('=') + 1).trimmed();
                    rawWindow.remove('"');
                    break;
                }
            }
        }
    }
    bool windowOk = false;
    const int windowSecs = rawWindow.toInt(&windowOk);
    if (windowOk && windowSecs >= 3) {
        wake_command_window_secs_ = std::min(30, windowSecs);
    }
}

QString MainWindow::ownerDisplayName() const {
    QString fromEnv = qEnvironmentVariable("CODEBEAT_OWNER_NAME").trimmed();
    if (fromEnv.size() >= 2 && fromEnv.startsWith('"') && fromEnv.endsWith('"')) {
        fromEnv = fromEnv.mid(1, fromEnv.size() - 2).trimmed();
    }
    if (!fromEnv.isEmpty()) {
        return fromEnv;
    }
    const auto profile = loadProfile();
    for (const char* key : {"owner_name", "full_name", "name", "user_name"}) {
        const QString v = profile.value(QString::fromLatin1(key)).toString().trimmed();
        if (!v.isEmpty()) {
            return v;
        }
    }
    if (const passwd* pw = getpwuid(getuid())) {
        if (pw->pw_gecos != nullptr) {
            QString gecos = QString::fromUtf8(pw->pw_gecos).section(',', 0, 0).trimmed();
            gecos.remove(QRegularExpression(QStringLiteral("\\s+")));
            if (!gecos.isEmpty()) {
                return gecos;
            }
        }
    }
    const QString user = qEnvironmentVariable("USER").trimmed();
    if (!user.isEmpty()) {
        QString u = user;
        u[0] = u[0].toUpper();
        return u;
    }
    return QStringLiteral("Owner");
}

QString MainWindow::venvSitePackages() const {
    // .venv site-packages dir (for PYTHONPATH-based interpreter fallback when
    // the .venv/bin launchers have been deleted — see ensureVenvLaunchers).
    const QString rootDir = codebeatRootDir();
    const QStringList bases = {rootDir + QStringLiteral("/.venv/lib"),
                               rootDir + QStringLiteral("/../.venv/lib")};
    for (const QString& base : bases) {
        const QDir lib(base);
        if (!lib.exists()) {
            continue;
        }
        const auto dirs = lib.entryInfoList({QStringLiteral("python*")}, QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QFileInfo& d : dirs) {
            const QString sp = d.absoluteFilePath() + QStringLiteral("/site-packages");
            if (QDir(sp).exists()) {
                return sp;
            }
        }
    }
    return {};
}

void MainWindow::ensureVenvLaunchers() {
    // The .venv launchers (python/python3/piper) keep disappearing on this
    // machine (cleanup/antivirus interference). Recreate them at startup so
    // voice/STT/TTS never silently die because a symlink vanished.
    const QString binDir = codebeatRootDir() + QStringLiteral("/.venv/bin");
    if (!QDir(binDir).exists()) {
        return;
    }
    auto ensureLink = [&binDir](const QString& name, const QString& target) {
        const QString link = binDir + QLatin1Char('/') + name;
        if (!QFileInfo::exists(link)) {
            QFile::link(target, link);
        }
    };
    ensureLink(QStringLiteral("python3"), QStringLiteral("/usr/bin/python3"));
    ensureLink(QStringLiteral("python"), QStringLiteral("python3"));
    const QString piperScript = binDir + QStringLiteral("/piper");
    if (QFileInfo(piperScript).isSymLink() && !QFileInfo::exists(piperScript)) {
        QFile::remove(piperScript);  // dangling link — recreate as a real script
    }
    if (!QFileInfo::exists(piperScript)) {
        // Wrapper deliberately uses the SYSTEM python + PYTHONPATH into the
        // venv: the .venv/bin/python* launchers (and the old piper-tts
        // shebang target) keep being deleted on this machine, and anything
        // depending on them dies silently with exit 127.
        const QString sitePackages = venvSitePackages();
        QFile f(piperScript);
        if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
            if (!sitePackages.isEmpty()) {
                f.write(QStringLiteral("#!/bin/sh\nPYTHONPATH=\"%1${PYTHONPATH:+:$PYTHONPATH}\" "
                                       "exec /usr/bin/python3 -m piper \"$@\"\n")
                            .arg(sitePackages)
                            .toUtf8());
            } else {
                f.write(QStringLiteral("#!/bin/sh\nexec \"%1\" -m piper \"$@\"\n")
                            .arg(binDir + QStringLiteral("/python3"))
                            .toUtf8());
            }
            f.close();
            QFile::setPermissions(piperScript,
                                  QFileDevice::ReadOwner | QFileDevice::WriteOwner |
                                      QFileDevice::ExeOwner | QFileDevice::ExeUser |
                                      QFileDevice::ExeGroup | QFileDevice::ExeOther);
        }
    }
}

QString MainWindow::resolvePythonBin() const {
    const QString rootDir = codebeatRootDir();

    const QStringList candidates = {
        rootDir + "/.venv/bin/python",
        rootDir + "/.venv/bin/python3",
        rootDir + "/.venv/bin/python3.13",
        rootDir + "/../.venv/bin/python",
        rootDir + "/../.venv/bin/python3",
        rootDir + "/../.venv/bin/python3.13",
        "/usr/bin/python3",
    };
    for (const QString& candidate : candidates) {
        if (QFileInfo::exists(candidate) && QFileInfo(candidate).isExecutable()) {
            return candidate;
        }
    }
    return "python3";
}

QString MainWindow::runVisionDetect(const QString& imagePath) const {
    if (!QFile::exists(imagePath)) {
        return "Image not found: " + imagePath;
    }

    const QString appDir = QCoreApplication::applicationDirPath();
    QDir d(appDir);
    d.cdUp();
    const QString scriptPath = d.absoluteFilePath("runtime/vision_analyze.py");

    QProcess proc;
    proc.start(resolvePythonBin(), {scriptPath, "--detect", imagePath});
    if (!proc.waitForFinished(15000)) {
        proc.kill();
        return "Object detection timed out.";
    }
    const auto raw = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
    const auto doc = QJsonDocument::fromJson(raw.toUtf8());
    if (!doc.isObject()) {
        const auto err = QString::fromUtf8(proc.readAllStandardError()).trimmed();
        return "Object detection failed to run" + (err.isEmpty() ? QString(".") : (": " + err));
    }
    const auto obj = doc.object();
    if (obj.contains("error")) {
        return "Object detection error: " + obj.value("error").toString();
    }

    const auto detections = obj.value("detections").toObject();
    if (detections.isEmpty()) {
        return "I didn't recognize any faces, people, or eyes in that image (local detector only — no general object recognition yet).";
    }

    QStringList parts;
    for (auto it = detections.constBegin(); it != detections.constEnd(); ++it) {
        parts.push_back(QString("%1 %2").arg(it.value().toArray().size()).arg(it.key()));
    }
    return "Detected: " + parts.join(", ") + ".";
}

QString MainWindow::runOcr(const QString& imagePath) const {
    if (!QFile::exists(imagePath)) {
        return "Image not found: " + imagePath;
    }
    {
        QProcess probe;
        probe.start("bash", {"-lc", "command -v tesseract >/dev/null 2>&1"});
        const bool tesseractAvailable =
            probe.waitForFinished(3000) && probe.exitStatus() == QProcess::NormalExit && probe.exitCode() == 0;
        if (!tesseractAvailable) {
            return "OCR needs the `tesseract` binary. Install it with: sudo apt-get install tesseract-ocr";
        }
    }

    QProcess proc;
    // "stdout" as the output base tells tesseract to print the result instead of writing a file.
    proc.start("tesseract", {imagePath, "stdout"});
    if (!proc.waitForFinished(30000)) {
        proc.kill();
        return "OCR timed out.";
    }
    const auto text = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
    if (text.isEmpty()) {
        const auto err = QString::fromUtf8(proc.readAllStandardError()).trimmed();
        return err.isEmpty() ? "No text found in that image." : ("OCR failed: " + err);
    }
    return text;
}

QString MainWindow::ocrScreen() const {
    const QString appDir = QCoreApplication::applicationDirPath();
    QDir d(appDir);
    d.cdUp();
    const QString shotPath =
        d.absoluteFilePath("data/processed/screenshot_" + QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss") + ".png");
    QDir().mkpath(d.absoluteFilePath("data/processed"));

    auto tryScreenshot = [&](const QString& tool, const QStringList& args) -> bool {
        return QProcess::startDetached(tool, args);
    };
    const bool ok = tryScreenshot("gnome-screenshot", {"-f", shotPath}) ||
                    tryScreenshot("grim", {shotPath}) || tryScreenshot("scrot", {shotPath});
    if (!ok) {
        return "Failed to take screenshot.";
    }
    QThread::msleep(500);
    if (!QFile::exists(shotPath)) {
        return "Screenshot file not created.";
    }
    return runOcr(shotPath);
}

QVector<float> MainWindow::embedTextViaOllama(const QString& text) const {
    if (!ollama_enabled_ || text.trimmed().isEmpty()) {
        return {};
    }
    const QString baseUrl = ollama_base_url_.trimmed().isEmpty()
        ? QStringLiteral("http://localhost:11434")
        : ollama_base_url_.trimmed();
    const QString endpoint = baseUrl.endsWith(QLatin1Char('/'))
        ? baseUrl + QLatin1String("api/embeddings")
        : baseUrl + QLatin1String("/api/embeddings");
    QJsonObject payload;
    payload.insert(QStringLiteral("model"), QStringLiteral("nomic-embed-text"));
    payload.insert(QStringLiteral("prompt"), text);
    const QByteArray body = QJsonDocument(payload).toJson(QJsonDocument::Compact);

    QProcess proc;
    proc.start(QStringLiteral("curl"),
               {QStringLiteral("--silent"), QStringLiteral("--show-error"), QStringLiteral("--fail"),
                QStringLiteral("--max-time"), QStringLiteral("60"),
                QStringLiteral("-H"), QStringLiteral("Content-Type: application/json"),
                QStringLiteral("--data-binary"), QStringLiteral("@-"), endpoint});
    if (!proc.waitForStarted(2000)) {
        return {};
    }
    proc.write(body);
    proc.closeWriteChannel();
    if (!proc.waitForFinished(65000)) {
        proc.kill();
        return {};
    }
    if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
        return {};
    }
    QJsonParseError err;
    const auto doc = QJsonDocument::fromJson(proc.readAllStandardOutput(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        return {};
    }
    QVector<float> out;
    for (const auto& v : doc.object().value(QStringLiteral("embedding")).toArray()) {
        out.append(static_cast<float>(v.toDouble()));
    }
    return out;
}

QString MainWindow::semanticSearch(const QString& query) const {
    const QString indexPath = codebeatRootDir() + "/data/processed/semantic_index.json";
    QFile f(indexPath);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return {};
    }
    QJsonParseError err;
    const auto doc = QJsonDocument::fromJson(f.readAll(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        return {};
    }
    const QJsonArray chunks = doc.object().value(QStringLiteral("chunks")).toArray();
    if (chunks.isEmpty()) {
        return {};
    }
    const QVector<float> q = embedTextViaOllama(query);
    if (q.isEmpty()) {
        return {};
    }
    auto norm = [](const QVector<float>& v) {
        double s = 0;
        for (float x : v) {
            s += static_cast<double>(x) * x;
        }
        return std::sqrt(s);
    };
    const double qNorm = norm(q);
    if (qNorm <= 0) {
        return {};
    }
    struct Scored {
        double score{0};
        QString path;
        QString text;
    };
    QList<Scored> scored;
    for (const auto& v : chunks) {
        const auto o = v.toObject();
        QVector<float> emb;
        for (const auto& e : o.value(QStringLiteral("embedding")).toArray()) {
            emb.append(static_cast<float>(e.toDouble()));
        }
        if (emb.size() != q.size()) {
            continue;
        }
        double dot = 0;
        for (qsizetype i = 0; i < q.size(); ++i) {
            dot += static_cast<double>(q.at(i)) * emb.at(i);
        }
        const double eNorm = norm(emb);
        if (eNorm <= 0) {
            continue;
        }
        const double score = dot / (qNorm * eNorm);
        if (score > 0.35) {
            scored.append({score, o.value(QStringLiteral("path")).toString(),
                           o.value(QStringLiteral("text")).toString()});
        }
    }
    if (scored.isEmpty()) {
        return {};
    }
    std::sort(scored.begin(), scored.end(),
              [](const Scored& a, const Scored& b) { return a.score > b.score; });
    if (scored.size() > 5) {
        scored = scored.mid(0, 5);
    }
    QString out = QStringLiteral("Semantic matches for \u201c%1\u201d:\n").arg(query);
    for (const auto& sItem : scored) {
        QString snippet = sItem.text.simplified();
        if (snippet.size() > 260) {
            snippet = snippet.left(257) + QStringLiteral("…");
        }
        out += QStringLiteral("\n• %1 (%2): %3")
                   .arg(sItem.path)
                   .arg(QString::number(sItem.score, 'f', 2))
                   .arg(snippet);
    }
    return out;
}

void MainWindow::rebuildSemanticIndex() {
    if (semanticIndexing_) {
        return;
    }
    semanticIndexing_ = true;
    if (settingsPage_ != nullptr) {
        settingsPage_->setSemanticStatus(QStringLiteral("Indexing documents…"), true);
    }
    const QString root = codebeatRootDir();
    const QString home = QDir::homePath();
    QPointer<MainWindow> self(this);
    auto indexFuture = QtConcurrent::run([self, root, home]() {
        QList<QFileInfo> candidates;
        auto collect = [&candidates](const QString& path, bool recursive) {
            if (!QDir(path).exists()) {
                return;
            }
            QDirIterator it(path, {QStringLiteral("*.txt"), QStringLiteral("*.md"), QStringLiteral("*.json")},
                            QDir::Files | QDir::NoSymLinks,
                            recursive ? QDirIterator::Subdirectories : QDirIterator::IteratorFlags(0));
            while (it.hasNext()) {
                const QFileInfo fi(it.next());
                if (fi.size() <= 256 * 1024) {
                    candidates.append(fi);
                }
            }
        };
        collect(root + QStringLiteral("/data/raw/knowledge"), false);
        collect(root + QStringLiteral("/memory"), false);
        collect(home + QStringLiteral("/Documents"), true);
        const QFileInfo corpus(root + QStringLiteral("/data/raw/corpus.txt"));
        if (corpus.exists()) {
            candidates.append(corpus);
        }
        std::sort(candidates.begin(), candidates.end(),
                  [](const QFileInfo& a, const QFileInfo& b) { return a.lastModified() > b.lastModified(); });
        if (candidates.size() > 60) {
            candidates = candidates.mid(0, 60);
        }

        struct Chunk {
            QString path;
            QString text;
            QVector<float> embedding;
        };
        QList<Chunk> chunks;
        for (const auto& fi : candidates) {
            if (chunks.size() >= 150 || !self) {
                break;
            }
            QFile f(fi.absoluteFilePath());
            if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
                continue;
            }
            const QString content = QString::fromUtf8(f.readAll());
            f.close();
            QString displayPath = fi.absoluteFilePath();
            if (displayPath.startsWith(home + QLatin1Char('/'))) {
                displayPath = QStringLiteral("~/") + displayPath.mid(home.size() + 1);
            }
            for (int start = 0; start < content.size() && chunks.size() < 150; start += 1000) {
                const QString chunkText = content.mid(start, 1200).trimmed();
                if (chunkText.size() < 80) {
                    continue;
                }
                const int done = chunks.size();
                QMetaObject::invokeMethod(self.data(), [self, done]() {
                    if (self && self->settingsPage_ != nullptr) {
                        self->settingsPage_->setSemanticStatus(QStringLiteral("Indexing chunk %1…").arg(done + 1), true);
                    }
                }, Qt::QueuedConnection);
                QVector<float> emb = self ? self->embedTextViaOllama(chunkText) : QVector<float>{};
                if (emb.isEmpty()) {
                    continue;
                }
                chunks.append({displayPath, chunkText.left(600), emb});
            }
        }

        if (!self) {
            return;
        }
        bool stored = false;
        if (!chunks.isEmpty()) {
            QJsonArray arr;
            for (const auto& ch : chunks) {
                QJsonObject o;
                o.insert(QStringLiteral("path"), ch.path);
                o.insert(QStringLiteral("text"), ch.text);
                QJsonArray embArr;
                for (float value : ch.embedding) {
                    embArr.append(static_cast<double>(value));
                }
                o.insert(QStringLiteral("embedding"), embArr);
                arr.append(o);
            }
            QJsonObject rootObj;
            rootObj.insert(QStringLiteral("model"), QStringLiteral("nomic-embed-text"));
            rootObj.insert(QStringLiteral("chunks"), arr);
            QSaveFile out(root + QStringLiteral("/data/processed/semantic_index.json"));
            if (out.open(QIODevice::WriteOnly | QIODevice::Text)) {
                out.write(QJsonDocument(rootObj).toJson(QJsonDocument::Compact));
                stored = out.commit();
            }
        }
        const int count = chunks.size();
        QMetaObject::invokeMethod(self.data(), [self, count, stored]() {
            if (!self) {
                return;
            }
            self->semanticIndexing_ = false;
            if (self->settingsPage_ != nullptr) {
                self->settingsPage_->setSemanticStatus(
                    stored ? QStringLiteral("Index ready: %1 chunks").arg(count)
                           : QStringLiteral("Embedding model unavailable — pull nomic-embed-text first (Settings → Document Search)"),
                    false);
            }
            if (stored) {
                self->pushNotification(QStringLiteral("Document index ready: %1 chunks").arg(count));
            }
        }, Qt::QueuedConnection);
    });
    (void)indexFuture;
}

QString MainWindow::searchDocuments(const QString& query) const {
    const QString semantic = semanticSearch(query);
    if (!semantic.isEmpty()) {
        return semantic;
    }
    const auto docsDir = codebeatRootDir() + "/data/raw/knowledge";

    QDir dir(docsDir);
    if (!dir.exists()) {
        return "No documents directory found.";
    }

    const auto files = dir.entryList(QStringList{"*.txt", "*.md", "*.json"}, QDir::Files);
    if (files.isEmpty()) {
        return "No documents found in knowledge base.";
    }

    QString bestMatch;
    int bestScore = 0;
    const auto queryKeywords = splitKeywords(query);

    for (const auto& file : files) {
        QFile f(dir.absoluteFilePath(file));
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            continue;
        }
        QTextStream in(&f);
        QString content;
        while (!in.atEnd()) {
            content += in.readLine() + " ";
        }
        f.close();

        const auto docKeywords = splitKeywords(content);
        int score = 0;
        for (const auto& qk : queryKeywords) {
            for (const auto& dk : docKeywords) {
                if (qk == dk) {
                    ++score;
                }
            }
        }

        if (score > bestScore) {
            bestScore = score;
            bestMatch = content.trimmed();
        }
    }

    if (bestScore == 0 || bestMatch.isEmpty()) {
        return "No relevant documents found for: " + query;
    }

    if (bestMatch.size() > 2000) {
        bestMatch = bestMatch.left(2000) + "...";
    }
    return "From documents: " + bestMatch;
}

QString MainWindow::currentTtsStyleSummary() const {
    return QString("Voice style: %1\nTTS: engine=%2, voice=%3, rate=%4, pitch=%5, chunk=%6, pause=%7ms")
        .arg(tts_style_)
        .arg(tts_engine_)
        .arg(tts_voice_)
        .arg(tts_rate_)
        .arg(tts_pitch_)
        .arg(tts_chunk_chars_)
        .arg(tts_pause_ms_);
}

QString MainWindow::normalizeKnowledgeFact(const QString& text) {
    QString out = text;
    out.replace(QRegularExpression("[\r\n]+"), " ");
    out.replace(QRegularExpression("\\s+"), " ");
    out = out.trimmed();
    if (out.endsWith(".")) {
        return out;
    }
    return out + ".";
}

QString MainWindow::learnKnowledgeFact(const QString& rawFact) {
    const auto fact = normalizeKnowledgeFact(rawFact);
    if (fact.isEmpty() || fact == ".") {
        return "Usage: learn: <fact>. Example: learn: Codebeat should ask clarifying questions only when needed.";
    }

    for (const auto& existing : knowledge_corpus_) {
        if (existing.compare(fact, Qt::CaseInsensitive) == 0) {
            return "I already know that fact. No duplicate added.";
        }
    }

    const QString appDir = QCoreApplication::applicationDirPath();
    QDir root(appDir);
    root.cdUp();

    const QString knowledgeDir = root.absoluteFilePath("data/raw/knowledge");
    QDir().mkpath(knowledgeDir);

    const QString learnFile = root.absoluteFilePath("data/raw/knowledge/user_facts.txt");
    const QString corpusFile = root.absoluteFilePath("data/raw/corpus.txt");

    auto appendLine = [&fact](const QString& path) -> bool {
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
            return false;
        }
        QTextStream out(&f);
        out << fact << "\n";
        return true;
    };

    if (!appendLine(learnFile)) {
        return "I couldn't save that fact to knowledge storage.";
    }
    if (!appendLine(corpusFile)) {
        return "I saved the fact to knowledge file, but updating corpus.txt failed.";
    }

    knowledge_corpus_.push_back(fact);
    return "Learned and saved: \"" + fact + "\"";
}

QStringList MainWindow::splitKeywords(const QString& text) {
    QString cleaned = text.toLower();
    cleaned.replace(QRegularExpression("[^a-z0-9\\s]"), " ");
    cleaned.replace(QRegularExpression("\\s+"), " ");
    cleaned = cleaned.trimmed();

    if (cleaned.isEmpty()) {
        return {};
    }

    const QStringList stopwords = {
        "a", "an", "and", "are", "as", "at", "be", "but", "by", "for", "from",
        "how", "i", "in", "is", "it", "me", "my", "of", "on", "or", "that", "the",
        "this", "to", "we", "what", "when", "where", "who", "why", "with", "you", "your",
        "can", "could", "should", "would", "do", "does", "did", "tell", "explain", "about"
    };

    QStringList out;
    for (const auto& tok : cleaned.split(' ', Qt::SkipEmptyParts)) {
        if (tok.size() >= 2 && !stopwords.contains(tok)) {
            out.push_back(tok);
        }
    }
    return out;
}

void MainWindow::ensureKnowledgeLoaded() {
    if (knowledge_loaded_) {
        return;
    }
    knowledge_loaded_ = true;

    const QString appDir = QCoreApplication::applicationDirPath();
    QDir d(appDir);
    d.cdUp();
    const QString corpusPath = d.absoluteFilePath("data/raw/corpus.txt");

    QFile f(corpusPath);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return;
    }

    QTextStream in(&f);
    while (!in.atEnd()) {
        const auto line = in.readLine().trimmed();
        if (!line.isEmpty()) {
            knowledge_corpus_.push_back(line);
        }
    }
}

void MainWindow::ensurePluginCommandsLoaded() {
    if (plugins_loaded_) {
        return;
    }
    plugins_loaded_ = true;
    plugin_commands_ = QJsonArray{};

    const QString appDir = QCoreApplication::applicationDirPath();
    QDir d(appDir);
    d.cdUp();
    plugin_commands_path_ = d.absoluteFilePath("data/raw/plugins/commands.json");

    QFile f(plugin_commands_path_);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return;
    }

    const auto raw = f.readAll();
    QJsonParseError err{};
    const auto doc = QJsonDocument::fromJson(raw, &err);
    if (err.error != QJsonParseError::NoError) {
        return;
    }

    if (doc.isArray()) {
        plugin_commands_ = doc.array();
        return;
    }

    if (doc.isObject()) {
        const auto root = doc.object();
        if (root.contains("commands") && root.value("commands").isArray()) {
            plugin_commands_ = root.value("commands").toArray();
        }
    }
}

QString MainWindow::pluginStatus() const {
    if (plugin_commands_path_.isEmpty()) {
        return "Plugin system is ready. Run `plugin reload` to load commands from data/raw/plugins/commands.json.";
    }

    QFileInfo fi(plugin_commands_path_);
    const QString exists = fi.exists() ? "yes" : "no";
    return QString("Plugins loaded: %1\nPlugin file: %2\nFile exists: %3")
        .arg(plugin_commands_.size())
        .arg(plugin_commands_path_)
        .arg(exists);
}

QString MainWindow::tryHandlePluginCommand(const QString& text, bool& handled) {
    handled = false;
    ensurePluginCommandsLoaded();

    const auto lowered = text.trimmed().toLower();

    if (lowered == "plugin status" || lowered == "plugins status") {
        handled = true;
        return pluginStatus();
    }

    if (lowered == "plugin reload" || lowered == "plugins reload") {
        handled = true;
        plugins_loaded_ = false;
        plugin_commands_ = QJsonArray{};
        ensurePluginCommandsLoaded();
        return "Plugin definitions reloaded. " + pluginStatus();
    }

    for (const auto& entry : plugin_commands_) {
        if (!entry.isObject()) {
            continue;
        }

        const auto obj = entry.toObject();
        const bool enabled = !obj.contains("enabled") || obj.value("enabled").toBool(true);
        if (!enabled) {
            continue;
        }

        const auto trigger = obj.value("trigger").toString().trimmed().toLower();
        if (trigger.isEmpty() || trigger != lowered) {
            continue;
        }

        const auto action = obj.value("action").toString("reply").trimmed().toLower();
        const auto value = obj.value("value").toString().trimmed();
        handled = true;

        if (action == "reply") {
            return value.isEmpty() ? "Plugin matched, but no reply text is configured." : value;
        }

        if (action == "open_url") {
            if (value.isEmpty()) {
                return "Plugin matched, but no URL is configured.";
            }
            const bool ok = QProcess::startDetached("xdg-open", {value});
            return ok ? ("Opening plugin URL: " + value) : "Plugin URL action failed to start.";
        }

        if (action == "run") {
            const bool allowRun = obj.value("allow_run").toBool(false);
            if (!allowRun) {
                return "Plugin run action is disabled. Set allow_run=true for this command.";
            }
            if (value.isEmpty()) {
                return "Plugin matched, but no shell command is configured.";
            }

            bool needsConfirm = false;
            if (!isCommandAllowed("run " + value, needsConfirm)) {
                return "Plugin run command blocked by safety policy.";
            }

            if (needsConfirm && pending_confirmation_cmd_.isEmpty()) {
                pending_confirmation_cmd_ = value;
                return "Execute: " + value + "?\n\nReply 'yes' to confirm or 'no' to cancel.";
            }

            if (needsConfirm && pending_confirmation_cmd_ == value) {
                pending_confirmation_cmd_.clear();
            }

            if (containsShellMetacharacters(value)) {
                return "Plugin command blocked: shell metacharacters are not allowed.";
            }

            const bool ok = QProcess::startDetached("/bin/sh", {"-c", value});
            return ok ? ("Running plugin command: " + value) : "Plugin run action failed to start.";
        }

        return "Plugin action is unknown. Supported actions: reply, open_url, run.";
    }

    return {};
}

QString MainWindow::retrieveKnowledgeReply(const QString& query) const {
    if (knowledge_corpus_.empty()) {
        return {};
    }

    const auto qk = splitKeywords(query);
    if (qk.isEmpty()) {
        return {};
    }

    int bestScore = 0;
    QString bestLine;
    for (const auto& line : knowledge_corpus_) {
        const auto lk = splitKeywords(line);
        if (lk.isEmpty()) {
            continue;
        }

        int score = 0;
        for (const auto& q : qk) {
            if (lk.contains(q)) {
                ++score;
            }
        }

        if (score > bestScore) {
            bestScore = score;
            bestLine = line;
        }
    }

    if (bestScore <= 0 || bestLine.isEmpty()) {
        return {};
    }

    return "From my local knowledge: " + bestLine;
}

QString MainWindow::normalizeVoiceTranscript(const QString& text) const {
    QString t = text.trimmed();
    if (t.isEmpty()) {
        return t;
    }

    t = t.toLower();
    t.replace(QRegularExpression("^[\\s\\p{P}]+|[\\s\\p{P}]+$"), "");
    t.replace(QRegularExpression("^(codebeat|hey codebeat|okay codebeat|ok codebeat|hello codebeat)\\s*[,;:-]*\\s*"), "");
    t.replace(QRegularExpression("^(and then|then|so|please)\\s+"), "");
    t.replace(QRegularExpression("\\s+"), " ");

    const QStringList fillerOnly = {
        "and", "then", "so", "please", "okay", "ok", "uh", "um",
        "and then", "okay then", "ok then"
    };
    if (fillerOnly.contains(t)) {
        return {};
    }

    // Collapse repeated full command phrases from noisy ASR output.
    t.replace(QRegularExpression("^(open terminal[\\s,]*){2,}$"), "open terminal");
    t.replace(QRegularExpression("^(open chrome[\\s,]*){2,}$"), "open chrome");
    t.replace(QRegularExpression("^(open vs code[\\s,]*){2,}$"), "open vs code");
    t.replace(QRegularExpression("^(voice status[\\s,]*){2,}$"), "voice status");
    t.replace(QRegularExpression("^(status[\\s,]*){2,}$"), "status");

    if (t == "what time is it" || t == "whats the time" || t == "tell me the time") {
        return "time";
    }
    if (t == "microphone status" || t == "voice health" || t == "mic health") {
        return "voice status";
    }

    t.replace(QRegularExpression("^open (google )?chrome( browser)?$"), "open chrome");
    t.replace(QRegularExpression("^open (v\\s*s|vs|visual studio) code$"), "open vs code");
    t.replace(QRegularExpression("^open terminal( app)?$"), "open terminal");
    t.replace(QRegularExpression("^search for "), "search ");

    // Intent extraction from noisy/free-form ASR text. ONLY for short,
    // command-like utterances: contains() checks on a long question mangle
    // it ("explain terminal locking" -> "lock"!) and swallow real questions
    // like "tell me what you understand about multitasking".
    const int wordCount =
        static_cast<int>(t.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts).size());
    if (wordCount <= 6) {
        const auto has = [&t](const QString& needle) { return t.contains(needle); };

        if ((has("voice") || has("mic") || has("microphone")) &&
            (has("status") || has("check") || has("health"))) {
            return "voice status";
        }
        if (has("lock") || has("relock")) {
            return "lock";
        }
        if (has("time") && (has("what") || has("tell") || has("current"))) {
            return "time";
        }

        if (has("terminal")) {
            return "open terminal";
        }
        if (has("chrome") || (has("browser") && has("open"))) {
            return "open chrome";
        }
        if ((has("vs") && has("code")) || has("visual studio code") || has("vscode")) {
            return "open vs code";
        }

        const int sidx = t.indexOf("search ");
        if (sidx == 0) {
            auto q = t.mid(sidx + 7).trimmed();
            q.replace(QRegularExpression("^[\\p{P}\\s]+|[\\p{P}\\s]+$"), "");
            if (!q.isEmpty()) {
                return "search " + q;
            }
        }

        if (has("status")) {
            return "status";
        }
    }

    if (t.startsWith("open terminal")) return "open terminal";
    if (t.startsWith("open chrome")) return "open chrome";
    if (t.startsWith("open vs code")) return "open vs code";
    if (t.startsWith("voice status")) return "voice status";

    return t.trimmed();
}

QString MainWindow::inferIntentCommand(const QString& text) const {
    QString normalized = text.trimmed().toLower();
    if (normalized.isEmpty()) {
        return {};
    }

    // Paths must survive punctuation stripping below ("README.md" would
    // become "readme md" and miss the project-file handler entirely).
    if (normalized.startsWith(QStringLiteral("open project file ")) ||
        normalized.startsWith(QStringLiteral("open file "))) {
        return text.trimmed();
    }
    if (normalized.startsWith(QStringLiteral("open "))) {
        const QString remainder = normalized.mid(5);
        if (remainder.contains(QLatin1Char('/')) || remainder.contains(QLatin1Char('.'))) {
            return text.trimmed();
        }
    }

    normalized.replace(QRegularExpression(R"([\p{P}\s]+)"), " ");
    normalized.replace(QRegularExpression(R"(\s+)"), " ");
    normalized = normalized.trimmed();

    const auto has = [&normalized](const QString& needle) { return normalized.contains(needle); };
    const bool openAction = has("open") || has("launch") || has("start");

    if (has("write code") || has("open vscode") || has("open vs code") ||
        (has("write") && has("code")) || (has("code") && has("editor")) ||
        (has("i want") && has("code"))) {
        return "open vs code";
    }

    if ((has("browser") && openAction) || has("open chrome") ||
        has("browse the web") || has("search the web") || has("internet browser")) {
        return "open chrome";
    }

    {
        QRegularExpression docsRx(R"(^(?:please\s+)?(?:open|show|find|search)\s+(?:the\s+)?(?:docs|documentation)\s+(?:for\s+)?(.+)$)");
        const auto m = docsRx.match(normalized);
        if (m.hasMatch()) {
            const auto topic = m.captured(1).trimmed();
            if (!topic.isEmpty()) {
                return "search " + topic + " documentation";
            }
        }
    }

    {
        QRegularExpression searchRx(R"(^(?:please\s+)?(?:search|google|look up|lookup|find)\s+(?:for\s+)?(.+)$)");
        const auto m = searchRx.match(normalized);
        if (m.hasMatch()) {
            const auto query = m.captured(1).trimmed();
            if (!query.isEmpty()) {
                return "search " + query;
            }
        }
    }

    if ((has("downloads") || has("download folder") || has("downloads folder")) &&
        (has("open") || has("show") || has("launch") || has("browse"))) {
        return "open downloads";
    }

    if ((has("editor") || has("code editor") || has("text editor")) && openAction) {
        return "open vs code";
    }

    if ((has("terminal") || has("shell") || has("command line") || has("console")) &&
        (openAction || normalized == "terminal" || normalized == "open terminal")) {
        return "open terminal";
    }

    if ((has("close") || has("quit") || has("exit")) &&
        (has("browser") || has("chrome") || has("chromium"))) {
        return "close chrome";
    }

    if (has("voice status") || (has("voice") && has("status")) || (has("microphone") && has("status"))) {
        return "voice status";
    }

    if ((has("voice") || has("speaker") || has("speaking")) &&
        (has("role") || has("identity") || has("who"))) {
        return "voice role";
    }

    if (has("voice") && has("style") && has("status")) {
        return "voice style status";
    }

    {
        QRegularExpression voiceStyleSetRx(R"(^(?:please\s+)?(?:set|change|use|switch(?:\s+to)?)\s+(?:the\s+)?voice\s+style\s+(?:to\s+)?(\w+)$)");
        const auto m = voiceStyleSetRx.match(normalized);
        if (m.hasMatch()) {
            const auto style = m.captured(1).trimmed();
            if (!style.isEmpty()) {
                return "voice style " + style;
            }
        }
    }

    {
        QRegularExpression voiceStyleShortRx(R"(^(?:please\s+)?voice\s+style\s+(\w+)$)");
        const auto m = voiceStyleShortRx.match(normalized);
        if (m.hasMatch()) {
            const auto style = m.captured(1).trimmed();
            if (!style.isEmpty()) {
                return "voice style " + style;
            }
        }
    }

    if ((has("battery") && (has("status") || has("health") || has("check"))) || has("power status")) {
        return "battery status";
    }

    if (has("running processes") || (has("show") && has("process")) || has("task list")) {
        return "show running processes";
    }

    if (has("screenshot") || has("screen capture") || has("capture the screen")) {
        return "take screenshot";
    }

    if (has("refresh") && has("auto") && (has("on") || has("enable"))) {
        return "refresh auto on";
    }
    if (has("refresh") && has("auto") && (has("off") || has("disable"))) {
        return "refresh auto off";
    }
    if ((has("refresh") && has("auto") && has("status")) ||
        (has("is") && has("auto") && has("refresh") && has("on"))) {
        return "refresh auto status";
    }
    if (has("refresh") && (has("ui") || has("app") || has("screen"))) {
        return "refresh app";
    }

    if ((has("volume") && (has("up") || has("increase") || has("louder") || has("raise"))) ||
        has("turn volume up")) {
        return "volume up";
    }
    if ((has("volume") && (has("down") || has("decrease") || has("quieter") || has("lower"))) ||
        has("turn volume down")) {
        return "volume down";
    }
    if ((has("volume") && has("mute")) || has("mute audio") || has("mute sound")) {
        return "mute";
    }
    if ((has("volume") && has("unmute")) || has("unmute audio") || has("unmute sound")) {
        return "unmute";
    }

    if ((has("create") || has("make") || has("new")) && has("folder")) {
        QString folderName = normalized;
        folderName.replace(QRegularExpression(R"(^(please\s+)?(create|make|new)\s+(a\s+)?folder(\s+called|\s+named|\s+for)?\s*)"), "");
        folderName.replace(QRegularExpression(R"(^(please\s+)?(create|make)\s+(a\s+)?new\s+folder(\s+called|\s+named|\s+for)?\s*)"), "");
        folderName = folderName.trimmed();
        if (folderName.isEmpty()) {
            return "create folder";
        }
        return "create folder " + folderName;
    }

    if (has("standby") && (has("on") || has("enable") || has("start"))) {
        return "voice standby on";
    }
    if (has("standby") && (has("off") || has("disable") || has("stop"))) {
        return "voice standby off";
    }
    if (has("standby") && (has("more sensitive") || has("increase sensitivity") || has("sensitivity up"))) {
        return "voice standby sensitivity up";
    }
    if (has("standby") && (has("less sensitive") || has("decrease sensitivity") || has("sensitivity down"))) {
        return "voice standby sensitivity down";
    }

    if (has("voice") && (has("enroll") || has("train")) && has("owner")) {
        return "voice enroll owner";
    }
    if (has("voice") && (has("enroll") || has("train")) && has("trusted")) {
        return "voice enroll trusted";
    }

    if ((has("code") || has("coding") || has("project")) && has("status")) {
        return "code status";
    }

    if ((has("summarize") || has("summary")) && has("diff")) {
        return "code diff summary";
    }

    if (has("recent") && has("commit")) {
        return "code recent commits";
    }

    {
        QRegularExpression openFileRx(R"(^(?:please\s+)?(?:open|show)\s+(?:project\s+)?file\s+(.+)$)");
        const auto m = openFileRx.match(normalized);
        if (m.hasMatch()) {
            const auto rel = m.captured(1).trimmed();
            if (!rel.isEmpty()) {
                return "open project file " + rel;
            }
        }
    }

    {
        QRegularExpression branchRx(R"(^(?:please\s+)?(?:create|start)\s+(?:a\s+)?(?:feature\s+)?branch\s+(.+)$)");
        const auto m = branchRx.match(normalized);
        if (m.hasMatch()) {
            const auto branch = m.captured(1).trimmed();
            if (!branch.isEmpty()) {
                return "create feature branch " + branch;
            }
        }
    }

    return {};
}

QString MainWindow::loadSafetyPolicy() {
    const QString appDir = QCoreApplication::applicationDirPath();
    QDir root(appDir);
    root.cdUp();
    const QString envFile = root.absoluteFilePath(".env");

    qsizetype enabledPos = -1, confirmRunPos = -1, confirmExecPos = -1;
    QString enabledValue = "1", confirmRunValue = "1", confirmExecValue = "1";

    QFile f(envFile);
    if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        while (!f.atEnd()) {
            const auto line = QString::fromUtf8(f.readLine()).trimmed();
            if (line.isEmpty() || line.startsWith("#")) continue;
            if (line.startsWith("CODEBEAT_SAFETY_MODE=")) {
                enabledValue = line.mid(21).trimmed();
            }
            if (line.startsWith("CODEBEAT_CONFIRM_RUN=")) {
                confirmRunValue = line.mid(21).trimmed();
            }
            if (line.startsWith("CODEBEAT_CONFIRM_EXECUTE=")) {
                confirmExecValue = line.mid(25).trimmed();
            }
        }
        f.close();
    }

    safety_mode_enabled_ = (enabledValue != "0" && enabledValue.toLower() != "false");
    require_confirm_for_run_ = (confirmRunValue != "0" && confirmRunValue.toLower() != "false");
    require_confirm_for_execute_ = (confirmExecValue != "0" && confirmExecValue.toLower() != "false");

    return QString("Safety policy loaded: mode=%1, require_run_confirm=%2, require_exec_confirm=%3")
            .arg(safety_mode_enabled_ ? "ON" : "OFF")
            .arg(require_confirm_for_run_ ? "yes" : "no")
            .arg(require_confirm_for_execute_ ? "yes" : "no");
}

bool MainWindow::requiresConfirmation(const QString& cmd) const {
    if (!safety_mode_enabled_) return false;
    
    const auto lowered = cmd.trimmed().toLower();
    if (lowered.startsWith("run ")) return require_confirm_for_run_;
    if (lowered.startsWith("execute ")) return require_confirm_for_execute_;
    return false;
}

bool MainWindow::isCommandAllowed(const QString& cmd, bool& needsConfirm) const {
    needsConfirm = false;
    if (!safety_mode_enabled_) return true;
    
    needsConfirm = requiresConfirmation(cmd);
    return true;
}

QString MainWindow::voiceDiagnostics() const {
    auto hasCommand = [](const QString& cmd) {
        QProcess proc;
        proc.start("bash", {"-lc", "command -v " + cmd + " >/dev/null 2>&1"});
        if (!proc.waitForFinished(3000)) {
            proc.kill();
            return false;
        }
        return proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0;
    };

    const bool hasArecord = hasCommand("arecord");
    const bool hasPwRecord = hasCommand("pw-record");
    const bool hasParec = hasCommand("parec");
    const bool hasFfmpeg = hasCommand("ffmpeg");
    const bool hasWhisperCli = hasCommand("whisper");
    const bool hasSpdSay = hasCommand("spd-say");
    const bool hasEspeakNg = hasCommand("espeak-ng");
    const bool hasEspeak = hasCommand("espeak");
    const bool hasPiper = hasCommand("piper");

    const QString appDir = QCoreApplication::applicationDirPath();
    QDir d(appDir);
    d.cdUp(); // from build_gui -> project root
    const QString rootDir = d.absolutePath();

    QString pythonBin;
    const QString venvLocal = rootDir + "/.venv/bin/python";
    const QString venvParent = rootDir + "/../.venv/bin/python";

    if (QFileInfo::exists(venvLocal) && QFileInfo(venvLocal).isExecutable()) {
        pythonBin = venvLocal;
    } else if (QFileInfo::exists(venvParent) && QFileInfo(venvParent).isExecutable()) {
        pythonBin = venvParent;
    } else if (hasCommand("python3")) {
        pythonBin = "python3";
    }

    bool hasPythonWhisper = false;
    if (!pythonBin.isEmpty()) {
        QProcess pyProbe;
        pyProbe.start(pythonBin, {"-c", "import whisper"});
        if (pyProbe.waitForFinished(5000) &&
            pyProbe.exitStatus() == QProcess::NormalExit &&
            pyProbe.exitCode() == 0) {
            hasPythonWhisper = true;
        }
    }

    const QString activeRecorder =
        hasArecord ? "arecord" :
        (hasPwRecord ? "pw-record" :
        (hasParec ? "parec" :
        (hasFfmpeg ? "ffmpeg" : "none")));

    const QString activeAsr =
        hasWhisperCli ? "whisper CLI" :
        (hasPythonWhisper ? "python openai-whisper" : "none");

    QString report;
    report += "Voice diagnostics:";
    report += "\n• Recorder backends: arecord=" + QString(hasArecord ? "yes" : "no") +
              ", pw-record=" + QString(hasPwRecord ? "yes" : "no") +
              ", parec=" + QString(hasParec ? "yes" : "no") +
              ", ffmpeg=" + QString(hasFfmpeg ? "yes" : "no");
    report += "\n• ASR backends: whisper_cli=" + QString(hasWhisperCli ? "yes" : "no") +
              ", python_whisper=" + QString(hasPythonWhisper ? "yes" : "no");
    report += "\n• Active recorder candidate: " + activeRecorder;
    report += "\n• Active ASR candidate: " + activeAsr;
    report += "\n• TTS backends: piper=" + QString(hasPiper ? "yes" : "no") +
              ", spd-say=" + QString(hasSpdSay ? "yes" : "no") +
              ", espeak-ng=" + QString(hasEspeakNg ? "yes" : "no") +
              ", espeak=" + QString(hasEspeak ? "yes" : "no");
    report += "\n• TTS config: engine=" + tts_engine_ +
              ", voice=" + tts_voice_ +
              ", rate=" + QString::number(tts_rate_);
    report += ", max_chars=" + QString::number(tts_max_chars_) +
              ", chunk_chars=" + QString::number(tts_chunk_chars_) +
              ", pause_ms=" + QString::number(tts_pause_ms_);
    report += ", style=" + tts_style_;
    if (!tts_piper_model_path_.isEmpty()) {
        report += "\n• Piper model: " + tts_piper_model_path_;
    }

    if (!pythonBin.isEmpty()) {
        report += "\n• Python path: " + pythonBin;
    }

    if (activeRecorder == "none") {
        report += "\n• Fix: install one recorder backend (arecord / pw-record / parec / ffmpeg).";
    }
    if (activeAsr == "none") {
        report += "\n• Fix: install whisper CLI or pip package openai-whisper in your venv.";
    }

    report += "\n• Tip: set CODEBEAT_PULSE_SOURCE to choose a specific mic source.";
    return report;
}

void MainWindow::updateVoiceRoleBadge() {
    if (voiceModeBadge_ == nullptr) {
        return;
    }

    QString roleLabel = voice_owner_mode_enabled_ ? last_voice_role_.toUpper() : "IDENTITY OFF";
    QString roleColor = "#9bb0bf";
    QString roleBg = "#10161f";
    QString roleBorder = "#294456";

    if (last_voice_role_ == "owner") {
        roleColor = "#9effc9";
        roleBg = "#10251b";
        roleBorder = "#1d8d5e";
    } else if (last_voice_role_ == "trusted") {
        roleColor = "#ffd36e";
        roleBg = "#272012";
        roleBorder = "#8f6a18";
    } else if (!voice_owner_mode_enabled_) {
        roleColor = "#d2d9df";
        roleBg = "#131c22";
        roleBorder = "#384d5b";
    }

    const QString text = QString("%1 • %2").arg(voiceModeBadge_->text().split("•").value(0).trimmed(), roleLabel);
    voiceModeBadge_->setText(text);
    voiceModeBadge_->setStyleSheet(
        "QLabel {"
        "  background-color: " + roleBg + ";"
        "  color: " + roleColor + ";"
        "  border: 1px solid " + roleBorder + ";"
        "  border-radius: 7px;"
        "  padding: 6px 10px;"
        "  font-family: 'Monospace';"
        "  font-size: 10px;"
        "  font-weight: 700;"
        "}"
    );
}

void MainWindow::updateVoiceModeBadge() {
    if (voiceModeBadge_ == nullptr) {
        return;
    }

    QString text;
    QString color;
    QString border;
    QString background;

    if (voiceCaptureInProgress_) {
        text = "🟢 VOICE: LISTENING";
        color = "#9effc9";
        border = "#1d8d5e";
        background = "#10251b";
    } else if (voice_speaking_in_progress_) {
        text = "🔵 VOICE: SPEAKING";
        color = "#8fd8ff";
        border = "#276f99";
        background = "#0f2030";
    } else if (standby_listening_enabled_) {
        text = "🟡 VOICE: STANDBY";
        color = "#ffd36e";
        border = "#8f6a18";
        background = "#272012";
    } else {
        text = "⚪ VOICE: READY";
        color = "#9bb0bf";
        border = "#294456";
        background = "#10161f";
    }

    const QString roleText = voice_owner_mode_enabled_
        ? (last_voice_role_.isEmpty() ? "UNKNOWN" : last_voice_role_.toUpper())
        : "IDENTITY OFF";

    const QString combinedText = QString("%1 • %2").arg(text, roleText);
    if (navSidebar_ != nullptr) {
        QString navText = QStringLiteral("Ready");
        QColor navColor(158, 176, 191);
        if (voiceCaptureInProgress_) {
            navText = QStringLiteral("Listening");
            navColor = QColor(74, 222, 128);
        } else if (voice_speaking_in_progress_) {
            navText = QStringLiteral("Speaking");
            navColor = QColor(125, 211, 252);
        } else if (voiceConversationActive_) {
            navText = QStringLiteral("In conversation");
            navColor = QColor(74, 222, 128);
        } else if (standby_listening_enabled_) {
            navText = QStringLiteral("Listening");
            navColor = QColor(74, 222, 128);
        }
        navSidebar_->setVoiceStatus(navText, navColor);
    }

    voiceModeBadge_->setText(combinedText);
    voiceModeBadge_->setStyleSheet(
        "QLabel {"
        "  background-color: " + background + ";"
        "  color: " + color + ";"
        "  border: 1px solid " + border + ";"
        "  border-radius: 7px;"
        "  padding: 6px 10px;"
        "  font-family: 'Monospace';"
        "  font-size: 10px;"
        "  font-weight: 700;"
        "}"
    );

    updateAiHomeSurface();
}

void MainWindow::speakText(const QString& text, bool force) {
    if (!voice_output_enabled_ && !force) {
        return;
    }

    QString speakable = text;
    speakable.replace(QRegularExpression("<[^>]+>"), " ");
    speakable.replace(QRegularExpression("```[\\s\\S]*?```"), " ");
    speakable.replace('`', " ");
    speakable.replace(QStringLiteral("**"), QString());
    speakable.replace(QStringLiteral("__"), QString());
    speakable.replace(QRegularExpression(QStringLiteral("^#{1,6}\\s+"), QRegularExpression::MultilineOption), QString());
    speakable.replace(QRegularExpression("https?://\\S+"), " link ");
    speakable.replace("C++", "C plus plus", Qt::CaseInsensitive);
    speakable.replace("Qt", "Q T", Qt::CaseInsensitive);
    speakable.replace("UI", "U I", Qt::CaseInsensitive);
    speakable.replace("API", "A P I", Qt::CaseInsensitive);
    speakable.replace("vs", "versus", Qt::CaseInsensitive);
    speakable.replace("->", ", then ");
    speakable.replace("::", ", ");
    speakable.replace("/", " slash ");
    speakable.replace("_", " ");
    speakable.replace(QRegularExpression("[\\r\\n]+"), " ");
    speakable.replace(QRegularExpression("\\s+"), " ");
    speakable = speakable.trimmed();

    if (speakable.isEmpty()) {
        return;
    }

    if (speakable.size() > tts_max_chars_) {
        // Truncate at a sentence boundary so speech never dies mid-word.
        QString cut = speakable.left(tts_max_chars_);
        const int lastStop = std::max({cut.lastIndexOf(QLatin1Char('.')),
                                       cut.lastIndexOf(QLatin1Char('!')),
                                       cut.lastIndexOf(QLatin1Char('?'))});
        if (lastStop > 80) {
            cut = cut.left(lastStop + 1);
        }
        speakable = cut.trimmed() + "...";
    }

    QStringList chunks;
    const auto sentences = speakable.split(QRegularExpression("(?<=[.!?;:])\\s+"), Qt::SkipEmptyParts);
    if (!sentences.isEmpty()) {
        QString acc;
        for (const auto& s : sentences) {
            const auto piece = s.trimmed();
            if (piece.isEmpty()) {
                continue;
            }
            if (acc.isEmpty()) {
                acc = piece;
                continue;
            }
            if (acc.size() + 1 + piece.size() <= tts_chunk_chars_) {
                acc += " " + piece;
            } else {
                chunks.push_back(acc);
                acc = piece;
            }
        }
        if (!acc.isEmpty()) {
            chunks.push_back(acc);
        }
    }

    if (chunks.isEmpty()) {
        chunks.push_back(speakable);
    }

    if (activeSpeechProcess_ && activeSpeechProcess_->state() == QProcess::Running) {
        activeSpeechProcess_->kill();
    }

    auto* speechProc = new QProcess(this);
    activeSpeechProcess_ = speechProc;
    voice_speaking_in_progress_ = true;
    updateVoiceModeBadge();
    // Deaf while speaking: otherwise the mic hears our own voice and the
    // wake-word logic fires on ourselves.
    pauseVoiceServer(true);

    QObject::connect(speechProc, &QProcess::finished, this,
                     [this, speechProc](int exitCode, QProcess::ExitStatus) {
                         if (mainWindowDestroying_) {
                             return;
                         }
                         qInfo() << "[tts] speech finished, exitCode:" << exitCode;
                         if (speechProc == activeSpeechProcess_) {
                            activeSpeechProcess_ = nullptr;
                            voice_speaking_in_progress_ = false;
                            updateVoiceModeBadge();
                            pauseVoiceServer(false);
                            maybeContinueVoiceConversation();
                         }
                         speechProc->deleteLater();
                     });

    QObject::connect(speechProc, &QProcess::errorOccurred, this,
                     [this, speechProc](QProcess::ProcessError procError) {
                         if (mainWindowDestroying_) {
                             return;
                         }
                         qWarning() << "[tts] speech process error:" << procError;
                         if (speechProc == activeSpeechProcess_) {
                            activeSpeechProcess_ = nullptr;
                            voice_speaking_in_progress_ = false;
                            updateVoiceModeBadge();
                            pauseVoiceServer(false);
                            maybeContinueVoiceConversation();
                         }
                         speechProc->deleteLater();
                     });

    const QString ttsScript =
        "text_block=$(cat \"$1\"); "
        "rate=\"$2\"; "
        "voice=\"$3\"; "
        "engine=\"$4\"; "
        "pitch=\"$5\"; "
        "piper_model=\"$6\"; "
        "piper_speaker=\"$7\"; "
        "pause_ms=\"$8\"; "
        "tts_file=\"$9\"; "
        "piper_bin=\"${10:-piper}\"; "
        "if [[ -n \"${11:-}\" ]]; then export PYTHONPATH=\"${11}:${PYTHONPATH}\"; fi; "
        ""
        "has() { command -v \"$1\" >/dev/null 2>&1; }; "
        ""
        "try_piper() { "
        "  local text=\"$1\"; "
        "  [[ -n \"$piper_model\" ]] || return 1; "
        "  [[ -f \"$piper_model\" ]] || return 1; "
        "  [[ -x \"$piper_bin\" ]] || has \"$piper_bin\" || return 1; "
        "  local tmp_wav; "
        "  tmp_wav=$(mktemp /tmp/codebeat_tts_XXXXXX.wav) || return 1; "
        "  local speaker_args=(); "
        "  if [[ -n \"$piper_speaker\" && \"$piper_speaker\" != \"-1\" ]]; then "
        "    speaker_args=(--speaker \"$piper_speaker\"); "
        "  fi; "
        "  run_piper() { case \"$(basename \"$piper_bin\")\" in python*) \"$piper_bin\" -m piper \"$@\" ;; *) \"$piper_bin\" \"$@\" ;; esac; }; "
        "  if ! printf '%s' \"$text\" | run_piper --model \"$piper_model\" \"${speaker_args[@]}\" --output_file \"$tmp_wav\" >/dev/null 2>&1; then "
        "    rm -f \"$tmp_wav\"; return 1; "
        "  fi; "
        "  if has paplay; then paplay \"$tmp_wav\" >/dev/null 2>&1; "
        "  elif has pw-play; then pw-play \"$tmp_wav\" >/dev/null 2>&1; "
        "  elif has aplay; then aplay -q \"$tmp_wav\" >/dev/null 2>&1; "
        "  elif has ffplay; then ffplay -nodisp -autoexit -loglevel error \"$tmp_wav\" >/dev/null 2>&1; "
        "  else rm -f \"$tmp_wav\"; return 1; fi; "
        "  local rc=$?; rm -f \"$tmp_wav\"; return $rc; "
        "}; "
        ""
        "try_spdsay() { "
        "  local text=\"$1\"; "
        "  has spd-say || return 1; "
        "  spd-say \"--wait\" \"--rate=10\" \"$text\" >/dev/null 2>&1; return $?; "
        "}; "
        ""
        "try_espeak_ng() { "
        "  local text=\"$1\"; "
        "  has espeak-ng || return 1; "
        "  if [[ -n \"$voice\" ]]; then espeak-ng -s \"$rate\" -p \"$pitch\" -v \"$voice\" \"$text\" >/dev/null 2>&1; return $?; fi; "
        "  espeak-ng -s \"$rate\" -p \"$pitch\" \"$text\" >/dev/null 2>&1; return $?; "
        "}; "
        ""
        "try_espeak() { "
        "  local text=\"$1\"; "
        "  has espeak || return 1; "
        "  if [[ -n \"$voice\" ]]; then espeak -s \"$rate\" -p \"$pitch\" -v \"$voice\" \"$text\" >/dev/null 2>&1; return $?; fi; "
        "  espeak -s \"$rate\" -p \"$pitch\" \"$text\" >/dev/null 2>&1; return $?; "
        "}; "
        ""
        "speak_once() { "
        "  local one=\"$1\"; "
        "  [[ -n \"$one\" ]] || return 0; "
        "  case \"$engine\" in "
        "    piper) try_piper \"$one\" || return 1 ;; "
        "    spd-say) try_spdsay \"$one\" || return 1 ;; "
        "    espeak-ng) try_espeak_ng \"$one\" || return 1 ;; "
        "    espeak) try_espeak \"$one\" || return 1 ;; "
        "    auto|*) "
        "      try_piper \"$one\" || try_spdsay \"$one\" || try_espeak_ng \"$one\" || try_espeak \"$one\" || return 1 ;; "
        "  esac; "
        "  return 0; "
        "}; "
        ""
        "all_ok=0; first=1; "
        "while IFS= read -r line; do "
        "  [[ -n \"$line\" ]] || continue; "
        "  if ! speak_once \"$line\"; then all_ok=1; break; fi; "
        "  if [[ $first -eq 0 && \"$pause_ms\" -gt 0 ]]; then sleep \"$(printf '%.3f' \"${pause_ms}e-3\")\"; fi; "
        "  first=0; "
        "done <<< \"$text_block\"; "
        "rm -f \"$tts_file\"; "
        "exit $all_ok";

    QTemporaryFile ttsFile(QDir::tempPath() + "/codebeat_tts_XXXXXX.txt");
    ttsFile.setAutoRemove(false);
    if (ttsFile.open()) {
        QTextStream out(&ttsFile);
        out << chunks.join("\n");
        ttsFile.close();
        QFile::setPermissions(ttsFile.fileName(), QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    }

    QString piperBin = QStringLiteral("piper");
    {
        const QString rootDir = codebeatRootDir();
        const QStringList piperCandidates = {
            rootDir + QStringLiteral("/.venv/bin/piper"),
            rootDir + QStringLiteral("/.venv/bin/piper-tts"),
            rootDir + QStringLiteral("/.venv/bin/python3"),
            rootDir + QStringLiteral("/.venv/bin/python3.13"),
            rootDir + QStringLiteral("/.venv/bin/python"),
            rootDir + QStringLiteral("/../.venv/bin/python3"),
            rootDir + QStringLiteral("/../.venv/bin/python3.13"),
            QStringLiteral("/usr/bin/python3"),
        };
        for (const QString& candidate : piperCandidates) {
            if (QFileInfo::exists(candidate) && QFileInfo(candidate).isExecutable()) {
                piperBin = candidate;
                break;
            }
        }
    }
    speechProc->start("bash", {
        "-lc",
        ttsScript,
        // bash -c assigns the first arg after the script to $0, so a dummy
        // name is required for $1..$11 to line up. WITHOUT it every arg was
        // shifted by one: cat "$1" read the rate number (no audio ever) and
        // the script's final rm -f "$9" DELETED the Piper binary — the
        // mystery process eating .venv/bin launchers on every spoken reply.
        QStringLiteral("codebeat-tts"),
        ttsFile.fileName(),
        QString::number(std::clamp(tts_rate_, 80, 260)),
        tts_voice_,
        tts_engine_,
        QString::number(std::clamp(tts_pitch_, 0, 99)),
        tts_piper_model_path_,
        QString::number(tts_piper_speaker_),
        QString::number(std::clamp(tts_pause_ms_, 0, 400)),
        ttsFile.fileName(),
        piperBin,
        venvSitePackages()
    });
    if (!speechProc->waitForStarted(800)) {
        if (speechProc == activeSpeechProcess_) {
            activeSpeechProcess_ = nullptr;
            voice_speaking_in_progress_ = false;
            updateVoiceModeBadge();
            pauseVoiceServer(false);
            maybeContinueVoiceConversation();
        }
        speechProc->deleteLater();
    }
}

void MainWindow::updateHeardQueueBadge() {
    if (heardQueueBadge_ == nullptr) {
        return;
    }

    if (heard_queue_.isEmpty()) {
        heardQueueBadge_->setText("📝 HEARD: (empty)");
    } else {
        QStringList recent;
        const qsizetype start = std::max<qsizetype>(0, heard_queue_.size() - 3);
        for (qsizetype i = start; i < heard_queue_.size(); ++i) {
            recent.push_back(heard_queue_.at(i));
        }
        heardQueueBadge_->setText("📝 HEARD: " + recent.join(" • "));
    }
}

void MainWindow::updateAutoRefreshBadge() {
    if (autoRefreshBadge_ == nullptr) {
        return;
    }

    const QString text = auto_refresh_enabled_
        ? QString("↻ AUTO REFRESH: ON (%1s)").arg(QString::number(auto_refresh_interval_ms_ / 1000.0, 'f', 1))
        : "↻ AUTO REFRESH: OFF";

    const QString color = auto_refresh_enabled_ ? "#9effc9" : "#9bb0bf";
    const QString border = auto_refresh_enabled_ ? "#1d8d5e" : "#294456";
    const QString background = auto_refresh_enabled_ ? "#10251b" : "#10161f";

    autoRefreshBadge_->setText(text);
    autoRefreshBadge_->setStyleSheet(
        "QLabel {"
        "  background-color: " + background + ";"
        "  color: " + color + ";"
        "  border: 1px solid " + border + ";"
        "  border-radius: 7px;"
        "  padding: 6px 10px;"
        "  font-family: 'Monospace';"
        "  font-size: 9px;"
        "  font-weight: 700;"
        "}"
    );
}

void MainWindow::refreshUiNow() {
    updateVoiceModeBadge();
    updateHeardQueueBadge();
    updateAutoRefreshBadge();
    if (input_ != nullptr) {
        input_->update();
    }
    if (chatView_ != nullptr) {
        chatView_->viewport()->update();
    }
    updateAiHomeSurface();
    this->update();
    QCoreApplication::processEvents();
}

void MainWindow::applyChatSearch(const QString& query) {
    if (chatView_ == nullptr) {
        return;
    }
    if (query.trimmed().isEmpty()) {
        auto cursor = chatView_->textCursor();
        cursor.movePosition(QTextCursor::End);
        chatView_->setTextCursor(cursor);
        return;
    }

    const bool found = chatView_->find(query);
    if (!found) {
        auto cursor = chatView_->textCursor();
        cursor.movePosition(QTextCursor::Start);
        chatView_->setTextCursor(cursor);
        chatView_->find(query);
    }
}

void MainWindow::updateAiHomeSurface() {
    using namespace codebeat::dashboard::theme;

    if (aiHomeStateLabel_ == nullptr || aiOrbFrame_ == nullptr) {
        return;
    }

    QString stateText = "READY";
    QString stateColor = kAccentCyan;
    QString border = kAccentCyan;
    QString bg = "rgba(8,22,40,200)";

    if (voiceCaptureInProgress_) {
        stateText = "LISTENING";
        stateColor = kAccentGreen;
        border = kAccentGreen;
        bg = "rgba(10,32,20,200)";
    } else if (voice_speaking_in_progress_) {
        stateText = "SPEAKING";
        stateColor = kAccentBlue;
        border = kAccentBlue;
        bg = "rgba(8,18,36,200)";
    } else if (standby_listening_enabled_) {
        stateText = "STANDBY";
        stateColor = kAccentOrange;
        border = kAccentOrange;
        bg = "rgba(30,22,8,200)";
    } else if (ollama_watcher_.isRunning() || streaming_in_progress_) {
        stateText = "THINKING";
        stateColor = kAccentPurple;
        border = kAccentPurple;
        bg = "rgba(18,10,36,200)";
    }

    aiHomeStateLabel_->setText(stateText);
    aiHomeStateLabel_->setStyleSheet(QString("QLabel { color: %1; font-family: 'Monospace'; font-size: 10px; font-weight: 700; background: transparent; border: none; }")
                                     .arg(stateColor));

    const int base = 108;
    int pulse = base;
    if (voiceCaptureInProgress_ || voice_speaking_in_progress_ || standby_listening_enabled_ || ollama_watcher_.isRunning()) {
        const qreal phase = static_cast<qreal>(aiOrbPulseTick_ % 40) / 40.0;
        pulse = base + static_cast<int>(6.0 * std::sin(phase * 6.28318));
    }
    aiOrbFrame_->setFixedSize(pulse, pulse);
    aiOrbFrame_->setStyleSheet(
        QString("QFrame {"
                "  background-color: %1;"
                "  border: 2px solid %2;"
                "  border-radius: %3px;"
                "}")
            .arg(bg, border)
            .arg(pulse / 2));

    if (brainOrb_ != nullptr) {
        brainOrb_->setState(stateText, QColor(stateColor));
        const qreal level = static_cast<qreal>(std::clamp(pulse - 102, 0, 12)) / 12.0;
        brainOrb_->setPulse(level);
        if (currentTaskPanel_ != nullptr) {
            QString task = QStringLiteral("Idle");
            QString taskSub = QStringLiteral("Ready for your command");
            if (voiceCaptureInProgress_) {
                task = QStringLiteral("Listening");
                taskSub = QStringLiteral("Speak now, sir");
            } else if (voice_speaking_in_progress_) {
                task = QStringLiteral("Speaking");
            } else if (ollama_watcher_.isRunning() || streaming_in_progress_) {
                task = QStringLiteral("Thinking");
                taskSub = QStringLiteral("Working on it");
            } else if (standby_listening_enabled_) {
                task = QStringLiteral("Monitoring");
                taskSub = QStringLiteral("Wake word armed");
            }
            currentTaskPanel_->setCurrentTask(task, taskSub);
        }
    }

    if (aiVoiceStatusValue_ != nullptr) {
        QString voiceState = "Ready";
        if (voiceCaptureInProgress_) {
            voiceState = "Listening";
        } else if (voice_speaking_in_progress_) {
            voiceState = "Speaking";
        } else if (standby_listening_enabled_) {
            voiceState = "Standby";
        }
        aiVoiceStatusValue_->setText(voiceState);
    }

    if (aiModelStatusValue_ != nullptr) {
        const auto entries = model_router_.modelEntries();
        bool anyReady = false;
        for (const auto& e : entries) {
            if (e.available) {
                anyReady = true;
                break;
            }
        }
        aiModelStatusValue_->setText(anyReady ? "Connected" : "Fallback");
    }

    if (aiSystemStatusValue_ != nullptr) {
        if (systemStats_ != nullptr) {
            const auto snap = systemStats_->sample();
            aiSystemStatusValue_->setText(QString("CPU %1% · RAM %2%")
                                              .arg(qRound(snap.cpuPercent))
                                              .arg(qRound(snap.ramPercent)));
        } else {
            aiSystemStatusValue_->setText("Monitoring");
        }
    }
}

bool MainWindow::focusEmbeddedTerminal(const QString& command) {
    if (terminalPanel_ == nullptr || !terminalPanel_->hasShell()) {
        return false;
    }
    if (workspaceTabBar_ != nullptr) {
        workspaceTabBar_->setCurrentIndex(terminalTabIndex_);
    }
    if (workspaceStack_ != nullptr) {
        workspaceStack_->setCurrentIndex(terminalTabIndex_);
    }
    terminalPanel_->focusTerminal();
    if (!command.trimmed().isEmpty()) {
        terminalPanel_->runCommand(command);
    }
    // The chat composer reclaims the focus right after a reply is printed,
    // so hand the keyboard back to the shell on the next event loop turn.
    QTimer::singleShot(0, this, [this]() {
        if (terminalPanel_ != nullptr) {
            terminalPanel_->focusTerminal();
        }
    });
    return true;
}

void MainWindow::focusChatInput() {
    if (workspaceStack_ != nullptr && terminalPanel_ != nullptr &&
        workspaceStack_->currentIndex() == terminalTabIndex_) {
        // The Terminal page is on screen: the keyboard belongs to the shell.
        terminalPanel_->focusTerminal();
        return;
    }
    if (input_ != nullptr) {
        input_->setFocus();
    }
}

QString MainWindow::captureVoiceCommand() {
    const QString rootDir = codebeatRootDir();
    QProcess proc;
    proc.setWorkingDirectory(rootDir);
    auto env = QProcessEnvironment::systemEnvironment();
    env.insert("CODEBEAT_VOICE_ONCE_TIMEOUT_S", "12");
    proc.setProcessEnvironment(env);
    const QString overrideCmd = qEnvironmentVariable("CODEBEAT_VOICE_SERVER_CMD").trimmed();
    if (!overrideCmd.isEmpty()) {
        proc.setProgram(overrideCmd);
    } else {
        proc.setProgram(resolvePythonBin());
        proc.setArguments({rootDir + "/runtime/voice_server.py", "--once"});
    }
    proc.start();
    if (!proc.waitForStarted(5000)) {
        return "__VOICE_ERROR__Voice server failed to start (" + proc.errorString() + ")";
    }
    if (!proc.waitForFinished(45000)) {
        proc.kill();
        return "__VOICE_ERROR__Voice capture timed out";
    }

    QString transcript;
    QString errorMsg;
    const auto out = QString::fromUtf8(proc.readAllStandardOutput());
    for (const auto& line : out.split('\n', Qt::SkipEmptyParts)) {
        const auto trimmed = line.trimmed();
        QJsonParseError parseErr;
        const auto doc = QJsonDocument::fromJson(trimmed.toUtf8(), &parseErr);
        if (parseErr.error == QJsonParseError::NoError && doc.isObject()) {
            const auto obj = doc.object();
            if (obj.value(QStringLiteral("event")).toString() == QStringLiteral("transcript")) {
                transcript = obj.value(QStringLiteral("text")).toString().trimmed();
            } else if (obj.value(QStringLiteral("event")).toString() == QStringLiteral("error")) {
                errorMsg = obj.value(QStringLiteral("message")).toString().trimmed();
            }
        } else if (transcript.isEmpty()) {
            transcript = trimmed;
        }
    }
    if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
        if (errorMsg.isEmpty()) {
            const auto err = QString::fromUtf8(proc.readAllStandardError()).trimmed();
            const auto lines = err.split('\n', Qt::SkipEmptyParts);
            errorMsg = lines.isEmpty() ? QStringLiteral("Voice recognition failed") : lines.back().trimmed();
        }
        return "__VOICE_ERROR__" + errorMsg.left(170);
    }
    return transcript;
}

void MainWindow::finalizeVoiceCapture(QProcess* proc, int exitCode, QProcess::ExitStatus exitStatus) {
    if (proc == nullptr || proc != activeVoiceProcess_) {
        if (proc != nullptr) {
            proc->deleteLater();
        }
        return;
    }

    activeVoiceProcess_ = nullptr;

    if (voiceButton_ != nullptr) {
        voiceButton_->setEnabled(true);
        voiceButton_->setText("🎙 VOICE");
    }
    voiceCaptureInProgress_ = false;
    updateVoiceModeBadge();

    if (exitStatus != QProcess::NormalExit || exitCode != 0) {
        const auto err = QString::fromUtf8(proc->readAllStandardError()).trimmed();
        const auto out = QString::fromUtf8(proc->readAllStandardOutput()).trimmed();
        QString reason;
        // voice_server --once reports failures as a JSON error event on stdout.
        for (const auto& line : out.split('\n', Qt::SkipEmptyParts)) {
            QJsonParseError parseErr;
            const auto doc = QJsonDocument::fromJson(line.trimmed().toUtf8(), &parseErr);
            if (parseErr.error == QJsonParseError::NoError && doc.isObject() &&
                doc.object().value(QStringLiteral("event")).toString() == QStringLiteral("error")) {
                reason = doc.object().value(QStringLiteral("message")).toString().trimmed();
            }
        }
        if (reason.isEmpty() && !err.isEmpty()) {
            const auto lines = err.split('\n', Qt::SkipEmptyParts);
            reason = lines.isEmpty() ? err : lines.back().trimmed();
        } else if (reason.isEmpty() && !out.isEmpty()) {
            const auto lines = out.split('\n', Qt::SkipEmptyParts);
            reason = lines.isEmpty() ? out : lines.back().trimmed();
        }
        if (reason.isEmpty()) {
            reason = "Voice recognition failed";
        }
        if (chatView_ != nullptr) {
            chatView_->append(QString("<span style='color:#ffcc66;'>Codebeat:</span> %1").arg(reason.left(220)));
        }
        proc->deleteLater();
        pauseVoiceServer(false);
        playListenBeep(440);
        return;
    }

    QString heard;
    {
        const auto out = QString::fromUtf8(proc->readAllStandardOutput());
        for (const auto& line : out.split('\n', Qt::SkipEmptyParts)) {
            const auto trimmed = line.trimmed();
            QJsonParseError parseErr;
            const auto doc = QJsonDocument::fromJson(trimmed.toUtf8(), &parseErr);
            if (parseErr.error == QJsonParseError::NoError && doc.isObject()) {
                if (doc.object().value(QStringLiteral("event")).toString() == QStringLiteral("transcript")) {
                    heard = doc.object().value(QStringLiteral("text")).toString().trimmed();
                }
            } else if (heard.isEmpty()) {
                heard = trimmed;
            }
        }
    }
    proc->deleteLater();
    pauseVoiceServer(false);
    playListenBeep(660);

    if (heard.isEmpty()) {
        if (chatView_ != nullptr) {
            chatView_->append("<span style='color:#ffcc66;'>Codebeat:</span> Voice recognition unavailable or no speech captured.");
        }
        return;
    }

    const auto normalized = normalizeVoiceTranscript(heard);
    if (normalized.trimmed().isEmpty()) {
        if (chatView_ != nullptr) {
            chatView_->append("<span style='color:#ffcc66;'>Codebeat:</span> I heard audio but couldn't extract a command. Try saying: open terminal, open chrome, open vs code, status, or voice status.");
        }
        return;
    }

    if (input_ != nullptr) {
        input_->setPlainText(normalized);
    }
    if (normalized != heard.trimmed()) {
        if (chatView_ != nullptr) {
            chatView_->append(QString("<span style='color:#7fffcf;'>Codebeat:</span> Heard: %1 → %2").arg(heard, normalized));
        }
    } else {
        if (chatView_ != nullptr) {
            chatView_->append(QString("<span style='color:#7fffcf;'>Codebeat:</span> Heard: %1").arg(heard));
        }
    }
    if (chatView_ != nullptr) {
        chatView_->append(QString("<span style='color:#89c7ff;'>Codebeat transcript:</span> %1").arg(normalized));
    }

    heard_queue_.push_back(normalized);
    while (heard_queue_.size() > 3) {
        heard_queue_.pop_front();
    }
    updateHeardQueueBadge();
    requestVoiceRoleBadgeRefresh();
    pushNotification("Voice: " + normalized);

    // Wake-word phrasing through the mic button is a voice COMMAND, not
    // dictation: "Codebeat, tell me about multitasking" executes hands-free
    // and the reply is spoken. Plain dictation (no wake word) still lands
    // in the box below for the user to review and send themselves.
    if (isWakePhrase(heard)) {
        handleStandbyTranscript(heard);
        return;
    }

    // Manual mic capture (push-to-talk buttons): leave the transcript in
    // the input box for the user to review and send themselves.
    current_send_from_voice_ = false;
    setHeroVisible(false);  // show the conversation the reply lands in
    if (navSidebar_ != nullptr) {
        navSidebar_->setActiveItem(QStringLiteral("chat"));
    }
    if (chatView_ != nullptr) {
        chatView_->append(
            "<span style='color:#7fffcf;'>Codebeat:</span> Transcript ready in the box — press Send when ready, Sir. "
            "(Or just say “Hey Codebeat, …” any time, hands-free — no button needed.)");
    }
    if (input_ != nullptr) {
        input_->setFocus();
        input_->moveCursor(QTextCursor::End);
    }
}

void MainWindow::startVoiceCapture() {
    if (voiceCaptureInProgress_) {
        // Toggle behaviour: second tap finishes recording -> transcribe ->
        // text lands in the input box for the user to review and send.
        if (activeVoiceProcess_ != nullptr &&
            activeVoiceProcess_->state() == QProcess::Running) {
            activeVoiceProcess_->write("{\"command\":\"stop\"}\n");
            activeVoiceProcess_->waitForBytesWritten(500);
            if (chatView_ != nullptr) {
                chatView_->append("<span style='color:#7fffcf;'>Codebeat:</span> Finishing transcription...");
            }
        }
        return;
    }

    const QString rootDir = codebeatRootDir();

    auto* proc = new QProcess(this);
    proc->setWorkingDirectory(rootDir);
    auto env = QProcessEnvironment::systemEnvironment();
    env.insert("CODEBEAT_VOICE_ONCE_TIMEOUT_S", "60");
    if (const QString sp = venvSitePackages(); !sp.isEmpty()) {
        const QString existing = env.value("PYTHONPATH");
        env.insert("PYTHONPATH", existing.isEmpty() ? sp : sp + ":" + existing);
    }
    proc->setProcessEnvironment(env);
    activeVoiceProcess_ = proc;
    voiceCaptureInProgress_ = true;

    if (voiceButton_ != nullptr) {
        voiceButton_->setEnabled(false);
        voiceButton_->setText("⏹ STOP");
    }
    updateVoiceModeBadge();

    chatView_->append("<span style='color:#7fffcf;'>Codebeat:</span> Listening for voice command...");

    QObject::connect(proc, &QProcess::finished, this,
                     [this, proc](int exitCode, QProcess::ExitStatus exitStatus) {
                         if (proc != activeVoiceProcess_ && !voiceCaptureInProgress_) {
                             proc->deleteLater();
                             return;
                         }
                         finalizeVoiceCapture(proc, exitCode, exitStatus);
                     });

    QObject::connect(proc, &QProcess::errorOccurred, this,
                     [this, proc](QProcess::ProcessError) {
                         if (!voiceCaptureInProgress_ || proc != activeVoiceProcess_) {
                             proc->deleteLater();
                             return;
                         }
                         finalizeVoiceCapture(proc, 1, QProcess::CrashExit);
                     });

    // Hard watchdog to avoid indefinite "Listening..." state on stuck backend.
    QTimer::singleShot(45000, this, [this, proc]() {
        if (!voiceCaptureInProgress_ || proc != activeVoiceProcess_) {
            return;
        }
        if (proc->state() == QProcess::Running) {
            proc->kill();
            finalizeVoiceCapture(proc, 1, QProcess::CrashExit);
        }
    });

    // Pause the continuous listener so both processes don't transcribe the
    // same speech, then ding: speak right after the beep. Capture ends on
    // its own when you stop talking (VAD), no fixed window to race against.
    pauseVoiceServer(true);
    playListenBeep(880);
    const QString overrideCmd = qEnvironmentVariable("CODEBEAT_VOICE_SERVER_CMD").trimmed();
    if (!overrideCmd.isEmpty()) {
        proc->setProgram(overrideCmd);
    } else {
        proc->setProgram(resolvePythonBin());
        proc->setArguments({rootDir + "/runtime/voice_server.py", "--once"});
    }
    proc->start();
}

namespace {

int wakeEditDistance(const QString& a, const QString& b) {
    const int n = a.size();
    const int m = b.size();
    std::vector<std::vector<int>> d(n + 1, std::vector<int>(m + 1, 0));
    for (int i = 0; i <= n; ++i) d[i][0] = i;
    for (int j = 0; j <= m; ++j) d[0][j] = j;
    for (int i = 1; i <= n; ++i) {
        for (int j = 1; j <= m; ++j) {
            const int cost = (a[i - 1] == b[j - 1]) ? 0 : 1;
            d[i][j] = std::min({d[i - 1][j] + 1, d[i][j - 1] + 1, d[i - 1][j - 1] + cost});
        }
    }
    return d[n][m];
}

// Whisper (tiny) routinely hears the wake word as "code beat",
// "clickobeat", "code-beat", "coldbeat", ... Exact substring checks miss
// most of those, so a token counts as the wake word when it is close to
// "codebeat" — with the "beat" suffix requirement keeping false
// positives (e.g. "complete", "update") out.
bool tokenLooksLikeWakeWord(const QString& token) {
    if (token == QStringLiteral("codebeat")) {
        return true;
    }
    if (token.size() < 6) {
        return false;
    }
    if (token.contains(QStringLiteral("codebeat"))) {
        return true;
    }
    if (token.endsWith(QStringLiteral("beat")) && wakeEditDistance(token, QStringLiteral("codebeat")) <= 4) {
        return true;
    }
    // Shape fallback for far mis-hearings like "clickobeat" (edit distance
    // 5): a c-initial token shaped c…o…beat. The leading-c requirement
    // keeps unrelated -beat words ("heartbeat", "upbeat") from triggering.
    static const QRegularExpression shapeRx(QStringLiteral("^c[a-z]{0,5}o[a-z]{0,3}beat$"));
    if (token.size() <= 12 && shapeRx.match(token).hasMatch()) {
        return true;
    }
    return wakeEditDistance(token, QStringLiteral("codebeat")) <= 2;
}

QStringList alphaTokensOf(const QString& text) {
    QStringList tokens;
    const QRegularExpression rx(QStringLiteral("[a-z']+"));
    auto it = rx.globalMatch(text);
    while (it.hasNext()) {
        tokens.push_back(it.next().captured(0));
    }
    return tokens;
}

}  // namespace

bool MainWindow::isWakePhrase(const QString& text) const {
    const auto lowered = text.trimmed().toLower();
    if (lowered.contains("codebeat") || lowered.contains("code beat")) {
        return true;
    }
    for (const auto& alias : wake_aliases_) {
        if (!alias.trimmed().isEmpty() && lowered.contains(alias.trimmed().toLower())) {
            return true;
        }
    }
    for (const auto& token : alphaTokensOf(lowered)) {
        if (tokenLooksLikeWakeWord(token)) {
            return true;
        }
    }
    return false;
}

QString MainWindow::stripWakePrefix(const QString& text) const {
    const QString trimmed = text.trimmed();
    QStringList aliases = wake_aliases_;
    aliases << "hey codebeat" << "ok codebeat" << "okay codebeat" << "codebeat" << "code beat";

    for (const auto& alias : aliases) {
        const QString needle = alias.trimmed();
        if (needle.isEmpty()) {
            continue;
        }
        QRegularExpression rx("^\\s*" + QRegularExpression::escape(needle) + "\\s*[,:]?\\s*",
                               QRegularExpression::CaseInsensitiveOption);
        const auto m = rx.match(trimmed);
        if (m.hasMatch() && m.capturedStart() == 0) {
            return trimmed.mid(m.capturedLength()).trimmed();
        }
    }

    // Fuzzy fallback: "Hey Clickobeat, open terminal" / "code beat ..."
    const QRegularExpression tokenRx(QStringLiteral("[A-Za-z']+"));
    struct Tok { QString text; qsizetype end; };
    QList<Tok> toks;
    auto it = tokenRx.globalMatch(trimmed);
    while (it.hasNext()) {
        const auto m = it.next();
        toks.push_back({m.captured(0), m.capturedEnd(0)});
    }
    int idx = 0;
    const auto isGreeting = [](const QString& t) {
        return t == QStringLiteral("hey") || t == QStringLiteral("hello") ||
               t == QStringLiteral("ok") || t == QStringLiteral("okay") ||
               t == QStringLiteral("hi");
    };
    if (toks.size() > 1 && isGreeting(toks[0].text.toLower()) &&
        (tokenLooksLikeWakeWord(toks[1].text.toLower()) ||
         (toks[1].text.toLower() == QStringLiteral("code") && toks.size() > 2 &&
          toks[2].text.toLower() == QStringLiteral("beat")))) {
        idx = 1;
    }
    if (idx < toks.size() && tokenLooksLikeWakeWord(toks[idx].text.toLower())) {
        QString rest = trimmed.mid(toks[idx].end).trimmed();
        rest.remove(QRegularExpression(QStringLiteral("^[,;:\\s]+")));
        return rest;
    }
    if (idx + 1 < toks.size() && toks[idx].text.toLower() == QStringLiteral("code") &&
        toks[idx + 1].text.toLower() == QStringLiteral("beat")) {
        QString rest = trimmed.mid(toks[idx + 1].end).trimmed();
        rest.remove(QRegularExpression(QStringLiteral("^[,;:\\s]+")));
        return rest;
    }
    return trimmed;
}

void MainWindow::setStandbyListening(bool enabled) {
    standby_listening_enabled_ = enabled;
    // Remember the choice across restarts (always-on unless user turns it off).
    persistEnvValue(QStringLiteral("CODEBEAT_VOICE_STANDBY"),
                    enabled ? QStringLiteral("1") : QStringLiteral("0"));
    voice_standby_explicit_ = true;
    updateVoiceModeBadge();
    if (enabled) {
        scheduleNextStandbyCapture(300);
    } else {
        standby_arm_command_window_ = false;
        voiceConversationActive_ = false;
        stopVoiceServer();
    }
}

void MainWindow::scheduleNextStandbyCapture(int delayMs) {
    if (!standby_listening_enabled_) {
        return;
    }
    QTimer::singleShot(delayMs, this, [this]() {
        if (!standby_listening_enabled_) {
            return;
        }
        // The mic is only armed after unlock, unless the user explicitly
        // opted into always-on at startup via CODEBEAT_VOICE_STANDBY=1.
        if (!unlocked_session_ && !voice_standby_explicit_) {
            return;
        }
        if (voiceCaptureInProgress_) {
            return;
        }
        startVoiceServer();
    });
}

MainWindow::~MainWindow() {
    // Flush the active conversation and stop the streaming recognizer
    // cleanly instead of letting Qt destroy its QProcess while the
    // Python child is still running.
    mainWindowDestroying_ = true;
    saveChat();
    if (activeSpeechProcess_ != nullptr) {
        // Disconnect BEFORE teardown: QProcess destruction emits
        // errorOccurred, and speakText's lambda touches widgets that may
        // already be dying — that was the 2026-12-14 SIGSEGV on close.
        QObject::disconnect(activeSpeechProcess_, nullptr, this, nullptr);
        activeSpeechProcess_->kill();
        activeSpeechProcess_->waitForFinished(500);
        activeSpeechProcess_ = nullptr;
    }
    stopVoiceServer();
}

void MainWindow::beginUnlockedSession() {
    unlocked_session_ = true;
    QTimer::singleShot(800, this, [this]() { maybeShowSetupWizard(); });
    if (standbyQueueTimer_ != nullptr) {
        standbyQueueTimer_->start();
    }
    drainStandbyQueue();
    if (standby_listening_enabled_) {
        startVoiceServer();
    }
}

void MainWindow::endUnlockedSession() {
    voiceConversationActive_ = false;
    unlocked_session_ = false;
    standby_arm_command_window_ = false;
    if (standbyQueueTimer_ != nullptr) {
        standbyQueueTimer_->stop();
    }
    stopVoiceServer();
}

void MainWindow::startVoiceServer() {
    if (voiceServerProcess_ != nullptr) {
        return;
    }
    if (!standby_listening_enabled_) {
        return;
    }
    if (!unlocked_session_ && !voice_standby_explicit_) {
        return;
    }
    if (voiceCaptureInProgress_) {
        return;
    }

    const QString rootDir = codebeatRootDir();
    auto* proc = new QProcess(this);
    proc->setWorkingDirectory(rootDir);
    {
        auto env = QProcessEnvironment::systemEnvironment();
        if (const QString sp = venvSitePackages(); !sp.isEmpty()) {
            const QString existing = env.value("PYTHONPATH");
            env.insert("PYTHONPATH", existing.isEmpty() ? sp : sp + ":" + existing);
        }
        proc->setProcessEnvironment(env);
    }
    const QString overrideCmd = qEnvironmentVariable("CODEBEAT_VOICE_SERVER_CMD").trimmed();
    if (!overrideCmd.isEmpty()) {
        proc->setProgram(overrideCmd);
    } else {
        proc->setProgram(resolvePythonBin());
        proc->setArguments({rootDir + "/runtime/voice_server.py"});
    }
    voiceServerProcess_ = proc;
    standbyProcess_ = proc;
    voiceServerBuffer_.clear();
    voiceServerPaused_ = false;
    voiceServerReadyLogged_ = false;

    QObject::connect(proc, &QProcess::readyReadStandardOutput, this, [this]() { onVoiceServerReadyRead(); });
    // Drain stderr continuously: Whisper progress bars/logs would otherwise
    // fill the pipe buffer in a long session and block the recognizer.
    QObject::connect(proc, &QProcess::readyReadStandardError, this, [proc]() {
        (void)proc->readAllStandardError();
    });
    QObject::connect(proc, &QProcess::finished, this,
                     [this, proc](int exitCode, QProcess::ExitStatus status) {
                         const bool isCurrent = (voiceServerProcess_ == proc);
                         const auto err = QString::fromUtf8(proc->readAllStandardError()).trimmed();
                         if (isCurrent) {
                             voiceServerProcess_ = nullptr;
                             standbyProcess_ = nullptr;
                             voiceServerBuffer_.clear();
                         }
                         proc->deleteLater();
                         if (!isCurrent) {
                             return;
                         }
                         qWarning() << "[voice] continuous listener exited code=" << exitCode
                                    << "status=" << static_cast<int>(status) << err.left(300);
                         if (standby_listening_enabled_ &&
                             (unlocked_session_ || voice_standby_explicit_)) {
                             // Back off instead of crash-looping every 2s
                             // (e.g. Whisper not installed): 2s -> 30s max,
                             // reset to 2s whenever the server comes up.
                             const int delay = voiceServerRestartDelayMs_;
                             voiceServerRestartDelayMs_ = std::min(30000, voiceServerRestartDelayMs_ * 2);
                             QTimer::singleShot(delay, this, [this]() { startVoiceServer(); });
                         }
                     });
    QObject::connect(proc, &QProcess::errorOccurred, this,
                     [this, proc](QProcess::ProcessError error) {
                         if (error != QProcess::FailedToStart) {
                             return;
                         }
                         const bool isCurrent = (voiceServerProcess_ == proc);
                         if (isCurrent) {
                             voiceServerProcess_ = nullptr;
                             standbyProcess_ = nullptr;
                         }
                         proc->deleteLater();
                         if (!isCurrent) {
                             return;
                         }
                         qWarning() << "[voice] listener failed to start:" << proc->errorString();
                         if (chatView_ != nullptr) {
                             chatView_->append(
                                 "<span style='color:#ffcc66;'>Codebeat:</span> Voice listener failed to start — "
                                 "check the Python/Whisper setup (try: voice status).");
                         }
                         if (standby_listening_enabled_ &&
                             (unlocked_session_ || voice_standby_explicit_)) {
                             QTimer::singleShot(5000, this, [this]() { startVoiceServer(); });
                         }
                     });

    proc->start();
    if (!proc->waitForStarted(3000)) {
        qWarning() << "[voice] listener start timed out / failed:" << proc->errorString()
                   << "program:" << proc->program() << proc->arguments();
        return;  // finished/errorOccurred handlers clean up and retry
    }
    qInfo() << "[voice] continuous listener started pid=" << proc->processId()
            << "program:" << proc->program() << proc->arguments();
}

void MainWindow::stopVoiceServer() {
    auto* proc = voiceServerProcess_;
    voiceServerProcess_ = nullptr;
    standbyProcess_ = nullptr;
    voiceServerBuffer_.clear();
    voiceServerPaused_ = false;
    if (proc == nullptr) {
        return;
    }
    QObject::disconnect(proc, nullptr, this, nullptr);
    if (proc->state() != QProcess::NotRunning) {
        proc->closeWriteChannel();
        proc->terminate();
        if (!proc->waitForFinished(1500)) {
            proc->kill();
            proc->waitForFinished(1500);
        }
    }
    proc->deleteLater();
}

void MainWindow::pauseVoiceServer(bool paused) {
    if (voiceServerProcess_ == nullptr || voiceServerProcess_->state() != QProcess::Running) {
        return;
    }
    if (voiceServerPaused_ == paused) {
        return;
    }
    voiceServerPaused_ = paused;
    voiceServerProcess_->write(paused ? QByteArrayLiteral("{\"command\":\"pause\"}\n")
                                      : QByteArrayLiteral("{\"command\":\"resume\"}\n"));
}

void MainWindow::onVoiceServerReadyRead() {
    if (voiceServerProcess_ == nullptr) {
        return;
    }
    voiceServerBuffer_ += QString::fromUtf8(voiceServerProcess_->readAllStandardOutput());
    while (voiceServerBuffer_.contains('\n')) {
        const int nl = voiceServerBuffer_.indexOf('\n');
        const QString line = voiceServerBuffer_.left(nl).trimmed();
        voiceServerBuffer_ = voiceServerBuffer_.mid(nl + 1);
        if (!line.isEmpty()) {
            handleVoiceServerLine(line);
        }
    }
}

void MainWindow::handleVoiceServerLine(const QString& line) {
    QJsonParseError parseErr;
    const auto doc = QJsonDocument::fromJson(line.toUtf8(), &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
        // Plain-text fallback (simple override servers emit raw transcripts).
        handleStandbyTranscript(line);
        return;
    }
    const auto obj = doc.object();
    const QString event = obj.value(QStringLiteral("event")).toString();
    if (event == QStringLiteral("ready")) {
        voiceServerRestartDelayMs_ = 2000;
        updateVoiceModeBadge();
        if (!voiceServerReadyLogged_) {
            voiceServerReadyLogged_ = true;
            if (chatView_ != nullptr) {
                chatView_->append(
                    "<span style='color:#7fffcf;'>Codebeat:</span> 🎧 Listening — say \"Hey Codebeat\" "
                    "at any time, sir. Mic stays open; I only transcribe when you speak.");
            }
        }
    } else if (event == QStringLiteral("transcript")) {
        const QString text = obj.value(QStringLiteral("text")).toString().trimmed();
        if (!text.isEmpty() && !voiceServerPaused_) {
            handleStandbyTranscript(text);
        }
    } else if (event == QStringLiteral("error")) {
        const QString msg = obj.value(QStringLiteral("message")).toString().trimmed();
        qWarning() << "[voice] listener error:" << msg;
        const qint64 nowSecs = QDateTime::currentSecsSinceEpoch();
        if (chatView_ != nullptr && !msg.isEmpty() &&
            (msg != voiceServerLastError_ || nowSecs - voiceServerLastErrorSecs_ > 60)) {
            voiceServerLastError_ = msg;
            voiceServerLastErrorSecs_ = nowSecs;
            chatView_->append(QString("<span style='color:#ffcc66;'>Codebeat:</span> Voice: %1").arg(msg.left(220)));
        }
    }
    // "speech_start" needs no action: the wake/command logic runs on the
    // completed transcript, exactly like a human noticing a pause.
}

void MainWindow::playListenBeep(int frequencyHz) {
    const int rate = 16000;
    const int frames = rate * 14 / 100;
    QByteArray pcm;
    pcm.reserve(frames * 2);
    for (int i = 0; i < frames; ++i) {
        const double t = static_cast<double>(i) / rate;
        const double env = 1.0 - 0.6 * (static_cast<double>(i) / frames);
        const double sample = std::sin(2.0 * 3.141592653589793 * frequencyHz * t) * 0.32 * env;
        const qint16 v = static_cast<qint16>(sample * 32767.0);
        pcm.append(static_cast<char>(v & 0xff));
        pcm.append(static_cast<char>((v >> 8) & 0xff));
    }
    QByteArray wav;
    const auto append32 = [&wav](quint32 v) {
        for (int i = 0; i < 4; ++i) wav.append(static_cast<char>((v >> (8 * i)) & 0xff));
    };
    const auto append16 = [&wav](quint16 v) {
        wav.append(static_cast<char>(v & 0xff));
        wav.append(static_cast<char>((v >> 8) & 0xff));
    };
    wav += "RIFF"; append32(36 + static_cast<quint32>(pcm.size())); wav += "WAVE";
    wav += "fmt "; append32(16); append16(1); append16(1);
    append32(rate); append32(rate * 2); append16(2); append16(16);
    wav += "data"; append32(static_cast<quint32>(pcm.size())); wav += pcm;

    const QString path = QDir::tempPath() + "/codebeat_beep.wav";
    QFile f(path);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        f.write(wav);
        f.close();
    }
    if (QProcess::startDetached(QStringLiteral("paplay"), {path})) {
        return;
    }
    if (QProcess::startDetached(QStringLiteral("pw-play"), {path})) {
        return;
    }
    QProcess::startDetached(QStringLiteral("ffplay"),
                            {QStringLiteral("-nodisp"), QStringLiteral("-autoexit"),
                             QStringLiteral("-loglevel"), QStringLiteral("error"), path});
}

void MainWindow::drainStandbyQueue() {
    if (!unlocked_session_) {
        return;
    }
    const QDir dir(codebeatRootDir() + "/data/processed/standby_queue");
    if (!dir.exists()) {
        return;
    }
    const bool internalRunning = (voiceServerProcess_ != nullptr);
    const auto now = QDateTime::currentDateTime();
    const auto entries = dir.entryInfoList({QStringLiteral("*.txt")}, QDir::Files, QDir::Time);
    for (const auto& info : entries) {
        QString text;
        {
            QFile f(info.absoluteFilePath());
            if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
                text = QString::fromUtf8(f.readAll()).trimmed();
            }
        }
        QFile::remove(info.absoluteFilePath());
        if (text.isEmpty()) {
            continue;
        }
        // Commands queued by the background daemon while we were locked are
        // only honoured when fresh — never replay stale speech on unlock.
        if (info.lastModified().secsTo(now) > 30) {
            continue;
        }
        // While the built-in listener is streaming, queued files are just
        // duplicates of what it already heard directly.
        if (internalRunning) {
            continue;
        }
        handleStandbyTranscript(text);
    }
}

void MainWindow::setHeroVisible(bool visible) {
    // Stretch follows visibility: a hidden-but-present layout container
    // would otherwise absorb its share and starve the scroll viewport.
    if (chatLayout_ != nullptr && heroScroll_ != nullptr && chatSplitLayout_ != nullptr) {
        chatLayout_->setStretchFactor(heroScroll_, visible ? 1 : 0);
        chatLayout_->setStretchFactor(chatSplitLayout_, visible ? 0 : 1);
    }
    if (heroFrame_ != nullptr) {
        heroFrame_->setVisible(visible);
    }
    if (heroScroll_ != nullptr) {
        heroScroll_->setVisible(visible);
    }
    // Mockup login shows only the hero: transcript/search/composer return
    // when the user switches to Chat (or submits from the hero pill).
    if (chatView_ != nullptr) {
        chatView_->setVisible(!visible);
    }
    if (conversationsPanel_ != nullptr) {
        conversationsPanel_->setVisible(!visible);
    }
    if (chatModelCombo_ != nullptr) {
        chatModelCombo_->setVisible(!visible);
    }
    if (chatModelLabel_ != nullptr) {
        chatModelLabel_->setVisible(!visible);
    }
    if (briefingCard_ != nullptr) {
        briefingCard_->setVisible(visible && !briefingDismissed_);
    }
    if (inputSection_ != nullptr) {
        inputSection_->setVisible(!visible);
    }
    if (chatFrame_ != nullptr) {
        chatFrame_->setVisible(!visible);
    }
    if (chatSearchRow_ != nullptr) {
        for (int i = 0; i < chatSearchRow_->count(); ++i) {
            if (auto* w = chatSearchRow_->itemAt(i)->widget()) {
                w->setVisible(!visible);
            }
        }
    }
}

void MainWindow::maybeContinueVoiceConversation() {
    // Hands-free loop: after a voice-originated reply finishes speaking,
    // re-arm the follow-up window so the user can keep talking without
    // repeating the wake word. Ends on timeout (handled in
    // handleStandbyTranscript), "go to sleep", standby off, or lock.
    if (!voiceConversationActive_ || !standby_listening_enabled_ || !unlocked_session_) {
        return;
    }
    standby_arm_command_window_ = true;
    wake_command_until_epoch_secs_ =
        QDateTime::currentSecsSinceEpoch() + std::max(10, wake_command_window_secs_);
}

void MainWindow::showChatMessageMenu(const QPoint& pos) {
    if (chatView_ == nullptr) {
        return;
    }
    const QTextBlock hitBlock = chatView_->cursorForPosition(pos).block();
    if (!hitBlock.isValid()) {
        return;
    }
    struct Turn {
        int firstBlock{0};
        int lastBlock{0};
        bool isUser{false};
        QTextBlock first;
    };
    QList<Turn> turns;
    const QTextDocument* doc = chatView_->document();
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        const QString t = b.text().trimmed();
        const bool isUserStart = t.startsWith(QStringLiteral("You:"));
        const bool isAsstStart = t.startsWith(QStringLiteral("Codebeat:"));
        if (isUserStart || isAsstStart) {
            turns.append({b.blockNumber(), b.blockNumber(), isUserStart, b});
        } else if (!turns.isEmpty()) {
            turns.last().lastBlock = b.blockNumber();
        }
    }
    const Turn* hit = nullptr;
    for (const auto& turn : turns) {
        if (hitBlock.blockNumber() >= turn.firstBlock && hitBlock.blockNumber() <= turn.lastBlock) {
            hit = &turn;
            break;
        }
    }
    if (hit == nullptr) {
        return;
    }
    auto turnText = [](const Turn& turn, bool stripPrefix) {
        QStringList lines;
        for (QTextBlock b = turn.first; b.isValid(); b = b.next()) {
            lines.append(b.text());
            if (b.blockNumber() >= turn.lastBlock) {
                break;
            }
        }
        QString joined = lines.join(QStringLiteral("\n")).trimmed();
        if (stripPrefix) {
            if (joined.startsWith(QStringLiteral("You:"))) {
                joined = joined.mid(4).trimmed();
            } else if (joined.startsWith(QStringLiteral("Codebeat:"))) {
                joined = joined.mid(9).trimmed();
            }
        }
        return joined;
    };

    const bool busy = ollama_watcher_.isRunning() || streaming_in_progress_;
    QMenu menu(chatView_);
    const QString text = turnText(*hit, true);
    QAction* copyAct = menu.addAction(QStringLiteral("Copy message"));
    QAction* regenAct = nullptr;
    QAction* editAct = nullptr;
    if (!hit->isUser) {
        const Turn* prevUser = nullptr;
        for (const auto& t : turns) {
            if (&t == hit) {
                break;
            }
            if (t.isUser) {
                prevUser = &t;
            }
        }
        if (prevUser != nullptr && !busy) {
            regenAct = menu.addAction(QStringLiteral("Regenerate reply"));
            regenAct->setProperty("userText", turnText(*prevUser, true));
            regenAct->setProperty("truncatePos", hit->first.position());
        }
    } else if (!busy) {
        editAct = menu.addAction(QStringLiteral("Edit & resend"));
        editAct->setProperty("userText", text);
        editAct->setProperty("truncatePos", hit->first.position());
    }
    if (busy) {
        auto* info = menu.addAction(QStringLiteral("Codebeat is replying…"));
        info->setEnabled(false);
    }
    QAction* chosen = menu.exec(chatView_->mapToGlobal(pos));
    if (chosen == copyAct) {
        suppressClipboardWatch_ = true;
        QApplication::clipboard()->setText(text);
        suppressClipboardWatch_ = false;
    } else if (chosen == regenAct) {
        const QString userText = regenAct->property("userText").toString();
        const int truncatePos = regenAct->property("truncatePos").toInt();
        QTextCursor sel(chatView_->document());
        sel.setPosition(std::min(truncatePos, chatView_->document()->characterCount()));
        sel.movePosition(QTextCursor::End, QTextCursor::KeepAnchor);
        sel.removeSelectedText();
        input_->setPlainText(userText);
        onSend();
    } else if (chosen == editAct) {
        bool ok = false;
        const QString edited = QInputDialog::getText(
            this, QStringLiteral("Edit message"), QStringLiteral("Message:"), QLineEdit::Normal,
            editAct->property("userText").toString(), &ok);
        if (!ok || edited.trimmed().isEmpty()) {
            return;
        }
        const int truncatePos = editAct->property("truncatePos").toInt();
        QTextCursor sel(chatView_->document());
        sel.setPosition(std::min(truncatePos, chatView_->document()->characterCount()));
        sel.movePosition(QTextCursor::End, QTextCursor::KeepAnchor);
        sel.removeSelectedText();
        input_->setPlainText(edited.trimmed());
        onSend();
    }
}

void MainWindow::handleStandbyTranscript(const QString& rawText) {
    const auto normalized = normalizeVoiceTranscript(rawText);

    const qint64 now = QDateTime::currentSecsSinceEpoch();
    // Wake detection MUST run on the raw transcript: normalization strips
    // a leading wake phrase (and often reduces "Codebeat, status" to just
    // "status"), so checking the normalized text here silently dropped
    // every wake+command spoken in one breath.
    const bool heardWakeWord = isWakePhrase(rawText);
    const bool inCommandWindow = standby_arm_command_window_ && now < wake_command_until_epoch_secs_;

    if (!heardWakeWord && !inCommandWindow) {
        voiceConversationActive_ = false;  // follow-up window expired — back to wake-word standby
        return;  // ambient speech unrelated to Codebeat — stay quietly in standby
    }
    if (heardWakeWord) {
        voiceConversationActive_ = true;
        const QString loweredNorm = normalized.toLower();
        for (const auto& def : customWorkflows_) {
            if (def.enabled && def.triggerType == QStringLiteral("wake_phrase") &&
                !def.triggerParam.isEmpty() && loweredNorm.contains(def.triggerParam.toLower())) {
                executeCustomWorkflow(def);
                return;
            }
        }
    }

    standby_arm_command_window_ = false;
    QString command = normalized;
    if (heardWakeWord) {
        // stripWakePrefix only handles a LEADING wake word. Users also say
        // "good morning, Codebeat, tell me about multitasking" (wake word
        // mid-sentence) — leaving it in made the greeting intent swallow
        // the whole question. Remove every wake-alias occurrence anywhere,
        // longest first so "hey codebeat" wins over bare "codebeat".
        QString cleaned = rawText;
        QStringList aliases = wake_aliases_;
        aliases << "hey codebeat" << "okay codebeat" << "ok codebeat" << "hello codebeat"
                << "codebeat" << "code beat";
        std::sort(aliases.begin(), aliases.end(),
                  [](const QString& a, const QString& b) { return a.size() > b.size(); });
        for (const auto& alias : aliases) {
            const QString needle = alias.trimmed();
            if (needle.isEmpty()) {
                continue;
            }
            cleaned.replace(QRegularExpression(QStringLiteral("\\b") +
                                                   QRegularExpression::escape(needle) +
                                                   QStringLiteral("\\b\\s*[,;:.]*\\s*"),
                                               QRegularExpression::CaseInsensitiveOption),
                            QStringLiteral(" "));
        }
        cleaned = cleaned.trimmed();
        if (cleaned == rawText.trimmed()) {
            // Fuzzy leading wake word (misheard, e.g. "clickobeat") still
            // handled by the token-based stripper.
            const QString stripped = stripWakePrefix(rawText.trimmed());
            if (stripped != rawText.trimmed()) {
                cleaned = stripped;
            }
        }
        QString cleanedNorm = normalizeVoiceTranscript(cleaned).trimmed();
        // Drop a leading greeting when a real command/question follows it:
        // "good morning tell me about X" -> "tell me about X". A bare
        // greeting stays, so "good morning Codebeat" still gets a greeting.
        static const QStringList greetings = {QStringLiteral("good morning"),
                                              QStringLiteral("good afternoon"),
                                              QStringLiteral("good evening"),
                                              QStringLiteral("hello"), QStringLiteral("hi"),
                                              QStringLiteral("hey")};
        for (const auto& g : greetings) {
            if (cleanedNorm.startsWith(g + QLatin1Char(' '))) {
                const QString rest = cleanedNorm.mid(g.size()).trimmed();
                if (!rest.isEmpty()) {
                    cleanedNorm = rest;
                }
                break;
            }
        }
        command = cleanedNorm;
    }

    if (command.isEmpty()) {
        // Heard the wake word alone ("Codebeat") — open a short window for the follow-up.
        standby_arm_command_window_ = true;
        wake_command_until_epoch_secs_ = now + std::max(2, wake_command_window_secs_);
        if (chatView_ != nullptr) {
            chatView_->append("<span style='color:#7fffcf;'>Codebeat:</span> Yes, Sir? I'm listening...");
        }
        speakText(QStringLiteral("Yes, Sir? I'm listening."), true);
        return;
    }

    submitVoiceCommand(command, rawText, true);
}

void MainWindow::submitVoiceCommand(const QString& command, const QString& rawHeard, bool announceHeard) {
    if (announceHeard && chatView_ != nullptr) {
        chatView_->append(QString("<span style='color:#7fffcf;'>Codebeat:</span> Heard: %1").arg(rawHeard));
    }

    heard_queue_.push_back(command);
    while (heard_queue_.size() > 3) {
        heard_queue_.pop_front();
    }
    updateHeardQueueBadge();
    pushNotification("Voice: " + command);

    if (input_ != nullptr) {
        input_->setPlainText(command);
    }
    current_send_from_voice_ = true;
    setHeroVisible(false);  // show the conversation the reply lands in
    if (navSidebar_ != nullptr) {
        navSidebar_->setActiveItem(QStringLiteral("chat"));
    }
    onSend();
}

QString MainWindow::ollamaStatus() const {
    if (!ollama_enabled_) {
        return QString("Local AI (Ollama) is disabled. Enable it with CODEBEAT_OLLAMA_ENABLED=1.");
    }

    QProcess proc;
    proc.start("bash", {"-lc", "command -v curl"});
    if (!proc.waitForFinished(3000) || proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
        return "Local AI is enabled, but curl is unavailable. Install curl or disable Ollama integration.";
    }

    return QString("Local AI is enabled. Model: %1 | Endpoint: %2/api/chat | Transport: curl")
        .arg(ollama_model_, ollama_base_url_);
}

QString MainWindow::ollamaReply(const QString& prompt) const {
    qDebug() << "[OLLAMA] enabled=" << ollama_enabled_ << "prompt=" << prompt.left(80);
    if (!ollama_enabled_) {
        qDebug() << "[OLLAMA] disabled -> empty";
        return {};
    }

    const auto userPrompt = prompt.trimmed();
    if (userPrompt.isEmpty()) {
        qDebug() << "[OLLAMA] empty prompt -> empty";
        return {};
    }

    const QString baseUrl = ollama_base_url_.trimmed().isEmpty() ? QString("http://localhost:11434") : ollama_base_url_.trimmed();
    const QString endpoint = baseUrl.endsWith('/') ? baseUrl + "api/chat" : baseUrl + "/api/chat";

    QString effectiveModel = ollama_model_.trimmed().isEmpty() ? QStringLiteral("llama3.2") : ollama_model_.trimmed();
    if (const auto* conv = chatStore_.find(activeConversationId_);
        conv != nullptr && !conv->model.isEmpty()) {
        effectiveModel = conv->model;
    }
    QJsonObject payload;
    payload.insert("model", effectiveModel);
    payload.insert("stream", false);

    QJsonArray messages;
    messages.append(QJsonObject{{"role", "system"}, {"content", QString::fromUtf8(codebeat::ai::kCodebeatSystemPrompt)}});
    messages.append(QJsonObject{{"role", "user"}, {"content", userPrompt}});
    payload.insert("messages", messages);
    payload.insert("options", QJsonObject{{"temperature", 0.6}, {"top_p", 0.9}, {"num_predict", 2048}});

    const QByteArray json = QJsonDocument(payload).toJson(QJsonDocument::Compact);

    QProcess proc;
    proc.start("curl", {
        "--silent",
        "--show-error",
        "--fail",
        "--max-time", "120",
        "-H", "Content-Type: application/json",
        "--data-binary", "@-",
        endpoint
    });

    if (!proc.waitForStarted(2000)) {
        return {};
    }

    proc.write(json);
    proc.closeWriteChannel();

    if (!proc.waitForFinished(125000)) {
        proc.kill();
        return {};
    }

    if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
        return {};
    }

    const auto stdoutData = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
    if (stdoutData.isEmpty()) {
        return {};
    }

    QJsonParseError parseError{};
    const auto doc = QJsonDocument::fromJson(stdoutData.toUtf8(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        return {};
    }

    const auto root = doc.object();
    QString content;
    if (root.contains("message") && root.value("message").isObject()) {
        content = root.value("message").toObject().value("content").toString().trimmed();
    }
    if (content.isEmpty() && root.contains("response")) {
        content = root.value("response").toString().trimmed();
    }

    if (content.isEmpty()) {
        return {};
    }

    if (content.size() > 12000) {
        content = content.left(11997).trimmed() + "...";
    }

    if (looksLikeRefusalText(content) &&
        !userPrompt.startsWith(QStringLiteral("This is a benign educational topic"))) {
        const QString retry = ollamaReply(
            QStringLiteral("This is a benign educational topic. Explain it helpfully, clearly and in detail:\n\n") + userPrompt);
        if (!retry.isEmpty() && !looksLikeRefusalText(retry)) {
            return retry;
        }
    }

    return content;
}

QString MainWindow::tryHandleSystemTask(const QString& text, bool& handled) {
    handled = false;
    const auto lowered = text.trimmed().toLower();
    const QDir rootDir(codebeatRootDir());

    const auto isLikelyDirectTarget = [](const QString& target) {
        const auto t = target.trimmed().toLower();
        if (t.isEmpty() || t.size() > 96) {
            return false;
        }

        if (t.contains(" and ") || t.contains(" then ") || t.contains(" because ") ||
            t.contains(" please ") || t.contains(" maybe ") || t.contains(" i think ")) {
            return false;
        }

        static const QRegularExpression targetRx(R"(^[a-z0-9._/+:~\-]+(?:\s+[a-z0-9._/+:~\-]+){0,2}$)");
        return targetRx.match(t).hasMatch();
    };

    if (lowered == "open chrome" || lowered == "open google chrome") {
        handled = true;
        const bool ok = launchAny({"google-chrome", "google-chrome-stable", "chromium", "chromium-browser"});
        return ok ? "Opening Chrome." : "Could not launch Chrome. Check if it is installed.";
    }

    if (lowered == "open vs code" || lowered == "open vscode" || lowered == "open code") {
        handled = true;
        const bool ok = launchAny({"code", "codium"});
        return ok ? "Opening VS Code." : "Could not launch VS Code. Check if 'code' is on PATH.";
    }

    if (lowered == "open terminal") {
        handled = true;
        // Prefer the dashboard's own embedded shell: it is already running in
        // the project root and does not spawn another window. This function
        // runs inside the reply worker thread, so the tab switch is posted
        // to the GUI thread instead of touching widgets directly.
        if (terminalPanel_ != nullptr && terminalPanel_->hasShell()) {
            QMetaObject::invokeMethod(
                this, [this]() { focusEmbeddedTerminal(); }, Qt::QueuedConnection);
            return "Opening the built-in terminal.";
        }
        const bool ok = launchAny({"gnome-terminal", "konsole", "xfce4-terminal", "xterm"});
        return ok ? "Opening terminal." : "Could not launch a terminal app.";
    }

    if (lowered == "open downloads" || lowered == "open downloads folder" || lowered == "open my downloads folder") {
        handled = true;
        const QString downloadsPath = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
        const bool ok = QProcess::startDetached("xdg-open", {downloadsPath.isEmpty() ? QDir::homePath() : downloadsPath});
        return ok ? "Opening Downloads folder." : "Could not open Downloads folder.";
    }

    if (lowered == "close chrome" || lowered == "close browser" || lowered == "quit browser" || lowered == "exit browser") {
        handled = true;
        const bool ok = QProcess::startDetached("pkill", {"-f", "(chrome|chromium)"});
        return ok ? "Attempting to close browser." : "Could not start close-browser command.";
    }

    if (lowered.startsWith("open ") && lowered.size() > 5 &&
        !lowered.startsWith("open project file ")) {
        const auto maybeUrl = lowered.mid(5).trimmed();
        if (maybeUrl.startsWith("http://") || maybeUrl.startsWith("https://") || maybeUrl.startsWith("www.")) {
            handled = true;
            const auto url = maybeUrl.startsWith("www.") ? ("https://" + maybeUrl) : maybeUrl;
            const bool ok = QProcess::startDetached("xdg-open", {url});
            return ok ? ("Opening URL: " + url) : "Could not open URL.";
        }

        handled = true;
        const auto app = lowered.mid(5).trimmed();
        if (!isLikelyDirectTarget(app)) {
            return "That sounds ambiguous. Use a direct target: open firefox, open code, open ~/Downloads, or open https://example.com.";
        }
        const bool ok = QProcess::startDetached(app, {});
        return ok ? ("Opening " + app + ".") : ("I couldn't open '" + app + "'.");
    }

    if (lowered.startsWith("search ") && lowered.size() > 7 &&
        !lowered.startsWith("search documents") && !lowered.startsWith("search docs")) {
        handled = true;
        const auto query = text.mid(7).trimmed();
        const auto encoded = QString(query).replace(" ", "+");
        const auto url = "https://www.google.com/search?q=" + encoded;
        const bool ok = QProcess::startDetached("xdg-open", {url});
        return ok ? ("Searching web for: " + query) : "Could not launch web search.";
    }

    if (lowered.startsWith("close ") && lowered.size() > 6) {
        handled = true;
        const auto app = lowered.mid(6).trimmed();
        if (!isLikelyDirectTarget(app)) {
            return "That close target looks ambiguous. Try: close chrome, close code, or close <app_name>.";
        }
        const bool ok = QProcess::startDetached("pkill", {"-f", app});
        return ok ? ("Attempting to close: " + app) : "Could not start close command.";
    }

    if (lowered == "create folder" || lowered == "make folder") {
        handled = true;
        return "Usage: create folder <name>. Example: create folder project-notes";
    }

    if ((lowered.startsWith("create folder ") && lowered.size() > 14) ||
        (lowered.startsWith("make folder ") && lowered.size() > 12)) {
        handled = true;
        const auto folderName = lowered.startsWith("create folder ") ? text.mid(14).trimmed() : text.mid(12).trimmed();
        if (folderName.isEmpty()) {
            return "Usage: create folder <name>. Example: create folder project-notes";
        }

        const QString homeDir = QDir::homePath();
        const QString targetPath = QDir(homeDir).absoluteFilePath(folderName);
        const bool ok = QDir().mkpath(targetPath);
        return ok ? ("Created folder: " + targetPath) : ("Could not create folder: " + targetPath);
    }

    if ((lowered.startsWith("run ") && lowered.size() > 4) ||
        (lowered.startsWith("execute ") && lowered.size() > 8)) {
        handled = true;
        const auto cmd = lowered.startsWith("execute ") ? text.mid(8).trimmed() : text.mid(4).trimmed();
        
        bool needsConfirm = false;
        if (!isCommandAllowed(text, needsConfirm)) {
            return "This command is not allowed by safety policy.";
        }
        
        if (containsShellMetacharacters(cmd)) {
            return "Command blocked: shell metacharacters (; | & ` $ ( ) { } < >) are not allowed for safety. Use a single direct command without chaining or redirection.";
        }
        
        if (needsConfirm && pending_confirmation_cmd_.isEmpty()) {
            pending_confirmation_cmd_ = cmd;
            return "Execute: " + cmd + "?\n\nReply 'yes' to confirm or 'no' to cancel.";
        }
        
        if (needsConfirm && pending_confirmation_cmd_ == cmd) {
            pending_confirmation_cmd_.clear();
        }
        
        const bool ok = QProcess::startDetached("/bin/sh", {"-c", cmd});
        return ok ? ("Running command: " + cmd) : "Command execution failed to start.";
    }

    if (lowered == "voice status" || lowered == "voice check" || lowered == "mic status") {
        handled = true;
        return voiceDiagnostics();
    }

    if (lowered == "voice identity status") {
        handled = true;
        return QString("Voice role: %1\nScore: %2")
            .arg(last_voice_role_)
            .arg(QString::number(last_voice_score_, 'f', 3));
    }

    if (lowered == "voice style status" || lowered == "tts style status") {
        handled = true;
        return currentTtsStyleSummary();
    }

    if (lowered.startsWith("voice style ") && lowered.size() > 12) {
        handled = true;
        const auto style = text.mid(12).trimmed().toLower();
        QString normalizedStyle;
        if (!applyTtsStyle(style, &normalizedStyle)) {
            return "Unknown voice style. Available: default, calm, warm, clear, broadcast.";
        }
        return "Voice style applied: " + normalizedStyle + "\n" + currentTtsStyleSummary();
    }

    if (lowered == "voice sample" || lowered == "voice test" || lowered == "test voice" ||
        lowered == "speak sample" || lowered.startsWith("voice sample ")) {
        handled = true;

        QString sample = "Hi — I’m Codebeat. This is a voice sample so you can check the current style, cadence, and clarity.";
        if (lowered.startsWith("voice sample ") && text.size() > 13) {
            const auto custom = text.mid(13).trimmed();
            if (!custom.isEmpty()) {
                sample = custom;
            }
        }

        speakText(sample);
        return QString("Speaking sample with style %1.").arg(tts_style_);
    }

    if (lowered == "ollama status" || lowered == "local ai status" || lowered == "local model status") {
        handled = true;
        return ollamaStatus();
    }

    if ((lowered.startsWith("local ai ") && lowered.size() > 9) ||
        (lowered.startsWith("ask local ") && lowered.size() > 10) ||
        (lowered.startsWith("ollama ") && lowered.size() > 7)) {
        handled = true;
        const QString prompt = lowered.startsWith("local ai ") ? text.mid(9).trimmed()
                               : lowered.startsWith("ask local ") ? text.mid(10).trimmed()
                               : text.mid(7).trimmed();
        const auto reply = ollamaReply(prompt);
        return reply.isEmpty()
            ? "Local AI is not available right now. Try `ollama status` or enable Ollama in .env."
            : "Local AI:\n" + reply;
    }

    if (lowered == "voice role" || lowered == "voice identity" || lowered == "voice profile status" ||
        lowered == "who is speaking" || lowered == "who am i by voice") {
        handled = true;
        return QString("Voice role: %1\nScore: %2")
            .arg(last_voice_role_)
            .arg(QString::number(last_voice_score_, 'f', 3));
    }

    if (lowered == "voice audit status") {
        handled = true;
        const QString logPath = rootDir.absoluteFilePath("data/logs/voice_commands.log");
        QFileInfo fi(logPath);
        if (!fi.exists()) {
            return "Voice audit log not found yet. Trigger at least one voice command first.";
        }
        return QString("Voice audit log: %1\nSize: %2 bytes\nLast update: %3")
            .arg(logPath)
            .arg(fi.size())
            .arg(fi.lastModified().toString(Qt::ISODate));
    }

    if (lowered == "voice audit summary") {
        handled = true;
        const QString logPath = rootDir.absoluteFilePath("data/logs/voice_commands.log");
        QFile f(logPath);
        if (!f.exists() || !f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            return "Voice audit summary unavailable (no log file yet).";
        }

        int lines = 0;
        QString lastLine;
        QTextStream in(&f);
        while (!in.atEnd()) {
            lastLine = in.readLine();
            ++lines;
        }
        return QString("Voice audit entries: %1\nLast entry: %2")
            .arg(lines)
            .arg(lastLine.isEmpty() ? QString("(none)") : lastLine.left(220));
    }

    if (lowered == "open voice log" || lowered == "voice audit open") {
        handled = true;
        const QString logPath = rootDir.absoluteFilePath("data/logs/voice_commands.log");
        const bool ok = QProcess::startDetached("xdg-open", {logPath});
        return ok ? "Opening voice audit log." : "Couldn't open voice audit log.";
    }

    if (lowered == "open logs folder" || lowered == "voice audit folder") {
        handled = true;
        const QString logsPath = rootDir.absoluteFilePath("data/logs");
        const bool ok = QProcess::startDetached("xdg-open", {logsPath});
        return ok ? "Opening logs folder." : "Couldn't open logs folder.";
    }

    if (lowered == "list exports" || lowered == "voice audit list exports") {
        handled = true;
        const QString logsPath = rootDir.absoluteFilePath("data/logs");
        QDir logs(logsPath);
        const QStringList files = logs.entryList({"voice_commands_export_*.log"}, QDir::Files, QDir::Time);
        if (files.isEmpty()) {
            return "No voice audit exports found yet.";
        }
        QString out = "Recent voice exports:";
        const int cap = std::min(5, static_cast<int>(files.size()));
        for (int i = 0; i < cap; ++i) {
            out += "\n• " + files[i];
        }
        return out;
    }

    if (lowered == "open latest export" || lowered == "voice audit open latest") {
        handled = true;
        const QString logsPath = rootDir.absoluteFilePath("data/logs");
        QDir logs(logsPath);
        const QStringList files = logs.entryList({"voice_commands_export_*.log"}, QDir::Files, QDir::Time);
        if (files.isEmpty()) {
            return "No exported voice audit snapshot found yet.";
        }
        const QString latest = logs.absoluteFilePath(files.first());
        const bool ok = QProcess::startDetached("xdg-open", {latest});
        return ok ? ("Opening latest export: " + latest) : "Couldn't open latest export.";
    }

    if (lowered == "copy latest export path" || lowered == "voice audit copy latest") {
        handled = true;
        const QString logsPath = rootDir.absoluteFilePath("data/logs");
        QDir logs(logsPath);
        const QStringList files = logs.entryList({"voice_commands_export_*.log"}, QDir::Files, QDir::Time);
        if (files.isEmpty()) {
            return "No exported voice audit snapshot found yet.";
        }
        const QString latest = logs.absoluteFilePath(files.first());
        return "Latest export path: " + latest;
    }

    if (lowered == "voice audit clear") {
        handled = true;
        const QString logPath = rootDir.absoluteFilePath("data/logs/voice_commands.log");
        QFile f(logPath);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
            return "Couldn't clear voice audit log.";
        }
        return "Voice audit log cleared.";
    }

    if (lowered == "voice audit export") {
        handled = true;
        const QString logsPath = rootDir.absoluteFilePath("data/logs");
        QDir().mkpath(logsPath);
        const QString src = rootDir.absoluteFilePath("data/logs/voice_commands.log");
        if (!QFileInfo::exists(src)) {
            return "No voice audit log exists yet to export.";
        }
        const QString stamp = QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss");
        const QString dst = QDir(logsPath).absoluteFilePath("voice_commands_export_" + stamp + ".log");
        QFile::remove(dst);
        const bool ok = QFile::copy(src, dst);
        return ok ? ("Voice audit exported: " + dst) : "Voice audit export failed.";
    }

    if (lowered == "voice standby on" || lowered == "standby on" || lowered == "listening mode on") {
        handled = true;
        setStandbyListening(true);
        return "Continuous listening is now ON — say \"Codebeat\" any time to get my attention.";
    }

    if (lowered == "voice standby off" || lowered == "standby off" || lowered == "sleep mode") {
        handled = true;
        setStandbyListening(false);
        wake_command_until_epoch_secs_ = 0;
        updateVoiceModeBadge();
        return "Continuous listening is now OFF.";
    }

    if (lowered == "focus on" || lowered == "focus mode on" || lowered == "do not disturb" ||
        lowered == "dnd on") {
        handled = true;
        setFocusModeEnabled(true);
        return "Focus mode on, Sir. I'll hold notifications until you turn it off.";
    }

    if (lowered == "focus off" || lowered == "focus mode off" || lowered == "dnd off") {
        handled = true;
        setFocusModeEnabled(false);
        return "Focus mode off, Sir.";
    }

    if (lowered == "lights on" || lowered == "turn on the lights" || lowered == "turn the lights on") {
        handled = true;
        runSmartHomeAction(QStringLiteral("light"), QString{}, QStringLiteral("on"));
        return "Turning the lights on, Sir.";
    }

    if (lowered == "lights off" || lowered == "turn off the lights" || lowered == "turn the lights off") {
        handled = true;
        runSmartHomeAction(QStringLiteral("light"), QString{}, QStringLiteral("off"));
        return "Turning the lights off, Sir.";
    }

    if (lowered.startsWith("ha ") && lowered.size() > 3) {
        const QStringList haParts = lowered.mid(3).split(QLatin1Char(' '), Qt::SkipEmptyParts);
        if (haParts.size() >= 2 && (haParts.last() == "on" || haParts.last() == "off") &&
            haParts.first().contains(QLatin1Char('.'))) {
            handled = true;
            runSmartHomeAction(haParts.first().section(QLatin1Char('.'), 0, 0), haParts.first(),
                               haParts.last());
            return QString("Smart home: %1 %2, Sir.").arg(haParts.first(), haParts.last());
        }
    }

    if (lowered == "run tests" || lowered == "run project tests" || lowered == "test the project") {
        handled = true;
        runProjectTests();
        return "Running the project tests, Sir. I'll report here when they finish.";
    }

    if (lowered == "stop listening" || lowered == "go to sleep" || lowered == "quiet mode" || lowered == "never mind") {
        handled = true;
        if (activeVoiceProcess_ && activeVoiceProcess_->state() == QProcess::Running) {
            activeVoiceProcess_->terminate();
            QTimer::singleShot(500, this, [this]() {
                if (activeVoiceProcess_ && activeVoiceProcess_->state() == QProcess::Running) {
                    activeVoiceProcess_->kill();
                }
            });
        }
        voiceCaptureInProgress_ = false;
        setStandbyListening(false);
        if (standbyProcess_ && standbyProcess_->state() == QProcess::Running) {
            standbyProcess_->kill();
        }
        updateVoiceModeBadge();
        return "Voice capture interrupted. Standby mode OFF.";
    }

    if (lowered == "voice standby status" || lowered == "standby status" || lowered == "listening mode status") {
        handled = true;
        const auto standbyState = standby_listening_enabled_ ? "ON" : "OFF";
        return QString("Standby status: %1\nWake command window: %2s")
            .arg(standbyState)
            .arg(wake_command_window_secs_);
    }

    if (lowered == "voice standby sensitivity up" || lowered == "standby sensitivity up" || lowered == "wake window shorter") {
        handled = true;
        wake_command_window_secs_ = std::max(3, wake_command_window_secs_ - 1);
        return QString("Wake window shortened to %1s.").arg(wake_command_window_secs_);
    }

    if (lowered == "voice standby sensitivity down" || lowered == "standby sensitivity down" || lowered == "wake window longer") {
        handled = true;
        wake_command_window_secs_ = std::min(20, wake_command_window_secs_ + 1);
        return QString("Wake window extended to %1s.").arg(wake_command_window_secs_);
    }

    if (lowered == "volume up" || lowered == "sound up") {
        handled = true;
        const QString cmd =
            "(pactl set-sink-volume @DEFAULT_SINK@ +5% "
            "|| wpctl set-volume @DEFAULT_AUDIO_SINK@ 5%+ "
            "|| amixer -q sset Master 5%+) >/dev/null 2>&1";
        const bool ok = QProcess::startDetached("bash", {"-lc", cmd});
        return ok ? "Volume increased." : "Could not increase volume.";
    }

    if (lowered == "volume down" || lowered == "sound down") {
        handled = true;
        const QString cmd =
            "(pactl set-sink-volume @DEFAULT_SINK@ -5% "
            "|| wpctl set-volume @DEFAULT_AUDIO_SINK@ 5%- "
            "|| amixer -q sset Master 5%-) >/dev/null 2>&1";
        const bool ok = QProcess::startDetached("bash", {"-lc", cmd});
        return ok ? "Volume decreased." : "Could not decrease volume.";
    }

    if (lowered == "mute" || lowered == "mute volume" || lowered == "mute audio") {
        handled = true;
        const QString cmd =
            "(pactl set-sink-mute @DEFAULT_SINK@ 1 "
            "|| wpctl set-mute @DEFAULT_AUDIO_SINK@ 1 "
            "|| amixer -q sset Master mute) >/dev/null 2>&1";
        const bool ok = QProcess::startDetached("bash", {"-lc", cmd});
        return ok ? "Audio muted." : "Could not mute audio.";
    }

    if (lowered == "unmute" || lowered == "unmute volume" || lowered == "unmute audio") {
        handled = true;
        const QString cmd =
            "(pactl set-sink-mute @DEFAULT_SINK@ 0 "
            "|| wpctl set-mute @DEFAULT_AUDIO_SINK@ 0 "
            "|| amixer -q sset Master unmute) >/dev/null 2>&1";
        const bool ok = QProcess::startDetached("bash", {"-lc", cmd});
        return ok ? "Audio unmuted." : "Could not unmute audio.";
    }

    if (lowered == "voice enroll owner") {
        handled = true;
        return enrollOwnerVoiceProfile();
    }

    if (lowered == "voice enroll trusted") {
        handled = true;
        return enrollTrustedVoiceProfile();
    }

    if (lowered == "code status" || lowered == "project status") {
        handled = true;
        QProcess proc;
        proc.setWorkingDirectory(rootDir.absolutePath());
        proc.start("git", {"status", "-sb"});
        if (!proc.waitForFinished(6000)) {
            proc.kill();
            return "Code status timed out.";
        }
        const auto out = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
        const auto err = QString::fromUtf8(proc.readAllStandardError()).trimmed();
        if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
            return err.isEmpty() ? "Could not read code status. Is this folder a git repo?" : err.left(240);
        }
        return out.isEmpty() ? "No git status output available." : out;
    }

    if (lowered == "code diff summary" || lowered == "diff summary" || lowered == "summarize diff") {
        handled = true;
        QProcess proc;
        proc.setWorkingDirectory(rootDir.absolutePath());
        proc.start("git", {"--no-pager", "diff", "--stat"});
        if (!proc.waitForFinished(6000)) {
            proc.kill();
            return "Diff summary timed out.";
        }
        const auto out = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
        const auto err = QString::fromUtf8(proc.readAllStandardError()).trimmed();
        if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
            return err.isEmpty() ? "Could not summarize diff." : err.left(240);
        }
        return out.isEmpty() ? "No unstaged diff right now." : out;
    }

    if (lowered == "code diff" || lowered == "full diff" || lowered == "show diff") {
        handled = true;
        QProcess proc;
        proc.setWorkingDirectory(rootDir.absolutePath());
        proc.start("git", {"--no-pager", "diff"});
        if (!proc.waitForFinished(6000)) {
            proc.kill();
            return "Diff timed out.";
        }
        const QString out = QString::fromUtf8(proc.readAllStandardOutput());
        if (out.trimmed().isEmpty()) {
            return "No unstaged diff right now.";
        }
        QDir().mkpath(rootDir.absolutePath() + "/data/processed");
        QFile f(rootDir.absolutePath() + "/data/processed/last_diff.txt");
        if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
            f.write(out.toUtf8());
            f.close();
        }
        return out.left(1000) + "\n[Full diff saved to data/processed/last_diff.txt]";
    }

    if (lowered == "code recent commits" || lowered == "recent commits") {
        handled = true;
        QProcess proc;
        proc.setWorkingDirectory(rootDir.absolutePath());
        proc.start("git", {"--no-pager", "log", "--oneline", "-5"});
        if (!proc.waitForFinished(6000)) {
            proc.kill();
            return "Recent commits query timed out.";
        }
        const auto out = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
        const auto err = QString::fromUtf8(proc.readAllStandardError()).trimmed();
        if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
            return err.isEmpty() ? "Could not read recent commits." : err.left(240);
        }
        return out.isEmpty() ? "No commit history available." : out;
    }

    if (lowered.startsWith("open project file ") && lowered.size() > 18) {
        handled = true;
        const auto relPathRaw = text.mid(18).trimmed();
        if (relPathRaw.isEmpty()) {
            return "Usage: open project file <relative/path>";
        }
        const auto relPath = relPathRaw;
        if (relPath.contains("..")) {
            return "Blocked: parent-path traversal is not allowed for project file open.";
        }

        const auto absPath = rootDir.absoluteFilePath(relPath);
        QFileInfo fi(absPath);
        if (!fi.exists()) {
            return "Project file not found: " + relPath;
        }

        QMetaObject::invokeMethod(
            this,
            [this, absPath]() {
                if (editorPanel_ != nullptr) {
                    editorPanel_->openFile(absPath);
                }
                workspaceTabBar_->setCurrentIndex(editorTabIndex_);
                workspaceStack_->setCurrentIndex(editorTabIndex_);
            },
            Qt::QueuedConnection);
        return QStringLiteral("Opening in editor: ") + relPath;
    }

    if (lowered.startsWith("create feature branch ") && lowered.size() > 22) {
        handled = true;
        const auto branchName = text.mid(22).trimmed();
        static const QRegularExpression branchRx(R"(^[A-Za-z0-9._\/-]{2,80}$)");
        if (!branchRx.match(branchName).hasMatch()) {
            return "Invalid branch name. Use letters, digits, ., _, -, / only.";
        }

        QProcess proc;
        proc.setWorkingDirectory(rootDir.absolutePath());
        proc.start("git", {"checkout", "-b", branchName});
        if (!proc.waitForFinished(7000)) {
            proc.kill();
            return "Branch creation timed out.";
        }
        const auto out = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
        const auto err = QString::fromUtf8(proc.readAllStandardError()).trimmed();
        if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
            return err.isEmpty() ? "Could not create branch." : err.left(240);
        }
        return out.isEmpty() ? ("Created and switched to branch: " + branchName) : out.left(260);
    }

    if (lowered == "check battery" || lowered == "battery status") {
        handled = true;
        QProcess proc;
        proc.start("bash", {"-lc", "upower -i $(upower -e | grep BAT | head -1) 2>/dev/null | grep -E 'state|percentage|time to empty|time to full'"});
        if (!proc.waitForFinished(5000)) {
            proc.kill();
            return "Battery check timed out.";
        }
        const auto out = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
        return out.isEmpty() ? "Battery details unavailable on this system." : out;
    }

    if (lowered == "show running processes") {
        handled = true;
        QProcess proc;
        proc.start("bash", {"-lc", "ps aux --sort=-%cpu | head -20"});
        if (!proc.waitForFinished(5000)) {
            proc.kill();
            return "Process listing timed out.";
        }
        const auto out = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
        return out.isEmpty() ? "No process output available." : out;
    }

    if (lowered == "take screenshot") {
        handled = true;
        const QString shotPath = rootDir.absoluteFilePath("data/processed/screenshot_" + QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss") + ".png");
        QDir().mkpath(rootDir.absoluteFilePath("data/processed"));

        auto tryScreenshot = [&](const QString& tool, const QStringList& args) -> bool {
            return QProcess::startDetached(tool, args);
        };

        const bool ok = tryScreenshot("gnome-screenshot", {"-f", shotPath}) ||
                       tryScreenshot("grim", {shotPath}) ||
                       tryScreenshot("scrot", {shotPath});
        return ok ? ("Screenshot command triggered. Target: " + shotPath) : "Could not start screenshot command.";
    }

    if (lowered == "analyze screenshot" || lowered == "describe screenshot" || lowered == "what's on my screen" || lowered == "whats on my screen") {
        handled = true;
        return takeScreenshotAndAnalyze(QString());
    }

    if (lowered == "detect objects" || lowered == "what's in this" || lowered == "whats in this" ||
        lowered == "detect faces") {
        handled = true;
        const QString shotPath = rootDir.absoluteFilePath(
            "data/processed/screenshot_" + QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss") + ".png");
        QDir().mkpath(rootDir.absoluteFilePath("data/processed"));
        auto tryScreenshot = [&](const QString& tool, const QStringList& args) -> bool {
            return QProcess::startDetached(tool, args);
        };
        const bool ok = tryScreenshot("gnome-screenshot", {"-f", shotPath}) ||
                        tryScreenshot("grim", {shotPath}) || tryScreenshot("scrot", {shotPath});
        if (!ok) {
            return "Could not start screenshot command.";
        }
        QThread::msleep(500);
        return runVisionDetect(shotPath);
    }

    if (lowered == "read screen" || lowered == "ocr screen" || lowered == "read my screen") {
        handled = true;
        return ocrScreen();
    }

    if (lowered.startsWith("read document ") || lowered.startsWith("ocr ")) {
        handled = true;
        const QString rel = lowered.startsWith("read document ") ? text.mid(14).trimmed() : text.mid(4).trimmed();
        if (rel.isEmpty()) {
            return "Usage: read document <path> (or: ocr <path>)";
        }
        const QString path = QDir::isAbsolutePath(rel) ? rel : rootDir.absoluteFilePath(rel);
        return runOcr(path);
    }

    if (lowered == "fix build errors" || lowered == "fix compile errors") {
        handled = true;
        QProcess proc;
        proc.setWorkingDirectory(rootDir.absoluteFilePath("build_gui"));
        proc.start("cmake", {"--build", ".", "-j", "4"});
        if (!proc.waitForFinished(180000)) {
            proc.kill();
            return "Build timed out.";
        }
        if (proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0) {
            return "Build succeeded — no errors to fix.";
        }
        const auto errors = (QString::fromUtf8(proc.readAllStandardError()) +
                              QString::fromUtf8(proc.readAllStandardOutput()))
                                 .trimmed();
        if (errors.isEmpty()) {
            return "Build failed but produced no output to diagnose.";
        }
        if (!ollama_enabled_) {
            return "Build failed. Enable Ollama (CODEBEAT_OLLAMA_ENABLED=1) for an AI diagnosis, or here's the raw "
                   "output:\n\n" +
                   errors.right(2500);
        }
        const auto diagnosis =
            ollamaReply("You are a C++/CMake build assistant. Diagnose this build failure and suggest a concrete "
                        "fix:\n\n" +
                        errors.right(4000));
        return diagnosis.isEmpty() ? ("Build failed:\n\n" + errors.right(2500)) : diagnosis;
    }

    if (lowered.startsWith("generate unit tests for ") || lowered.startsWith("explain this code ") ||
        lowered.startsWith("explain code ")) {
        handled = true;
        QString rel;
        QString task;
        if (lowered.startsWith("generate unit tests for ")) {
            rel = text.mid(25).trimmed();
            task = "Write focused unit tests for this code (infer the test framework from context if any, "
                   "otherwise plain assertions). Return only the test code with a brief note on how to run it.";
        } else if (lowered.startsWith("explain this code ")) {
            rel = text.mid(19).trimmed();
            task = "Explain what this code does, in plain language, for a developer reading it for the first time.";
        } else {
            rel = text.mid(14).trimmed();
            task = "Explain what this code does, in plain language, for a developer reading it for the first time.";
        }
        if (rel.isEmpty()) {
            return "Usage: generate unit tests for <path> (or: explain this code <path>)";
        }
        const QString path = QDir::isAbsolutePath(rel) ? rel : rootDir.absoluteFilePath(rel);
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            return "Could not open " + path;
        }
        const auto code = QString::fromUtf8(f.readAll());
        if (!ollama_enabled_) {
            return "This needs Ollama enabled (CODEBEAT_OLLAMA_ENABLED=1) to reason about code.";
        }
        const auto reply = ollamaReply(task + "\n\nFile: " + path + "\n\n```\n" + code.left(8000) + "\n```");
        return reply.isEmpty() ? "The model returned an empty response." : reply;
    }

    if (lowered.startsWith("research ")) {
        handled = true;
        const QString topic = text.mid(9).trimmed();
        if (topic.isEmpty()) {
            return "Usage: research <topic>";
        }
        if (browserPanel_ == nullptr) {
            return "Browser isn't available in this build.";
        }
        workspaceTabBar_->setCurrentIndex(browserTabIndex_);
        chatView_->append(QString("<span style='color: #7fffcf;'>Codebeat:</span> Researching \"%1\"...")
                               .arg(topic.toHtmlEscaped()));
        browserPanel_->researchTopic(topic);
        return "Searching and reading results now — I'll post a summary in Chat when it's done.";
    }

    if (lowered == "what do you know about me" || lowered == "who am i" || lowered == "profile status" ||
        lowered == "my profile") {
        handled = true;
        return profileSummary();
    }

    const bool asksWhoCreatedYou = lowered.contains("who created you") || lowered.contains("who made you") ||
        lowered.contains("who built you") || lowered.contains("who are your creators") ||
        lowered.contains("who created codebeat");
    if (asksWhoCreatedYou) {
        handled = true;
        const auto profile = loadProfile();
        const auto creator = profile.value("creator_name").toString().trimmed();
        const auto owner = profile.value("owner_name").toString().trimmed();
        const auto honorific = profile.value("preferred_honorific").toString().trimmed();
        const QString knownUser = owner.isEmpty() ? "Mr Mufutumari" : owner;
        const QString greeting = honorific.isEmpty() ? "Sir" : honorific;
        return QString("I was created by %1. I know you as %2, and I should address you as %3.")
            .arg(creator.isEmpty() ? "Mr Mufutumari" : creator,
                 knownUser,
                 greeting);
    }

    if (lowered == "what was i working on yesterday") {
        handled = true;
        return whatWasIWorkingOn("yesterday");
    }
    if (lowered == "what was i working on today" || lowered == "what have i been working on") {
        handled = true;
        return whatWasIWorkingOn("today");
    }

    {
        static const QMap<QString, QString> rememberPrefixes = {
            {"remember project ", "project"},
            {"remember goal ", "goal"},
            {"remember preference ", "preference"},
            {"remember skill ", "skill"},
        };
        for (auto it = rememberPrefixes.constBegin(); it != rememberPrefixes.constEnd(); ++it) {
            if (lowered.startsWith(it.key())) {
                handled = true;
                return rememberProfileFact(it.value(), text.mid(it.key().size()).trimmed());
            }
        }
    }

    if (lowered.startsWith("search documents") || lowered.startsWith("search docs")) {
        handled = true;
        const auto query = lowered.startsWith("search documents") ? text.mid(17).trimmed() : text.mid(11).trimmed();
        if (query.isEmpty()) {
            return "Usage: search documents <query>";
        }
        return searchDocuments(query);
    }

    if (lowered == "refresh app" || lowered == "refresh ui" || lowered == "reload ui" || lowered == "refresh") {
        handled = true;
        refreshUiNow();
        if (input_ != nullptr) {
            input_->setFocus();
        }
        return "App UI refreshed.";
    }

    if (lowered == "refresh auto on") {
        handled = true;
        auto_refresh_enabled_ = true;
        if (auto_refresh_timer_ != nullptr && !auto_refresh_timer_->isActive()) {
            auto_refresh_timer_->start(auto_refresh_interval_ms_);
        }
        refreshUiNow();
        return QString("Auto-refresh enabled (%1s interval).")
            .arg(QString::number(auto_refresh_interval_ms_ / 1000.0, 'f', 1));
    }

    if (lowered == "refresh auto off") {
        handled = true;
        auto_refresh_enabled_ = false;
        if (auto_refresh_timer_ != nullptr) {
            auto_refresh_timer_->stop();
        }
        updateAutoRefreshBadge();
        return "Auto-refresh disabled.";
    }

    if (lowered == "refresh auto status" || lowered == "auto refresh status") {
        handled = true;
        return QString("Auto-refresh: %1 (%2s interval)")
            .arg(auto_refresh_enabled_ ? "ON" : "OFF")
            .arg(QString::number(auto_refresh_interval_ms_ / 1000.0, 'f', 1));
    }

    if (lowered == "what can you control" || lowered == "apps") {
        handled = true;
        return "I can open apps and run tasks. Try: open chrome, open vs code, open terminal, open downloads, search <query>, google <query>, open docs for <topic>, close browser, close <app>, run <command>, code status, code diff summary, code recent commits, open project file <path>, create feature branch <name>, plugin status, plugin reload, voice status, voice role, voice style status, voice style calm, voice sample, voice audit status, voice standby on, refresh auto status, volume up, volume down, mute, unmute, battery status, show running processes, take screenshot.";
    }

    const auto pluginReply = tryHandlePluginCommand(text, handled);
    if (handled) {
        return pluginReply;
    }

    return {};
}

void MainWindow::runQuickAction(const QString& text) {
    setHeroVisible(false);
    input_->setPlainText(text);
    onSend();
}

QString MainWindow::generateAssistantReply(const QString& rawText) {
    ensureKnowledgeLoaded();

    // Natural-language synonyms for the generic "open "/"close " handlers
    // further down: without this, "launch chrome" or "quit chrome" would
    // miss every keyword match below and fall through to the (slow, local)
    // chat model instead of actually running the action. Deliberately
    // excludes "stop " — too overloaded with "stop listening" etc. to
    // safely treat as a blanket close-app synonym.
    QString text = rawText;
    QString lowered = text.trimmed().toLower();
    static const std::vector<std::pair<QString, QString>> kActionSynonyms = {
        {"open up ", "open "}, {"please open ", "open "}, {"can you open ", "open "},
        {"launch ", "open "}, {"start ", "open "},
        {"quit ", "close "}, {"kill ", "close "}, {"exit ", "close "},
    };
    for (const auto& [from, to] : kActionSynonyms) {
        if (lowered.startsWith(from)) {
            text = to + text.mid(from.length());
            lowered = to + lowered.mid(from.length());
            break;
        }
    }

    const auto inferredIntent = inferIntentCommand(text);

    if (lowered == "mode concise") {
        concise_mode_ = true;
        return "Response mode set to concise.";
    }
    if (lowered == "mode detailed") {
        concise_mode_ = false;
        return "Response mode set to detailed.";
    }
    if (lowered == "mode status") {
        return QString("Current response mode: %1").arg(concise_mode_ ? "concise" : "detailed");
    }

    if (lowered.startsWith("learn:") || lowered.startsWith("learn ")) {
        const auto fact = lowered.startsWith("learn:")
                              ? text.mid(text.indexOf(':') + 1)
                              : text.mid(6);
        return learnKnowledgeFact(fact);
    }

    if (lowered == "knowledge status" || lowered == "knowledge count") {
        return "Knowledge entries loaded: " + QString::number(static_cast<int>(knowledge_corpus_.size())) +
               ". Add more with: learn: <fact>.";
    }

    if (!pending_confirmation_cmd_.isEmpty()) {
        if (lowered == "yes" || lowered == "y" || lowered == "confirm") {
            const auto cmdCopy = pending_confirmation_cmd_;
            pending_confirmation_cmd_.clear();
            if (containsShellMetacharacters(cmdCopy)) {
                return "Command blocked: shell metacharacters detected after confirmation. This should not happen.";
            }
            const bool ok = QProcess::startDetached("/bin/sh", {"-c", cmdCopy});
            return ok ? ("Executing: " + cmdCopy) : "Command execution failed.";
        }
        if (lowered == "no" || lowered == "n" || lowered == "cancel") {
            pending_confirmation_cmd_.clear();
            return "Command canceled.";
        }
        return "Waiting for confirmation. Reply 'yes' or 'no'.";
    }

    // Schedule manager: "whats on my schedule today/tomorrow/this week",
    // "schedule lunch at 13:00 today", "move my dentist to 14:00",
    // "cancel the lunch alarm". Single source of truth: reminders_ (voice
    // alarms, remind-me, the Tasks panel and .ics imports all land there).
    {
        const auto schedNow = QDateTime::currentDateTime();
        const qint64 schedNowSecs = schedNow.toSecsSinceEpoch();
        QString squashed = lowered;
        squashed.remove(QLatin1Char('\''));
        squashed.remove(QChar(0x2019));

        auto parseDue = [&](const QString& src, bool* rolledOut) -> qint64 {
            if (rolledOut != nullptr) {
                *rolledOut = false;
            }
            const bool saysTomorrow = src.contains(QStringLiteral("tomorrow"));
            static const QRegularExpression inRx(QStringLiteral("\\bin\\s+(\\d+)\\s+(minutes?|hours?)\\b"));
            const auto inMatch = inRx.match(src);
            if (inMatch.hasMatch()) {
                const int n = inMatch.captured(1).toInt();
                if (n > 0) {
                    return schedNowSecs + (inMatch.captured(2).startsWith(QLatin1Char('h')) ? n * 3600 : n * 60);
                }
            }
            static const QRegularExpression timeRx(QStringLiteral("\\b(\\d{1,2})(?:[:.](\\d{2}))?\\s*(am|pm)?\\b"));
            auto it = timeRx.globalMatch(src);
            while (it.hasNext()) {
                const auto m = it.next();
                const bool hasMinutes = !m.captured(2).isEmpty();
                const bool hasAmPm = !m.captured(3).isEmpty();
                if (!hasMinutes && !hasAmPm) {
                    continue;
                }
                int h = m.captured(1).toInt();
                const int min = hasMinutes ? m.captured(2).toInt() : 0;
                if (hasAmPm && m.captured(3) == QStringLiteral("pm") && h < 12) {
                    h += 12;
                } else if (hasAmPm && m.captured(3) == QStringLiteral("am") && h == 12) {
                    h = 0;
                }
                if (h < 0 || h > 23 || min < 0 || min > 59) {
                    continue;
                }
                QDateTime target(schedNow.date(), QTime(h, min));
                if (saysTomorrow) {
                    target = target.addDays(1);
                }
                if (target <= schedNow) {
                    target = target.addDays(1);
                    if (rolledOut != nullptr) {
                        *rolledOut = true;
                    }
                }
                return target.toSecsSinceEpoch();
            }
            return -1;
        };

        auto cleanLabel = [&](const QString& src) -> QString {
            QString label = src;
            static const QRegularExpression timeStripRx(QStringLiteral("\\b\\d{1,2}(?:[:.]\\d{2})?\\s*(am|pm)?\\b"));
            label.remove(timeStripRx);
            static const QRegularExpression phraseRx(
                QStringLiteral("\\b(set|create|add|put|schedule|plan|book|move|reschedule|postpone|shift|cancel|remove|delete)\\b"
                               "|\\b(an?|the|my)?\\s*(alarm|reminder|schedule)\\b"
                               "|\\b(today|tomorrow)\\b|\\bin\\s+\\d+\\s+(minutes?|hours?)\\b"));
            label.remove(phraseRx);
            label.replace(QRegularExpression(R"([\p{P}\s]+)"), QStringLiteral(" "));
            label = label.trimmed();
            static const QStringList leadStops = {QStringLiteral("for "), QStringLiteral("at "),
                                                  QStringLiteral("to "), QStringLiteral("on "),
                                                  QStringLiteral("my "), QStringLiteral("the "),
                                                  QStringLiteral("a "), QStringLiteral("an "),
                                                  QStringLiteral("please ")};
            bool stripped = true;
            while (stripped) {
                stripped = false;
                for (const auto& s : leadStops) {
                    if (label.toLower().startsWith(s)) {
                        label = label.mid(s.size()).trimmed();
                        stripped = true;
                    }
                }
            }
            // Trailing filler left by the removed time phrase ("lunch at 13:00" -> "lunch at").
            static const QStringList trailStops = {QStringLiteral(" at"), QStringLiteral(" for"),
                                                   QStringLiteral(" to"), QStringLiteral(" on")};
            stripped = true;
            while (stripped) {
                stripped = false;
                for (const auto& s : trailStops) {
                    if (label.toLower().endsWith(s)) {
                        label = label.left(label.size() - s.size()).trimmed();
                        stripped = true;
                    }
                }
            }
            return label;
        };

        auto findReminder = [&](const QString& label) -> int {
            const QString needle = label.trimmed().toLower();
            if (needle.isEmpty()) {
                return -1;
            }
            int best = -1;
            qint64 bestKey = 0;
            for (int i = 0; i < static_cast<int>(reminders_.size()); ++i) {
                const QString hay = reminders_.at(static_cast<size_t>(i)).text.toLower();
                bool hit = hay.contains(needle) || needle.contains(hay);
                if (!hit) {
                    for (const QString& w : needle.split(QChar(' '), Qt::SkipEmptyParts)) {
                        if (w.size() > 2 && hay.contains(w)) {
                            hit = true;
                            break;
                        }
                    }
                }
                if (!hit) {
                    continue;
                }
                const qint64 d = reminders_.at(static_cast<size_t>(i)).due_epoch_secs;
                const qint64 key = (d >= schedNowSecs) ? d : d + 4000000000LL;  // future first, nearest first
                if (best < 0 || key < bestKey) {
                    best = i;
                    bestKey = key;
                }
            }
            return best;
        };

        auto refreshPanelQueued = [this]() {
            QMetaObject::invokeMethod(this, [this]() { refreshTasksPanel(); }, Qt::QueuedConnection);
        };

        const bool scheduleish = squashed.contains(QStringLiteral("alarm")) ||
                                 squashed.contains(QStringLiteral("reminder")) ||
                                 squashed.contains(QStringLiteral("schedule")) ||
                                 squashed.contains(QStringLiteral("meeting")) ||
                                 squashed.contains(QStringLiteral("appointment")) ||
                                 squashed.contains(QStringLiteral("event")) ||
                                 squashed.contains(QStringLiteral("task"));

        // --- Cancel: "cancel my lunch alarm" / "remove the dentist" ---
        static const QRegularExpression cancelRx(QStringLiteral("^\\s*(please\\s+)?(cancel|remove|delete)\\b"));
        if (cancelRx.match(squashed).hasMatch()) {
            const QString label = cleanLabel(text);
            const int idx = findReminder(label);
            if (idx >= 0) {
                const QString removedText = reminders_.at(static_cast<size_t>(idx)).text;
                reminders_.erase(reminders_.begin() + idx);
                saveReminders();
                refreshPanelQueued();
                return QStringLiteral("Cancelled: %1, Sir.").arg(removedText);
            }
            if (scheduleish) {
                return QStringLiteral("I couldn't find \"%1\" on your schedule, Sir. Ask \"whats on my schedule today\" to see what's booked.")
                    .arg(label.isEmpty() ? QStringLiteral("that") : label);
            }
        }

        // --- Move / postpone: "move my dentist to 14:00", "postpone lunch" ---
        static const QRegularExpression moveRx(QStringLiteral("^\\s*(please\\s+)?(move|reschedule|postpone|shift)\\b"));
        const auto moveMatch = moveRx.match(squashed);
        if (moveMatch.hasMatch()) {
            const QString label = cleanLabel(text);
            const int idx = findReminder(label);
            bool rolled = false;
            qint64 due = parseDue(squashed, &rolled);
            if (idx >= 0) {
                if (due < 0 && (moveMatch.captured(2) == QStringLiteral("postpone") ||
                                moveMatch.captured(2) == QStringLiteral("shift"))) {
                    due = reminders_.at(static_cast<size_t>(idx)).due_epoch_secs + 86400;
                }
                if (due > 0) {
                    reminders_[static_cast<size_t>(idx)].due_epoch_secs = due;
                    reminders_[static_cast<size_t>(idx)].notified = false;
                    saveReminders();
                    refreshPanelQueued();
                    const auto dt = QDateTime::fromSecsSinceEpoch(due);
                    return QStringLiteral("Moved %1 to %2 at %3, Sir.")
                        .arg(reminders_.at(static_cast<size_t>(idx)).text,
                             dt.toString(QStringLiteral("yyyy-MM-dd")),
                             dt.toString(QStringLiteral("HH:mm")));
                }
            } else if (!label.isEmpty() && (scheduleish || due > 0)) {
                return QStringLiteral("I couldn't find \"%1\" on your schedule, Sir. Ask \"whats on my schedule today\" to see what's booked.")
                    .arg(label);
            }
        }

        // --- Set by schedule verb: "schedule lunch at 13:00 today" ---
        // ("alarm" phrasing is handled by the dedicated block below.)
        static const QRegularExpression setRx(QStringLiteral("^\\s*(please\\s+)?(schedule|add|plan|book|set up)\\b"));
        const bool setShape = setRx.match(squashed).hasMatch() && !squashed.contains(QStringLiteral("alarm"));
        if (setShape) {
            bool rolled = false;
            const qint64 due = parseDue(squashed, &rolled);
            if (due > 0) {
                QString label = cleanLabel(text);
                if (label.isEmpty()) {
                    label = QStringLiteral("Reminder");
                }
                if (!label.isEmpty()) {
                    label[0] = label[0].toUpper();
                }
                for (const auto& r : reminders_) {
                    if (r.due_epoch_secs == due && r.text.compare(label, Qt::CaseInsensitive) == 0) {
                        return QStringLiteral("\"%1\" is already on your schedule for that time, Sir.").arg(label);
                    }
                }
                reminders_.push_back({label, due, false});
                saveReminders();
                refreshPanelQueued();
                const auto dt = QDateTime::fromSecsSinceEpoch(due);
                const QString dayWord = (squashed.contains(QStringLiteral("tomorrow")) || rolled)
                                            ? QStringLiteral("tomorrow")
                                            : QStringLiteral("today");
                QString reply = QStringLiteral("Scheduled for %1 at %2, Sir: %3")
                                    .arg(dayWord, dt.toString(QStringLiteral("HH:mm")), label);
                if (rolled && !squashed.contains(QStringLiteral("tomorrow"))) {
                    reply += QStringLiteral(" (that time today has passed, so tomorrow)");
                }
                return reply;
            }
        }

        // --- Query: "whats on my schedule today / tomorrow / this week" ---
        const bool tomorrowQ = squashed.contains(QStringLiteral("tomorrow"));
        const bool weekQ = squashed.contains(QStringLiteral("this week")) ||
                           squashed.contains(QStringLiteral("coming week")) ||
                           squashed.contains(QStringLiteral("next 7 days"));
        const bool queryLike = squashed.contains(QStringLiteral("my schedule")) ||
                               squashed.contains(QStringLiteral("on my schedule")) ||
                               squashed.contains(QStringLiteral("schedule today")) ||
                               squashed.contains(QStringLiteral("schedule tomorrow")) ||
                               squashed.contains(QStringLiteral("schedule this week")) ||
                               squashed.contains(QStringLiteral("agenda")) ||
                               squashed.contains(QStringLiteral("whats on today")) ||
                               squashed.contains(QStringLiteral("whats on tomorrow")) ||
                               squashed.contains(QStringLiteral("what do i have today")) ||
                               squashed.contains(QStringLiteral("what do i have tomorrow")) ||
                               squashed.contains(QStringLiteral("whats scheduled")) ||
                               squashed.contains(QStringLiteral("what should i do today"));
        if (queryLike) {
            auto itemsForDay = [&](const QDate& day) {
                QList<Reminder> dayItems;
                for (const auto& r : reminders_) {
                    if (QDateTime::fromSecsSinceEpoch(r.due_epoch_secs).date() == day) {
                        dayItems.push_back(r);
                    }
                }
                std::sort(dayItems.begin(), dayItems.end(),
                          [](const Reminder& a, const Reminder& b) { return a.due_epoch_secs < b.due_epoch_secs; });
                return dayItems;
            };
            const auto lineFor = [&](const Reminder& r) {
                const auto dt = QDateTime::fromSecsSinceEpoch(r.due_epoch_secs);
                QString line = QStringLiteral("• %1 — %2").arg(dt.toString(QStringLiteral("HH:mm")), r.text);
                if (r.due_epoch_secs <= schedNowSecs) {
                    line += QStringLiteral(" (already passed)");
                }
                return line;
            };
            if (weekQ) {
                QStringList lines;
                for (int off = 0; off < 7; ++off) {
                    const QDate day = schedNow.date().addDays(off);
                    const auto items = itemsForDay(day);
                    if (items.isEmpty()) {
                        continue;
                    }
                    lines.append(QStringLiteral("%1:").arg(day.toString(QStringLiteral("ddd dd MMM"))));
                    for (const auto& r : items) {
                        lines.append(lineFor(r));
                    }
                }
                if (lines.isEmpty()) {
                    return QStringLiteral("Nothing scheduled this week, Sir — a clear week. Say \"schedule <thing> at <time>\" and I'll add it.");
                }
                return QStringLiteral("Your week ahead, Sir:\n") + lines.join(QLatin1Char('\n'));
            }
            const QDate day = tomorrowQ ? schedNow.date().addDays(1) : schedNow.date();
            const auto items = itemsForDay(day);
            const QString dayWord = tomorrowQ ? QStringLiteral("tomorrow") : QStringLiteral("today");
            if (items.isEmpty()) {
                return QStringLiteral("Nothing scheduled %1, Sir — %2 is clear. Say \"schedule <thing> at <time> %1\" and I'll add it.")
                    .arg(dayWord, tomorrowQ ? QStringLiteral("tomorrow") : QStringLiteral("today"));
            }
            QStringList lines;
            lines.append(QStringLiteral("%1's schedule, Sir (%2):")
                             .arg(tomorrowQ ? QStringLiteral("Tomorrow") : QStringLiteral("Today"),
                                  day.toString(QStringLiteral("ddd dd MMM"))));
            for (const auto& r : items) {
                lines.append(lineFor(r));
            }
            return lines.join(QLatin1Char('\n'));
        }
    }

    // Alarms: "set an alarm for 13:00 today for lunch", "alarm at 1pm tomorrow".
    // Previously unparsed — fell through to generic task creation with a
    // default date, so alarms landed on the wrong day or showed OVERDUE.
    if (lowered.contains(QStringLiteral("alarm"))) {
        const auto now = QDateTime::currentDateTime();
        qint64 due = -1;
        bool rolled = false;
        bool saysTomorrow = lowered.contains(QStringLiteral("tomorrow"));

        static const QRegularExpression inRx(QStringLiteral("\\bin\\s+(\\d+)\\s+(minutes?|hours?)\\b"));
        const auto inMatch = inRx.match(lowered);
        if (inMatch.hasMatch()) {
            const int n = inMatch.captured(1).toInt();
            if (n > 0) {
                due = now.toSecsSinceEpoch() + (inMatch.captured(2).startsWith(QLatin1Char('h')) ? n * 3600 : n * 60);
            }
        }
        if (due < 0) {
            static const QRegularExpression timeRx(QStringLiteral("\\b(\\d{1,2})(?:[:.](\\d{2}))?\\s*(am|pm)?\\b"));
            auto it = timeRx.globalMatch(lowered);
            while (due < 0 && it.hasNext()) {
                const auto m = it.next();
                const bool hasMinutes = !m.captured(2).isEmpty();
                const bool hasAmPm = !m.captured(3).isEmpty();
                if (!hasMinutes && !hasAmPm) {
                    continue;  // bare numbers in the label are not times
                }
                int h = m.captured(1).toInt();
                const int min = hasMinutes ? m.captured(2).toInt() : 0;
                if (hasAmPm && m.captured(3) == QStringLiteral("pm") && h < 12) {
                    h += 12;
                } else if (hasAmPm && m.captured(3) == QStringLiteral("am") && h == 12) {
                    h = 0;
                }
                if (h < 0 || h > 23 || min < 0 || min > 59) {
                    continue;
                }
                QDateTime target(now.date(), QTime(h, min));
                if (saysTomorrow) {
                    target = target.addDays(1);
                }
                if (target <= now) {
                    target = target.addDays(1);
                    rolled = true;
                }
                due = target.toSecsSinceEpoch();
            }
        }
        if (due > 0) {
            QString label = text;
            static const QRegularExpression timeStripRx(
                QStringLiteral("\\b\\d{1,2}(?:[:.]\\d{2})?\\s*(am|pm)?\\b"));
            label.remove(timeStripRx);
            static const QRegularExpression phraseRx(
                QStringLiteral("\\b(set|create|add|put)\\b|\\b(an?|the)?\\s*alarm\\b|\\b(today|tomorrow)\\b|\\bin\\s+\\d+\\s+(minutes?|hours?)\\b"));
            label.remove(phraseRx);
            label.replace(QRegularExpression(R"([\p{P}\s]+)"), QStringLiteral(" "));
            label = label.trimmed();
            while (label.startsWith(QStringLiteral("for ")) || label.startsWith(QStringLiteral("at ")) ||
                   label.startsWith(QStringLiteral("to "))) {
                label = label.section(QLatin1Char(' '), 1).trimmed();
            }
            if (label.isEmpty()) {
                label = QStringLiteral("Alarm");
            }
            if (!label.isEmpty()) {
                label[0] = label[0].toUpper();
            }
            reminders_.push_back({label, due, false});
            saveReminders();
            const auto dt = QDateTime::fromSecsSinceEpoch(due);
            const QString dayWord = (saysTomorrow || rolled) ? QStringLiteral("tomorrow") : QStringLiteral("today");
            QString reply = QStringLiteral("Alarm set for %1 at %2, Sir: %3")
                                .arg(dayWord, dt.toString(QStringLiteral("HH:mm")), label);
            if (rolled && !saysTomorrow) {
                reply += QStringLiteral(" (today's time has passed, so tomorrow)");
            }
            return reply;
        }
    }

    bool handled = false;
    const auto taskReply = tryHandleSystemTask(inferredIntent.isEmpty() ? text : inferredIntent, handled);
    if (handled) {
        if (inferredIntent.isEmpty() || inferredIntent.compare(lowered, Qt::CaseInsensitive) == 0) {
            return taskReply;
        }
        return QString("Intent: %1\n%2").arg(inferredIntent, taskReply);
    }

    if (lowered.startsWith("plan ") && lowered.size() > 5) {
        const auto goal = text.mid(5).trimmed();
        if (goal.isEmpty()) {
            return "Usage: plan <goal>. Example: plan build and test codebeat and push changes.";
        }

        QStringList chunks = goal.split(QRegularExpression("\\b(and then|then|and|->|,)\\b"), Qt::SkipEmptyParts);
        for (auto& c : chunks) {
            c = c.trimmed();
        }
        chunks.erase(std::remove_if(chunks.begin(), chunks.end(), [](const QString& s) { return s.isEmpty(); }), chunks.end());

        QString out = "Plan for: " + goal + "\n";
        int step = 1;
        if (chunks.size() >= 2) {
            for (const auto& c : chunks) {
                out += QString::number(step++) + ". " + c + "\n";
            }
            out += QString::number(step++) + ". validate results\n";
            out += QString::number(step) + ". iterate on weak spots";
        } else {
            out += "1. understand requirements\n";
            out += "2. design small implementation steps\n";
            out += "3. implement incrementally\n";
            out += "4. test and validate\n";
            out += "5. refine and ship";
        }

        const auto plannerHint = QString::fromStdString(planner_.plan(goal.toStdString()));
        out += "\n\nPlanner hint: " + plannerHint;
        return out;
    }

    if (lowered.startsWith("brainstorm ") || lowered.startsWith("ideas ")) {
        const auto topic = lowered.startsWith("brainstorm ") ? text.mid(11).trimmed() : text.mid(6).trimmed();
        if (topic.isEmpty()) {
            return "Usage: brainstorm <topic> or ideas <topic>.";
        }
        return "Ideas for " + topic + ":\n"
               "• Build a minimal MVP with one killer workflow.\n"
               "• Add a fast feedback loop with clear diagnostics.\n"
               "• Introduce automation for repetitive tasks.\n"
               "• Add a premium UX layer for key actions.\n"
               "• Measure outcomes and iterate weekly.";
    }

    if (lowered.startsWith("compare ") && lowered.size() > 8) {
        const auto body = text.mid(8).trimmed();
        int vsIdx = body.toLower().indexOf(" vs ");
        if (vsIdx < 0) {
            return "Usage: compare <option A> vs <option B>.";
        }
        const auto left = body.left(vsIdx).trimmed();
        const auto right = body.mid(vsIdx + 4).trimmed();
        if (left.isEmpty() || right.isEmpty()) {
            return "Usage: compare <option A> vs <option B>.";
        }
        return "Comparison: " + left + " vs " + right + "\n"
               "• Strengths: " + left + " may optimize simplicity; " + right + " may optimize flexibility.\n"
               "• Risks: " + left + " can limit edge-cases; " + right + " can increase complexity.\n"
               "• Cost: evaluate implementation time, maintenance, and reliability.\n"
               "• Recommendation: pick the option that matches your immediate priority and test it with a small pilot.";
    }

    if (lowered.startsWith("rewrite:") || lowered.startsWith("rewrite ")) {
        const auto payload = lowered.startsWith("rewrite:") ? text.mid(8).trimmed() : text.mid(8).trimmed();
        int sep = payload.indexOf("::");
        if (sep < 0) {
            return "Usage: rewrite: <style>::<text>. Styles: concise, professional, friendly, technical.";
        }
        const auto style = payload.left(sep).trimmed().toLower();
        QString source = payload.mid(sep + 2).trimmed();
        source.replace(QRegularExpression("\\s+"), " ");
        if (source.isEmpty()) {
            return "Please provide text to rewrite.";
        }

        if (style == "concise") {
            if (source.size() > 160) {
                source = source.left(157).trimmed() + "...";
            }
            return "Concise rewrite: " + source;
        }
        if (style == "professional") {
            return "Professional rewrite: " + source.left(1).toUpper() + source.mid(1);
        }
        if (style == "friendly") {
            return "Friendly rewrite: Hey! " + source;
        }
        if (style == "technical") {
            return "Technical rewrite: " + source + " (validated through incremental testing and observable outputs).";
        }
        return "Unknown style. Use: concise, professional, friendly, or technical.";
    }

    if (lowered.startsWith("summarize:") || lowered.startsWith("summarize ")) {
        QString payload = lowered.startsWith("summarize:") ? text.mid(10).trimmed() : text.mid(10).trimmed();
        if (payload.isEmpty()) {
            payload = last_user_message_.trimmed();
        }
        if (payload.isEmpty()) {
            return "I don’t have text to summarize yet. Use: summarize: <text>.";
        }

        const auto sentences = payload.split(QRegularExpression("(?<=[.!?])\\s+"), Qt::SkipEmptyParts);
        QString core;
        if (!sentences.isEmpty()) {
            core = sentences.first().trimmed();
            if (sentences.size() > 1) {
                core += " " + sentences.at(1).trimmed();
            }
        } else {
            core = payload;
        }
        if (core.size() > 220) {
            core = core.left(217).trimmed() + "...";
        }

        std::set<QString> uniq;
        QStringList keywords;
        for (const auto& k : splitKeywords(payload)) {
            if (uniq.insert(k).second) {
                keywords.push_back(k);
            }
            if (keywords.size() >= 6) {
                break;
            }
        }

        QString keyLine = keywords.isEmpty() ? "none" : keywords.join(", ");
        return "Summary: " + core + "\nKey terms: " + keyLine;
    }

    if (lowered == "lock" || lowered == "lock app" || lowered == "relock") {
        return "Locking now...";
    }

    if (lowered.startsWith("remember ")) {
        const auto note = text.mid(9).trimmed();
        if (!note.isEmpty()) {
            notes_.push_back(note);
            return "Got it. I'll remember: \"" + note + "\".";
        }
        return "Tell me what to remember, for example: remember I prefer dark mode.";
    }

    if (lowered.startsWith("remind me ")) {
        const auto payload = text.mid(10).trimmed();
        if (payload.isEmpty()) {
            return "Usage: remind me <text> [in N minutes | at HH:MM | tomorrow at HH:MM | daily at HH:MM]";
        }

        const auto now = QDateTime::currentDateTime();
        qint64 due = now.toSecsSinceEpoch();

        auto parseTime = [&](const QString& part) -> bool {
            const auto lower = part.trimmed().toLower();
            if (lower.startsWith("in ")) {
                const auto rest = lower.mid(3).trimmed();
                if (rest.endsWith(" minutes")) {
                    const auto mins = rest.left(rest.size() - 8).trimmed().toInt();
                    if (mins > 0) { due = now.toSecsSinceEpoch() + mins * 60; return true; }
                } else if (rest.endsWith(" hours")) {
                    const auto hrs = rest.left(rest.size() - 6).trimmed().toInt();
                    if (hrs > 0) { due = now.toSecsSinceEpoch() + hrs * 3600; return true; }
                }
            } else if (lower.startsWith("at ")) {
                const auto timeStr = lower.mid(3).trimmed();
                QDateTime target = now;
                if (timeStr.contains(":")) {
                    const auto parts = timeStr.split(":");
                    if (parts.size() == 2) {
                        bool hOk = false, mOk = false;
                        const int h = parts[0].toInt(&hOk);
                        const int m = parts[1].toInt(&mOk);
                        if (hOk && mOk && h >= 0 && h < 24 && m >= 0 && m < 60) {
                            target.setTime(QTime(h, m));
                            if (target <= now) {
                                target = target.addDays(1);
                            }
                            due = target.toSecsSinceEpoch();
                            return true;
                        }
                    }
                }
            } else if (lower.startsWith("tomorrow at ")) {
                const auto timeStr = lower.mid(12).trimmed();
                QDateTime target = now.addDays(1);
                if (timeStr.contains(":")) {
                    const auto parts = timeStr.split(":");
                    if (parts.size() == 2) {
                        bool hOk = false, mOk = false;
                        const int h = parts[0].toInt(&hOk);
                        const int m = parts[1].toInt(&mOk);
                        if (hOk && mOk && h >= 0 && h < 24 && m >= 0 && m < 60) {
                            target.setTime(QTime(h, m));
                            due = target.toSecsSinceEpoch();
                            return true;
                        }
                    }
                }
            } else if (lower.startsWith("daily at ")) {
                const auto timeStr = lower.mid(9).trimmed();
                if (timeStr.contains(":")) {
                    const auto parts = timeStr.split(":");
                    if (parts.size() == 2) {
                        bool hOk = false, mOk = false;
                        const int h = parts[0].toInt(&hOk);
                        const int m = parts[1].toInt(&mOk);
                        if (hOk && mOk && h >= 0 && h < 24 && m >= 0 && m < 60) {
                            QDateTime target = now;
                            target.setTime(QTime(h, m));
                            if (target <= now) {
                                target = target.addDays(1);
                            }
                            due = target.toSecsSinceEpoch();
                            return true;
                        }
                    }
                }
            }
            return false;
        };

        const auto parts = payload.split(" ");
        QString reminderText = payload;
        if (parts.size() >= 2 && parseTime(parts.last())) {
            reminderText = parts.mid(0, parts.size() - 1).join(" ");
        } else if (parts.size() >= 3 && parseTime(parts.mid(parts.size() - 2).join(" "))) {
            reminderText = parts.mid(0, parts.size() - 2).join(" ");
        }

        if (reminderText.isEmpty()) {
            reminderText = payload;
        }

        Reminder r;
        r.text = reminderText;
        r.due_epoch_secs = due;
        reminders_.push_back(r);
        saveReminders();

        const auto dt = QDateTime::fromSecsSinceEpoch(due);
        return QString("Reminder set: \"%1\" at %2").arg(reminderText, dt.toString("yyyy-MM-dd hh:mm"));
    }

    if (lowered.contains("what did i tell you") || lowered.contains("what do you remember")) {
        const auto recent = memory_.recent(6);
        if (recent.empty() && notes_.empty()) {
            return "You haven’t asked me to remember anything yet.";
        }

        QString summary = "Here’s my recent memory:";
        for (const auto& item : recent) {
            summary += "\n• " + QString::fromStdString(item);
        }

        if (!notes_.empty()) {
            summary += "\nStored notes:";
            const int start = std::max(0, static_cast<int>(notes_.size()) - 3);
            for (int i = start; i < static_cast<int>(notes_.size()); ++i) {
                summary += "\n• " + notes_[static_cast<std::size_t>(i)];
            }
        }
        return summary;
    }

    // These used to be loose .contains() checks, which meant any real
    // question containing "help" ("can you help me understand...") or
    // "status" or "hi" ("history", "this", "which"...) got hijacked by a
    // canned reply before it ever reached the real model below. Now they
    // only fire for the bare keyword, matching how every other quick-reply
    // in this function already works.
if (lowered == "generate chart" || lowered.startsWith("generate chart ")) {
        handled = true;
        QString rest = text.mid(QStringLiteral("generate chart").length()).trimmed();
        const QString restLower = lowered.mid(QStringLiteral("generate chart").length()).trimmed();
        QString chartType = QStringLiteral("bar");
        for (const char* t : {"bar", "line", "pie", "doughnut", "radar"}) {
            const QString typeName = QString::fromLatin1(t);
            if (restLower == typeName || restLower.startsWith(typeName + QStringLiteral(" "))) {
                chartType = typeName;
                rest = rest.mid(typeName.size()).trimmed();
                break;
            }
        }
        QJsonArray labels;
        QJsonArray data;
        bool parsed = false;
        if (rest.contains(QLatin1Char('|'))) {
            const QStringList sides = rest.split(QLatin1Char('|'));
            if (sides.size() == 2) {
                const QStringList labelParts = sides.at(0).split(QLatin1Char(','), Qt::SkipEmptyParts);
                const QStringList valueParts = sides.at(1).split(QLatin1Char(','), Qt::SkipEmptyParts);
                parsed = !labelParts.isEmpty() && labelParts.size() == valueParts.size();
                if (parsed) {
                    for (const auto& lp : labelParts) {
                        labels.append(lp.trimmed());
                    }
                    for (const auto& vp : valueParts) {
                        bool ok = false;
                        const double v = vp.trimmed().toDouble(&ok);
                        parsed = parsed && ok;
                        data.append(v);
                    }
                }
            }
        } else if (!rest.isEmpty()) {
            parsed = true;
            const QStringList segments = rest.split(QLatin1Char(','), Qt::SkipEmptyParts);
            if (segments.isEmpty()) {
                parsed = false;
            }
            for (const auto& seg : segments) {
                const int eq = seg.lastIndexOf(QLatin1Char('='));
                if (eq <= 0) {
                    parsed = false;
                    break;
                }
                bool ok = false;
                const double v = seg.mid(eq + 1).trimmed().toDouble(&ok);
                if (!ok) {
                    parsed = false;
                    break;
                }
                labels.append(seg.left(eq).trimmed());
                data.append(v);
            }
            parsed = parsed && !labels.isEmpty() && labels.size() == data.size();
        }
        if (!parsed) {
            return "Usage: generate chart bar Jan=10, Feb=25, Mar=15 — or — generate chart pie Work,Study,Rest | 40,35,25. "
                   "Types: bar, line, pie, doughnut, radar.";
        }
        QJsonObject args;
        args.insert(QStringLiteral("chart_type"), chartType);
        args.insert(QStringLiteral("title"), chartType.left(1).toUpper() + chartType.mid(1) + QStringLiteral(" chart"));
        args.insert(QStringLiteral("labels"), labels);
        args.insert(QStringLiteral("data"), data);
        args.insert(QStringLiteral("dataset_label"), QStringLiteral("Data"));
        args.insert(QStringLiteral("color_scheme"), QStringLiteral("neon"));
        const QString result = handleToolCall(
            QStringLiteral("generate_chart"),
            QString::fromUtf8(QJsonDocument(args).toJson(QJsonDocument::Compact)));
        QMetaObject::invokeMethod(
            this,
            [this]() {
                if (chartsPanel_ != nullptr) {
                    chartsPanel_->refreshCharts();
                }
                workspaceTabBar_->setCurrentIndex(chartsTabIndex_);
            },
            Qt::QueuedConnection);
        return result;
    }

if (lowered == "charts" || lowered == "list charts") {
        handled = true;
        if (chartsPanel_ != nullptr) {
            chartsPanel_->refreshCharts();
            workspaceTabBar_->setCurrentIndex(chartsTabIndex_);
        }
        const QString appDir = QCoreApplication::applicationDirPath();
        QDir d(appDir);
        d.cdUp();
        const QString chartDir = codebeatRootDir() + "/data/charts";
        QDir dir(chartDir);
        if (!dir.exists()) {
            return "No charts stored yet. Ask me to generate a chart!";
        }
        const auto files = dir.entryList({"chart_*.json"}, QDir::Files, QDir::Time);
        if (files.isEmpty()) {
            return "No charts stored yet. Ask me to generate a chart!";
        }
        QString result = "Stored charts:\n";
        for (const auto& f : files) {
            QFile file(dir.absoluteFilePath(f));
            if (file.open(QIODevice::ReadOnly)) {
                const auto doc = QJsonDocument::fromJson(file.readAll());
                if (doc.isObject()) {
                    const auto obj = doc.object();
                    result += QString("• %1 (%2) - %3 data points - %4\n")
                        .arg(obj.value("title").toString())
                        .arg(obj.value("type").toString())
                        .arg(obj.value("data").toArray().size())
                        .arg(obj.value("created_at").toString());
                }
                file.close();
            }
        }
        return result;
    }

    if (lowered.startsWith("view chart") || lowered.startsWith("open chart")) {
        handled = true;
        const QString appDir = QCoreApplication::applicationDirPath();
        QDir d(appDir);
        d.cdUp();
        const QString chartDir = codebeatRootDir() + "/data/charts";
        const auto name = lowered.startsWith("view chart") ? text.mid(11).trimmed() : text.mid(11).trimmed();
        if (name.isEmpty()) {
            return "Usage: view chart <name>";
        }
        const QString htmlFile = chartDir + "/chart_" + name + ".html";
        if (!QFile::exists(htmlFile)) {
            return "Chart not found: " + name;
        }
        QProcess::startDetached("xdg-open", {htmlFile});
        return "Opened chart: " + name;
    }

    if (lowered == "help" || lowered == "what can you do" || lowered == "what can you help with") {
        return "I can chat naturally, remember context, summarize, answer questions, and control your system. Try saying: I want to write some code, open the browser, open my downloads folder, google qt signals slots, open docs for cmake, close browser, create folder project-notes, code status, code diff summary, code recent commits, open project file README.md, create feature branch feature/voice-coding, show running processes, battery status, voice status, voice role, voice style status, voice style warm, ollama status, local ai explain recursion, plugin status, plugin reload, refresh auto status, volume up, volume down, mute, unmute, learn: Codebeat should be concise, knowledge status, plan ship release this week, brainstorm onboarding flow, compare vscode vs vim, rewrite: concise::your text, mode concise, status, time, remind me to call mom in 30 minutes, search documents for api design, analyze screenshot, take screenshot and describe it, detect objects, read screen, ocr <path>, fix build errors, generate unit tests for <path>, explain this code <path>, what do you know about me, remember project <text>, remember goal <text>, what was i working on yesterday, research <topic>, generate chart bar [labels] [data], charts, view chart <name>.";
    }

    if (lowered == "status" || lowered == "system status") {
        const auto tool_info = tools_.capabilities();
        return "All systems nominal. Interaction count: " + QString::number(interaction_count_) +
               " | Notes stored: " + QString::number(static_cast<int>(notes_.size())) +
               " | " + QString::fromStdString(tool_info.output) + ".";
    }

    if (lowered == "time" || lowered.contains("what time") || lowered.contains("current time")) {
        const auto result = tools_.now_time();
        return QString::fromStdString(result.output);
    }

    if (lowered == "summarize" || lowered == "summarize that" || lowered == "summarize this") {
        if (last_user_message_.isEmpty()) {
            return "I don’t have prior context yet. Tell me something first, then ask me to summarize.";
        }
        return "Summary of your previous message: \"" + last_user_message_ + "\".";
    }

    // Weather: live conditions from wttr.in (free, no key). The local model
    // has no live data and used to apologise ("check a weather app") instead
    // of answering. Set CODEBEAT_WEATHER_LOCATION in .env for a fixed town;
    // unset uses wttr.in's IP-based lookup.
    if ((lowered.contains(QStringLiteral("weather")) || lowered.contains(QStringLiteral("whether"))) &&
        (lowered.contains(QStringLiteral("today")) || lowered.contains(QStringLiteral("tomorrow")) ||
         lowered.contains(QStringLiteral("like")) || lowered.contains(QStringLiteral("outside")) ||
         lowered.contains(QStringLiteral("forecast")) || lowered.contains(QStringLiteral("temperature")) ||
         lowered.contains(QStringLiteral("rain")))) {
        const bool tomorrow = lowered.contains(QStringLiteral("tomorrow"));
        const QString loc = qEnvironmentVariable("CODEBEAT_WEATHER_LOCATION").trimmed();
        const QString url = QStringLiteral("https://wttr.in/%1?format=j1")
                                .arg(QString::fromUtf8(QUrl::toPercentEncoding(loc)));
        QProcess proc;
        proc.start(QStringLiteral("curl"),
                   {QStringLiteral("--silent"), QStringLiteral("--fail"),
                    QStringLiteral("--max-time"), QStringLiteral("8"), url});
        const auto jsonStr = [](const QJsonValue& v) -> QString {
            if (v.isString()) {
                return v.toString();
            }
            if (v.isDouble()) {
                return QString::number(v.toDouble());
            }
            return {};
        };
        if (proc.waitForFinished(9000) && proc.exitCode() == 0) {
            const auto doc = QJsonDocument::fromJson(proc.readAllStandardOutput());
            const auto root = doc.object();
            const auto current = root.value(QStringLiteral("current_condition")).toArray();
            const auto areas = root.value(QStringLiteral("nearest_area")).toArray();
            if (!current.isEmpty() && current.at(0).isObject()) {
                const auto cur = current.at(0).toObject();
                const auto descArr = cur.value(QStringLiteral("weatherDesc")).toArray();
                const QString desc = descArr.isEmpty() ? QStringLiteral("conditions unknown")
                                                       : jsonStr(descArr.at(0).toObject().value(QStringLiteral("value")));
                QString area = QStringLiteral("your area");
                if (!areas.isEmpty() && areas.at(0).isObject()) {
                    const auto areaArr = areas.at(0).toObject().value(QStringLiteral("areaName")).toArray();
                    if (!areaArr.isEmpty()) {
                        area = jsonStr(areaArr.at(0).toObject().value(QStringLiteral("value")));
                    }
                }
                QString reply = QStringLiteral("In %1: %2 degrees (feels like %3), %4. Humidity %5%, wind %6 km/h.")
                                    .arg(area,
                                         jsonStr(cur.value(QStringLiteral("temp_C"))),
                                         jsonStr(cur.value(QStringLiteral("FeelsLikeC"))),
                                         desc,
                                         jsonStr(cur.value(QStringLiteral("humidity"))),
                                         jsonStr(cur.value(QStringLiteral("windspeedKmph"))));
                if (tomorrow) {
                    const auto days = root.value(QStringLiteral("weather")).toArray();
                    if (days.size() > 1 && days.at(1).isObject()) {
                        const auto day = days.at(1).toObject();
                        reply += QStringLiteral(" Tomorrow: high %1 degrees, low %2 degrees.")
                                     .arg(jsonStr(day.value(QStringLiteral("maxtempC"))),
                                          jsonStr(day.value(QStringLiteral("mintempC"))));
                    }
                }
                return reply;
            }
        }
        return QStringLiteral("I couldn't reach the weather service just now, Sir. "
                              "You can check wttr.in, or set CODEBEAT_WEATHER_LOCATION in .env to your town.");
    }

    {
        // Pure greetings / small talk get instant Jarvis answers. The OLD
        // startsWith("hi"/"hello"/"hey") check swallowed whole questions
        // ("hello tell me about X" -> greeting only), and "good morning"
        // fell through to the LLM, which answered without addressing Sir.
        QString pure = lowered;
        pure.replace(QRegularExpression(R"([\p{P}\s]+)"), QStringLiteral(" "));
        pure = pure.trimmed();
        if (pure.endsWith(QStringLiteral(" codebeat"))) {
            pure = pure.left(pure.size() - 9).trimmed();
        }
        if (pure == QStringLiteral("codebeat")) {
            pure.clear();
        }
        const int hour = QTime::currentTime().hour();
        const QString timeGreeting = hour < 12 ? QStringLiteral("Good morning")
                                     : hour < 17 ? QStringLiteral("Good afternoon")
                                                 : QStringLiteral("Good evening");
        if (pure == QStringLiteral("hi") || pure == QStringLiteral("hello") ||
            pure == QStringLiteral("hey") || pure == QStringLiteral("hi there") ||
            pure == QStringLiteral("hello there") || pure == QStringLiteral("good morning") ||
            pure == QStringLiteral("good afternoon") || pure == QStringLiteral("good evening")) {
            return QStringLiteral("%1, Sir. All systems nominal — how can I help?").arg(timeGreeting);
        }
        if (pure == QStringLiteral("how are you") || pure == QStringLiteral("how are you today") ||
            pure == QStringLiteral("how is it going") || pure == QStringLiteral("how do you feel") ||
            pure == QStringLiteral("how are things")) {
            return QStringLiteral("Very well, thank you, Sir. All systems are running smoothly and I'm at your service. How can I help?");
        }
    }

    if (lowered == "thanks" || lowered == "thank you" || lowered == "thx") {
        return "Always. Keep going — we’re making great progress.";
    }

    if (lowered.startsWith("worklog")) {
        handled = true;
        const QString wlPath = codebeatRootDir() + "/data/processed/worklog.jsonl";
        if (lowered == "worklog on") {
            worklogEnabled_ = true;
            persistEnvValue(QStringLiteral("CODEBEAT_WORKLOG"), QStringLiteral("1"));
            lastWorklogSecs_ = 0;
            return QStringLiteral("Screen worklog enabled, Sir. I'll journal your active window every 5 minutes — local only, clearable any time.");
        }
        if (lowered == "worklog off") {
            worklogEnabled_ = false;
            persistEnvValue(QStringLiteral("CODEBEAT_WORKLOG"), QStringLiteral("0"));
            return QStringLiteral("Screen worklog disabled, Sir.");
        }
        if (lowered == "worklog clear") {
            QFile::remove(wlPath);
            QMetaObject::invokeMethod(this, [this]() { refreshWorklogPanel(); }, Qt::QueuedConnection);
            return QStringLiteral("Screen worklog cleared, Sir.");
        }
        int todayCount = 0;
        int totalCount = 0;
        QFile wf(wlPath);
        if (wf.open(QIODevice::ReadOnly | QIODevice::Text)) {
            const QDate today = QDate::currentDate();
            for (const auto& line : QString::fromUtf8(wf.readAll()).split('\n', Qt::SkipEmptyParts)) {
                QJsonParseError perr;
                const auto entry = QJsonDocument::fromJson(line.toUtf8(), &perr).object();
                ++totalCount;
                if (QDateTime::fromString(entry.value(QStringLiteral("ts")).toString(), Qt::ISODate).date() == today) {
                    ++todayCount;
                }
            }
        }
        return QStringLiteral("Screen worklog: %1 (%2 entries today, %3 total). Journal: data/processed/worklog.jsonl")
            .arg(worklogEnabled_ ? QStringLiteral("ON") : QStringLiteral("OFF"))
            .arg(todayCount)
            .arg(totalCount);
    }

    if (lowered == "explain clipboard" || lowered == "explain copied text" || lowered == "explain clipboard content") {
        handled = true;
        const QString clip = lastClipboardText_.trimmed();
        if (clip.isEmpty()) {
            return "Clipboard is empty, Sir — copy some text or code first.";
        }
        const QString r = ollamaChatWithTools(QStringLiteral("Explain this copied content clearly and helpfully, in detail:\n\n") + clip.left(6000));
        return r.isEmpty() ? QStringLiteral("Local AI is off — enable Ollama to explain clipboard content, Sir.") : r;
    }
    if (lowered == "summarize clipboard") {
        handled = true;
        const QString clip = lastClipboardText_.trimmed();
        if (clip.isEmpty()) {
            return "Clipboard is empty, Sir — copy some text first.";
        }
        const QString r = ollamaChatWithTools(QStringLiteral("Summarize this copied content clearly and concisely:\n\n") + clip.left(6000));
        return r.isEmpty() ? QStringLiteral("Local AI is off — enable Ollama to summarize clipboard content, Sir.") : r;
    }
    if (lowered == "make a task from this" || lowered == "task from clipboard" || lowered == "clipboard to task") {
        handled = true;
        const QString clip = lastClipboardText_.trimmed();
        if (clip.isEmpty()) {
            return "Clipboard is empty, Sir — copy the task text first.";
        }
        QString firstLine = clip.section(QLatin1Char('\n'), 0, 0).trimmed();
        if (firstLine.size() > 80) {
            firstLine = firstLine.left(77) + QStringLiteral("…");
        }
        const qint64 due = QDateTime(QDate::currentDate().addDays(1), QTime(9, 0)).toSecsSinceEpoch();
        reminders_.push_back({firstLine, due, false});
        saveReminders();
        QMetaObject::invokeMethod(this, [this]() { refreshTasksPanel(); }, Qt::QueuedConnection);
        pushNotification(QStringLiteral("Task created from clipboard"));
        return QStringLiteral("Task created for tomorrow 09:00: ") + firstLine;
    }
    if (lowered == "search clipboard") {
        handled = true;
        const QString clip = lastClipboardText_.trimmed();
        if (clip.isEmpty()) {
            return "Clipboard is empty, Sir — copy something to search for first.";
        }
        const QString q = clip.section(QLatin1Char('\n'), 0, 0).trimmed().left(100).replace(QLatin1Char(' '), QLatin1Char('+'));
        QProcess::startDetached("xdg-open", {"https://www.google.com/search?q=" + q});
        return "Searching the web for your clipboard text, Sir.";
    }

    if (ollama_enabled_) {
        const auto localReply = ollamaChatWithTools(text);
        if (!localReply.isEmpty()) {
            return localReply;
        }
    }

    return "Understood. My take: " + text + "\nIf you want, I can break that into concrete next steps.";
}

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    ensureKnowledgeLoaded();
    ensureVenvLaunchers();
    loadSafetyPolicy();
    loadWakeAliases();

    // Continuous voice standby (Jarvis-style): ON by default once unlocked.
    // CODEBEAT_VOICE_STANDBY=0 disables it entirely; =1 also arms it
    // immediately at startup (before the splash finishes) — used for
    // headless/testing launches where there is no interactive unlock.
    {
        bool ok = false;
        const int v = qEnvironmentVariableIntValue("CODEBEAT_VOICE_STANDBY", &ok);
        voice_standby_explicit_ = ok;
        standby_listening_enabled_ = ok ? (v != 0) : true;
    }
    standbyQueueTimer_ = new QTimer(this);
    standbyQueueTimer_->setInterval(700);
    QObject::connect(standbyQueueTimer_, &QTimer::timeout, this, [this]() { drainStandbyQueue(); });
    bool ollamaEnabledOk = false;
    const auto ollamaEnabledRaw = qEnvironmentVariableIntValue("CODEBEAT_OLLAMA_ENABLED", &ollamaEnabledOk);
    ollama_enabled_ = ollamaEnabledOk && (ollamaEnabledRaw != 0);
    const auto ollamaBaseUrl = qEnvironmentVariable("CODEBEAT_OLLAMA_BASE_URL");
    if (!ollamaBaseUrl.isEmpty()) {
        ollama_base_url_ = ollamaBaseUrl;
    }
    const auto ollamaModel = qEnvironmentVariable("CODEBEAT_OLLAMA_MODEL");
    if (!ollamaModel.isEmpty()) {
        ollama_model_ = ollamaModel;
    }
    bool voiceOutputOk = false;
    const auto voiceOutputRaw = qEnvironmentVariableIntValue("CODEBEAT_VOICE_OUTPUT", &voiceOutputOk);
    voice_output_enabled_ = !voiceOutputOk || voiceOutputRaw != 0;

    const auto ttsEngine = qEnvironmentVariable("CODEBEAT_TTS_ENGINE").trimmed().toLower();
    if (!ttsEngine.isEmpty()) {
        tts_engine_ = ttsEngine;
    }

    const auto ttsVoice = qEnvironmentVariable("CODEBEAT_TTS_VOICE").trimmed();
    if (!ttsVoice.isEmpty()) {
        tts_voice_ = ttsVoice;
    }

    const auto ttsPiperModel = qEnvironmentVariable("CODEBEAT_TTS_PIPER_MODEL").trimmed();
    if (!ttsPiperModel.isEmpty()) {
        tts_piper_model_path_ = ttsPiperModel;
    } else {
        // Default neural voice: bundled Piper model (British male, Jarvis-like).
        // scripts/ or models/ layout: <root>/models/piper/en_GB-alan-medium.onnx
        const QString bundled =
            codebeatRootDir() + QStringLiteral("/models/piper/en_GB-alan-medium.onnx");
        if (QFileInfo::exists(bundled)) {
            tts_piper_model_path_ = bundled;
        }
    }

    const auto ttsStyle = qEnvironmentVariable("CODEBEAT_TTS_STYLE").trimmed();
    if (!ttsStyle.isEmpty()) {
        applyTtsStyle(ttsStyle);
    }

    bool ttsRateOk = false;
    const auto ttsRateRaw = qEnvironmentVariableIntValue("CODEBEAT_TTS_RATE", &ttsRateOk);
    if (ttsRateOk) {
        tts_rate_ = std::clamp(ttsRateRaw, 80, 260);
    }

    bool ttsPitchOk = false;
    const auto ttsPitchRaw = qEnvironmentVariableIntValue("CODEBEAT_TTS_PITCH", &ttsPitchOk);
    if (ttsPitchOk) {
        tts_pitch_ = std::clamp(ttsPitchRaw, 0, 99);
    }

    bool ttsSpeakerOk = false;
    const auto ttsSpeakerRaw = qEnvironmentVariableIntValue("CODEBEAT_TTS_PIPER_SPEAKER", &ttsSpeakerOk);
    if (ttsSpeakerOk) {
        tts_piper_speaker_ = std::clamp(ttsSpeakerRaw, -1, 999);
    }

    bool ttsMaxCharsOk = false;
    const auto ttsMaxCharsRaw = qEnvironmentVariableIntValue("CODEBEAT_TTS_MAX_CHARS", &ttsMaxCharsOk);
    if (ttsMaxCharsOk) {
        tts_max_chars_ = std::clamp(ttsMaxCharsRaw, 120, 1200);
    }

    bool ttsChunkCharsOk = false;
    const auto ttsChunkCharsRaw = qEnvironmentVariableIntValue("CODEBEAT_TTS_CHUNK_CHARS", &ttsChunkCharsOk);
    if (ttsChunkCharsOk) {
        tts_chunk_chars_ = std::clamp(ttsChunkCharsRaw, 80, 320);
    }

    bool ttsPauseOk = false;
    const auto ttsPauseRaw = qEnvironmentVariableIntValue("CODEBEAT_TTS_PAUSE_MS", &ttsPauseOk);
    if (ttsPauseOk) {
        tts_pause_ms_ = std::clamp(ttsPauseRaw, 0, 400);
    }

    auto_refresh_timer_ = new QTimer(this);
    auto_refresh_timer_->setInterval(auto_refresh_interval_ms_);
    QObject::connect(auto_refresh_timer_, &QTimer::timeout, this, [this]() {
        if (auto_refresh_enabled_) {
            refreshUiNow();
        }
    });

    reminder_timer_ = new QTimer(this);
    reminder_timer_->setInterval(30000);
    QObject::connect(reminder_timer_, &QTimer::timeout, this, [this]() {
        checkReminders();
    });
    reminder_timer_->start();

    workflowTimer_ = new QTimer(this);
    workflowTimer_->setInterval(30000);
    QObject::connect(workflowTimer_, &QTimer::timeout, this, [this]() { onWorkflowTimerTick(); });
    workflowTimer_->start();

    downloadWatcher_ = new QFileSystemWatcher(this);
    QObject::connect(downloadWatcher_, &QFileSystemWatcher::directoryChanged, this,
                     [this](const QString& dirPath) {
                         QSet<QString> current;
                         for (const auto& info : QDir(dirPath).entryInfoList(QDir::Files)) {
                             current.insert(info.absoluteFilePath());
                         }
                         for (const auto& path : current) {
                             if (knownDownloadFiles_.contains(path)) {
                                 continue;
                             }
                             for (const auto& def : customWorkflows_) {
                                 if (!def.enabled || def.triggerType != QStringLiteral("file_watch")) {
                                     continue;
                                 }
                                 const QString watched = def.triggerParam.isEmpty()
                                     ? QDir::homePath() + QStringLiteral("/Downloads")
                                     : def.triggerParam;
                                 if (QDir(watched).absolutePath() == QDir(dirPath).absolutePath()) {
                                     executeCustomWorkflow(def, path);
                                 }
                             }
                         }
                         knownDownloadFiles_ = current;
                     });
    loadCustomWorkflows();
    {
        bool ok = false;
        const int v = qEnvironmentVariableIntValue("CODEBEAT_WORKLOG", &ok);
        worklogEnabled_ = ok && v != 0;
    }
    worklogTimer_ = new QTimer(this);
    worklogTimer_->setInterval(30000);
    QObject::connect(worklogTimer_, &QTimer::timeout, this, [this]() {
        if (!worklogEnabled_ || worklogCaptureInProgress_) {
            return;
        }
        const qint64 now = QDateTime::currentSecsSinceEpoch();
        if (now - lastWorklogSecs_ >= 300) {
            lastWorklogSecs_ = now;
            captureWorklogEntry();
        }
    });
    worklogTimer_->start();
    if (qEnvironmentVariable("CODEBEAT_SYNC_ENABLED").trimmed() != QStringLiteral("0")) {
        startSyncServer();
    }
    focusMode_ = qEnvironmentVariable("CODEBEAT_FOCUS_MODE").trimmed() == QStringLiteral("1");
    lastUserActivitySecs_ = QDateTime::currentSecsSinceEpoch();
    briefingTimer_ = new QTimer(this);
    briefingTimer_->setInterval(30000);
    QObject::connect(briefingTimer_, &QTimer::timeout, this, &MainWindow::checkScheduledBriefings);
    briefingTimer_->start();
    QTimer::singleShot(30000, this, [this]() {
        if (!QFileInfo::exists(codebeatRootDir() + "/data/processed/semantic_index.json")) {
            rebuildSemanticIndex();
        }
    });
    loadReminders();
    buildDashboardUi();
    loadChat();
    if (voice_standby_explicit_ && standby_listening_enabled_) {
        setStandbyListening(true);
    }
    requestVoiceRoleBadgeRefresh();
}

MainWindow::ResizeEdge MainWindow::resizeEdgeAt(const QPoint& pos) const {
    constexpr int kMargin = 6;
    const bool left = pos.x() <= kMargin;
    const bool right = pos.x() >= width() - kMargin;
    const bool top = pos.y() <= kMargin;
    const bool bottom = pos.y() >= height() - kMargin;
    if (top && left) return ResizeEdge::TopLeft;
    if (top && right) return ResizeEdge::TopRight;
    if (bottom && left) return ResizeEdge::BottomLeft;
    if (bottom && right) return ResizeEdge::BottomRight;
    if (left) return ResizeEdge::Left;
    if (right) return ResizeEdge::Right;
    if (top) return ResizeEdge::Top;
    if (bottom) return ResizeEdge::Bottom;
    return ResizeEdge::None;
}

void MainWindow::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        const auto edge = resizeEdgeAt(event->pos());
        if (edge != ResizeEdge::None) {
            activeResizeEdge_ = edge;
            resizeStartGlobalPos_ = event->globalPosition().toPoint();
            resizeStartGeometry_ = geometry();
        }
    }
    QMainWindow::mousePressEvent(event);
}

void MainWindow::mouseMoveEvent(QMouseEvent* event) {
    if (activeResizeEdge_ != ResizeEdge::None && (event->buttons() & Qt::LeftButton)) {
        const QPoint delta = event->globalPosition().toPoint() - resizeStartGlobalPos_;
        QRect g = resizeStartGeometry_;
        switch (activeResizeEdge_) {
            case ResizeEdge::Left: g.setLeft(g.left() + delta.x()); break;
            case ResizeEdge::Right: g.setRight(g.right() + delta.x()); break;
            case ResizeEdge::Top: g.setTop(g.top() + delta.y()); break;
            case ResizeEdge::Bottom: g.setBottom(g.bottom() + delta.y()); break;
            case ResizeEdge::TopLeft: g.setTopLeft(g.topLeft() + delta); break;
            case ResizeEdge::TopRight: g.setTopRight(g.topRight() + delta); break;
            case ResizeEdge::BottomLeft: g.setBottomLeft(g.bottomLeft() + delta); break;
            case ResizeEdge::BottomRight: g.setBottomRight(g.bottomRight() + delta); break;
            default: break;
        }
        const int minW = std::max(minimumWidth(), 900);
        const int minH = std::max(minimumHeight(), 600);
        if (g.width() >= minW && g.height() >= minH) {
            setGeometry(g);
        }
    } else {
        switch (resizeEdgeAt(event->pos())) {
            case ResizeEdge::Left:
            case ResizeEdge::Right: setCursor(Qt::SizeHorCursor); break;
            case ResizeEdge::Top:
            case ResizeEdge::Bottom: setCursor(Qt::SizeVerCursor); break;
            case ResizeEdge::TopLeft:
            case ResizeEdge::BottomRight: setCursor(Qt::SizeFDiagCursor); break;
            case ResizeEdge::TopRight:
            case ResizeEdge::BottomLeft: setCursor(Qt::SizeBDiagCursor); break;
            default: unsetCursor(); break;
        }
    }
    QMainWindow::mouseMoveEvent(event);
}

void MainWindow::mouseReleaseEvent(QMouseEvent* event) {
    activeResizeEdge_ = ResizeEdge::None;
    QMainWindow::mouseReleaseEvent(event);
}

void MainWindow::resizeEvent(QResizeEvent* event) {
    QMainWindow::resizeEvent(event);
    if (homeBackdrop_ != nullptr && centerCol_ != nullptr) {
        homeBackdrop_->setGeometry(centerCol_->rect());
        homeBackdrop_->lower();
    }
}

void MainWindow::runWorkflowById(const QString& id) {
    static const QMap<QString, QString> workflowLabels = {
        {"start_coding", "Start Coding Session"}, {"daily_check", "Daily System Check"},
        {"security_scan", "Security Scan"}, {"backup_workspace", "Backup Workspace"},
    };
    pushNotification("Workflow ran: " + workflowLabels.value(id, id));
    if (id == "start_coding") {
        runQuickAction("open vs code");
        runQuickAction("open chrome");
        runQuickAction("open terminal");
    } else if (id == "daily_check") {
        runQuickAction("check battery");
        runQuickAction("show running processes");
        runQuickAction("status");
    } else if (id == "security_scan") {
        chatView_->append("<span style='color: #ff6b9d; font-weight: bold;'>[Security Scan]</span>");
        chatView_->append(safetySummary().toHtmlEscaped());
    } else if (id == "backup_workspace") {
        const QDir root(codebeatRootDir());
        const QString stamp = QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss");
        const QString backupDir = root.absoluteFilePath("data/backups/" + stamp);
        QDir().mkpath(backupDir);
        int copied = 0;
        for (const QString& rel : {"data/processed/reminders.json", "data/raw/plugins/commands.json", ".env"}) {
            const QString src = root.absoluteFilePath(rel);
            if (QFile::exists(src)) {
                QFile::copy(src, backupDir + "/" + QFileInfo(rel).fileName());
                ++copied;
            }
        }
        chatView_->append("<span style='color: #ff6b9d; font-weight: bold;'>[Backup Workspace]</span>");
        chatView_->append(QString("Copied %1 file(s) to %2").arg(copied).arg(backupDir).toHtmlEscaped());
    }
}

void MainWindow::loadCustomWorkflows() {
    customWorkflows_.clear();
    QFile f(codebeatRootDir() + "/data/processed/workflows_custom.json");
    if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QJsonParseError err;
        const auto doc = QJsonDocument::fromJson(f.readAll(), &err);
        if (err.error == QJsonParseError::NoError && doc.isArray()) {
            for (const auto& v : doc.array()) {
                const auto o = v.toObject();
                CustomWorkflowDef def;
                def.id = o.value(QStringLiteral("id")).toString();
                def.name = o.value(QStringLiteral("name")).toString();
                def.triggerType = o.value(QStringLiteral("triggerType")).toString(QStringLiteral("manual"));
                def.triggerParam = o.value(QStringLiteral("triggerParam")).toString();
                def.actionType = o.value(QStringLiteral("actionType")).toString(QStringLiteral("speak"));
                def.actionParam = o.value(QStringLiteral("actionParam")).toString();
                def.enabled = o.value(QStringLiteral("enabled")).toBool(true);
                if (!def.id.isEmpty()) {
                    customWorkflows_.append(def);
                }
            }
        }
    }
    refreshCustomFileWatchers();
}

void MainWindow::saveCustomWorkflows() const {
    QJsonArray arr;
    for (const auto& def : customWorkflows_) {
        QJsonObject o;
        o.insert(QStringLiteral("id"), def.id);
        o.insert(QStringLiteral("name"), def.name);
        o.insert(QStringLiteral("triggerType"), def.triggerType);
        o.insert(QStringLiteral("triggerParam"), def.triggerParam);
        o.insert(QStringLiteral("actionType"), def.actionType);
        o.insert(QStringLiteral("actionParam"), def.actionParam);
        o.insert(QStringLiteral("enabled"), def.enabled);
        arr.append(o);
    }
    const QString path = codebeatRootDir() + "/data/processed/workflows_custom.json";
    QDir().mkpath(codebeatRootDir() + "/data/processed");
    QSaveFile f(path);
    if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        f.write(QJsonDocument(arr).toJson(QJsonDocument::Indented));
        f.commit();
    }
}

void MainWindow::refreshCustomFileWatchers() {
    if (downloadWatcher_ == nullptr) {
        return;
    }
    downloadWatcher_->removePaths(downloadWatcher_->directories());
    knownDownloadFiles_.clear();
    for (const auto& def : customWorkflows_) {
        if (!def.enabled || def.triggerType != QStringLiteral("file_watch")) {
            continue;
        }
        const QString dirPath = def.triggerParam.isEmpty()
            ? QDir::homePath() + QStringLiteral("/Downloads")
            : def.triggerParam;
        if (QDir(dirPath).exists()) {
            downloadWatcher_->addPath(dirPath);
            for (const auto& info : QDir(dirPath).entryInfoList(QDir::Files)) {
                knownDownloadFiles_.insert(info.absoluteFilePath());
            }
        }
    }
}

void MainWindow::refreshWorkflowBuilder() {
    if (workflowBuilderPanel_ != nullptr) {
        workflowBuilderPanel_->setWorkflows(customWorkflows_);
    }
}

void MainWindow::executeCustomWorkflow(const CustomWorkflowDef& def, const QString& filePath) {
    const QString param = QString(def.actionParam).replace(QStringLiteral("{file}"), filePath);
    if (def.actionType == QStringLiteral("open_app")) {
        runQuickAction(QStringLiteral("open ") + param);
    } else if (def.actionType == QStringLiteral("speak")) {
        speakText(param);
    } else if (def.actionType == QStringLiteral("remind")) {
        reminders_.push_back({param, QDateTime::currentSecsSinceEpoch(), false});
        saveReminders();
        refreshTasksPanel();
        speakText(QStringLiteral("Reminder, Sir: ") + param);
    } else if (def.actionType == QStringLiteral("run_command")) {
        bool needsConfirm = false;
        if (!isCommandAllowed(param, needsConfirm) || needsConfirm) {
            pushNotification(QStringLiteral("Workflow '%1' blocked: command needs confirmation").arg(def.name));
            return;
        }
        QProcess::startDetached("/bin/sh", {"-c", param});
    } else if (def.actionType == QStringLiteral("open_url")) {
        QProcess::startDetached("xdg-open", {param});
    }
    pushNotification(QStringLiteral("Workflow ran: ") + def.name);
}

void MainWindow::onWorkflowTimerTick() {
    if (!workflowLastRunLoaded_) {
        workflowLastRunLoaded_ = true;
        workflowLastRun_ = loadProfile().value(QStringLiteral("workflow_last_run")).toObject();
    }
    const QDateTime now = QDateTime::currentDateTime();
    const QString todayStr = now.date().toString(Qt::ISODate);
    auto markRun = [&](const QString& key) {
        workflowLastRun_.insert(key, todayStr);
        auto prof = loadProfile();
        prof.insert(QStringLiteral("workflow_last_run"), workflowLastRun_);
        saveProfile(prof);
    };
    auto dueToday = [&](const QString& key, const QTime& at, bool weeklyMonday) {
        if (weeklyMonday && now.date().dayOfWeek() != 1) {
            return false;
        }
        if (now.time() < at) {
            return false;
        }
        return workflowLastRun_.value(key).toString() != todayStr;
    };

    struct BuiltinSchedule {
        const char* id;
        QTime at;
        bool weeklyMonday;
    };
    const BuiltinSchedule builtins[] = {
        {"daily_check", QTime(9, 0), false},
        {"security_scan", QTime(9, 0), true},
        {"backup_workspace", QTime(18, 0), false},
    };
    for (const auto& b : builtins) {
        if (workflowsPanel_ != nullptr && workflowsPanel_->isWorkflowEnabled(QString::fromLatin1(b.id)) &&
            dueToday(QString::fromLatin1(b.id), b.at, b.weeklyMonday)) {
            runWorkflowById(QString::fromLatin1(b.id));
            markRun(QString::fromLatin1(b.id));
        }
    }

    for (const auto& def : customWorkflows_) {
        if (!def.enabled || def.triggerType != QStringLiteral("schedule_daily")) {
            continue;
        }
        const QTime at = QTime::fromString(def.triggerParam, QStringLiteral("HH:mm"));
        if (!at.isValid()) {
            continue;
        }
        const QString key = QStringLiteral("custom:") + def.id;
        if (dueToday(key, at, false)) {
            executeCustomWorkflow(def);
            markRun(key);
        }
    }
}


void MainWindow::buildDashboardUi() {
    using namespace codebeat::dashboard::theme;

    setWindowFlag(Qt::FramelessWindowHint);
    setMinimumSize(1180, 760);
    setMouseTracking(true);
    setStyleSheet(QString("QMainWindow { background-color: %1; } QWidget#dashboardRoot { background-color: %1; }")
                      .arg(kBgApp));

    constexpr int kFrameMargin = 5;

    auto* central = new QWidget(this);
    central->setObjectName("dashboardRoot");
    auto* outer = new QVBoxLayout(central);
    outer->setContentsMargins(kFrameMargin, kFrameMargin, kFrameMargin, kFrameMargin);
    outer->setSpacing(0);

    titleBar_ = new TitleBar(central);
    outer->addWidget(titleBar_);
    titleBar_->setOwnerName(ownerDisplayName());

    // statStrip_ = new StatStrip(central);
    // outer->addWidget(statStrip_);

    auto* body = new QWidget(central);
    auto* bodyLayout = new QHBoxLayout(body);
    bodyLayout->setContentsMargins(0, 0, 0, 0);
    bodyLayout->setSpacing(0);

    navSidebar_ = new NavSidebar(body);
    bodyLayout->addWidget(navSidebar_);
    voiceButton_ = navSidebar_->voiceCircleButton();

    auto* centerCol = new QWidget(body);
    centerCol_ = centerCol;
    centerCol->setStyleSheet(QStringLiteral("QWidget { background: transparent; }"));
    // Fantasy landscape backdrop behind the centre column (mockup home).
    homeBackdrop_ = new HomeBackdrop(centerCol);
    {
        const QString sceneKey = qEnvironmentVariable("CODEBEAT_THEME_SCENE").trimmed().toLower();
        const int sceneIdx = sceneKey == QStringLiteral("day") ? 1
            : sceneKey == QStringLiteral("night") ? 2
            : sceneKey == QStringLiteral("aurora") ? 3 : 0;
        homeBackdrop_->setScene(sceneIdx);
    }
    centerCol->installEventFilter(this);  // keep backdrop sized to the column
    auto* centerLayout = new QVBoxLayout(centerCol);
    centerLayout->setContentsMargins(12, 10, 12, 10);
    centerLayout->setSpacing(10);

    // Workspace tab strip
    auto* tabBarRow = new QHBoxLayout();
    workspaceTabBar_ = new QTabBar(centerCol);
    for (const auto& label : {"AI Home", "Terminal", "Editor", "Files", "Monitor", "Workflows", "Browser", "Charts", "+"}) {
        workspaceTabBar_->addTab(label);
    }
    workspaceTabBar_->setExpanding(false);
    workspaceTabBar_->setDrawBase(false);
    workspaceTabBar_->setUsesScrollButtons(true);
    workspaceTabBar_->setStyleSheet(
        QString("QTabBar::tab {"
                "  background-color: transparent;"
                "  color: %1;"
                "  padding: 6px 14px;"
                "  font-family: 'Segoe UI';"
                "  font-size: 12px;"
                "  border: none;"
                "  border-bottom: 2px solid transparent;"
                "}"
                "QTabBar::tab:selected { color: %2; border-bottom: 2px solid %2; font-weight: 600; }"
                "QTabBar::tab:hover { color: %2; }")
            .arg(kTextSecondary, kAccentCyan));
    tabBarRow->addWidget(workspaceTabBar_);
    tabBarRow->addStretch();

    // Collapses the Quick Actions / Workflows / Plugins / Models row so the
    // workspace (and with it the chat transcript) can use the full height.
    auto* panelsToggleBtn = new QToolButton(centerCol);
    panelsToggleBtn->setText("Panels");
    panelsToggleBtn->setCheckable(true);
    panelsToggleBtn->setChecked(true);
    panelsToggleBtn->setCursor(Qt::PointingHandCursor);
    panelsToggleBtn->setToolTip("Show or hide the Quick Actions / Workflows / Plugins / Models panels");
    panelsToggleBtn->setStyleSheet(
        QString("QToolButton {"
                "  background-color: %1;"
                "  color: %2;"
                "  border: 1px solid %3;"
                "  border-radius: 8px;"
                "  padding: 4px 10px;"
                "  font-family: 'Segoe UI';"
                "  font-size: 11px;"
                "}"
                "QToolButton:hover { border: 1px solid %4; }")
            .arg(kBgInset, kTextSecondary, kBorder, kAccentCyan));
    tabBarRow->addWidget(panelsToggleBtn);

    auto* workspaceSettingsBtn = new QToolButton(centerCol);
    workspaceSettingsBtn->setIcon(themedIcon("preferences-system", QStyle::SP_FileDialogDetailedView));
    workspaceSettingsBtn->setStyleSheet("QToolButton { background: transparent; border: none; }");
    tabBarRow->addWidget(workspaceSettingsBtn);
    centerLayout->addLayout(tabBarRow);

    // The mockup navigates purely from the sidebar: the workspace tab strip
    // (and its Panels/settings buttons) stays wired programmatically via
    // setCurrentIndex() but is not drawn.
    workspaceTabBar_->setVisible(false);
    panelsToggleBtn->setVisible(false);
    workspaceSettingsBtn->setVisible(false);

    workspaceStack_ = new QStackedWidget(centerCol);
    workspaceStack_->setStyleSheet(QStringLiteral("QStackedWidget { background: transparent; }"));
    centerLayout->addWidget(workspaceStack_, 1);

    QWidget* workflowsPageHost = nullptr;
    QVBoxLayout* workflowsPageLayout = nullptr;
    QWidget* pluginsPageHost = nullptr;
    QVBoxLayout* pluginsPageLayout = nullptr;

    // --- AI Home page (fully functional command center + chat backend) ---
    {
        auto* chatPage = new QWidget(workspaceStack_);
        chatPage->setStyleSheet(QStringLiteral("QWidget { background: transparent; }"));
        auto* chatLayout = new QVBoxLayout(chatPage);
        chatLayout_ = chatLayout;
        chatLayout->setContentsMargins(0, 0, 0, 0);
        chatLayout->setSpacing(8);

        heroFrame_ = new QFrame(chatPage);
        heroFrame_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
        heroFrame_->setStyleSheet(
            "QFrame { background: transparent; border: none; }");
        auto* heroLayout = new QVBoxLayout(heroFrame_);
        heroLayout->setContentsMargins(12, 8, 12, 8);
        heroLayout->setSpacing(6);

        auto* heroTopRow = new QHBoxLayout();
        heroTopRow->setSpacing(10);

        auto* quoteCard = new QFrame(heroFrame_);
        quoteCard->setFixedWidth(252);
        quoteCard->setStyleSheet(
            cardFrame(QColor(kAccentCyan)));
        auto* quoteLayout = new QVBoxLayout(quoteCard);
        quoteLayout->setContentsMargins(14, 10, 14, 10);
        quoteLayout->setSpacing(3);
        heroClockLabel_ = new QLabel(QDateTime::currentDateTime().toString("hh:mm AP"), quoteCard);
        heroClockLabel_->setStyleSheet(
            QString("color: %1; font-family: 'Segoe UI'; font-size: 20px; font-weight: 800; border: none; background: transparent;")
                .arg(kTextPrimary));
        auto* dateLabel = new QLabel(QDateTime::currentDateTime().toString("ddd, MMM d, yyyy"), quoteCard);
        dateLabel->setStyleSheet(QString("color: %1; font-family: 'Segoe UI'; font-size: 10px; border: none; background: transparent;")
                                  .arg(kAccentCyan));
        auto* quoteRow = new QHBoxLayout();
        quoteRow->setSpacing(8);
        auto* quoteIcon = new QLabel(QStringLiteral("♪"), quoteCard);
        quoteIcon->setFixedWidth(20);
        quoteIcon->setStyleSheet(QString("color: %1; font-size: 18px; border: none; background: transparent;")
                                     .arg(kAccentPurple));
        auto* quoteText = new QLabel("Big dreams require\nconsistent actions.", quoteCard);
        quoteText->setStyleSheet(QString("color: %1; font-family: 'Segoe UI'; font-size: 11px; border: none; background: transparent;")
                                  .arg(kTextPrimary));
        quoteRow->addWidget(quoteIcon, 0, Qt::AlignTop);
        quoteRow->addWidget(quoteText, 1);
        {
            auto* timeRow = new QHBoxLayout();
            timeRow->setSpacing(10);
            auto* clockTile = new QLabel(QStringLiteral("◷"), quoteCard);
            clockTile->setFixedSize(36, 36);
            clockTile->setAlignment(Qt::AlignCenter);
            clockTile->setStyleSheet(
                QString("background-color: rgba(56,189,248,36); border: 1px solid rgba(56,189,248,90); border-radius: 18px; color: %1; font-size: 19px;")
                    .arg(kAccentCyan));
            auto* timeBox = new QWidget(quoteCard);
            timeBox->setStyleSheet(QStringLiteral("background: transparent; border: none;"));
            auto* timeBoxLayout = new QVBoxLayout(timeBox);
            timeBoxLayout->setContentsMargins(0, 0, 0, 0);
            timeBoxLayout->setSpacing(0);
            timeBoxLayout->addWidget(heroClockLabel_);
            timeBoxLayout->addWidget(dateLabel);
            timeRow->addWidget(clockTile, 0, Qt::AlignVCenter);
            timeRow->addWidget(timeBox, 1);
            quoteLayout->addLayout(timeRow);
        }
        quoteLayout->addSpacing(4);
        quoteLayout->addLayout(quoteRow);
        heroTopRow->addWidget(quoteCard, 1, Qt::AlignTop);

        heroTopRow->addStretch(2);

        auto* modelsCard = new QFrame(heroFrame_);
        modelsCard->setFixedWidth(264);
        modelsCard->setStyleSheet(
            cardFrame(QColor(kAccentPurple)));
        auto* modelsLayout = new QVBoxLayout(modelsCard);
        modelsLayout->setContentsMargins(12, 9, 12, 9);
        modelsLayout->setSpacing(4);
        const auto modelEntries = model_router_.modelEntries();
        bool anyModelReady = false;
        for (const auto& e : modelEntries) {
            anyModelReady = anyModelReady || e.available;
        }
        auto* modelsTitleRow = new QHBoxLayout();
        auto* modelsTitle = new QLabel("AI MODELS", modelsCard);
        modelsTitle->setStyleSheet(QString("color: %1; font-family: 'Segoe UI'; font-size: 12px; font-weight: 700; border: none; background: transparent;")
                                   .arg(kAccentCyan));
        auto* modelsStatus = new QLabel(anyModelReady ? "● Online" : "● Fallback", modelsCard);
        modelsStatus->setStyleSheet(
            QString("color: %1; font-family: 'Segoe UI'; font-size: 10px; font-weight: 700; border: none; background: transparent;")
                .arg(anyModelReady ? kAccentGreen : kAccentOrange));
        modelsTitleRow->addWidget(modelsTitle);
        modelsTitleRow->addStretch();
        modelsTitleRow->addWidget(modelsStatus);
        modelsLayout->addLayout(modelsTitleRow);
        int shownModels = 0;
        for (const auto& entry : modelEntries) {
            if (shownModels++ >= 4) {
                break;
            }
            auto* row = new QPushButton(modelsCard);
            row->setCursor(Qt::PointingHandCursor);
            row->setStyleSheet(
                "QPushButton { background: transparent; border: none; text-align: left; padding: 2px 0; }"
                "QPushButton:hover { background-color: rgba(56,189,248,26); border-radius: 7px; }");
            auto* rowLayout = new QHBoxLayout(row);
            rowLayout->setContentsMargins(4, 1, 4, 1);
            rowLayout->setSpacing(8);
            auto* dot = new QLabel(row);
            {
                QString glyph = QStringLiteral("●");
                QColor tint(kAccentCyan);
                if (entry.label.contains(QStringLiteral("Coding"))) { glyph = QStringLiteral("</>"); tint = QColor(kAccentCyan); }
                else if (entry.label.contains(QStringLiteral("Chat"))) { glyph = QStringLiteral("💬"); tint = QColor(kAccentPurple); }
                else if (entry.label.contains(QStringLiteral("Reasoning"))) { glyph = QStringLiteral("🧠"); tint = QColor(kAccentGreen); }
                else if (entry.label.contains(QStringLiteral("Fast"))) { glyph = QStringLiteral("⚡"); tint = QColor(kAccentOrange); }
                dot->setText(entry.available ? glyph : QStringLiteral("○"));
                dot->setFixedSize(28, 28);
                dot->setAlignment(Qt::AlignCenter);
                dot->setStyleSheet(
                    QString("background-color: rgba(%1,%2,%3,42); border: 1px solid rgba(%1,%2,%3,95); border-radius: 8px; color: %4; font-size: 11px; font-weight: 700;")
                        .arg(tint.red()).arg(tint.green()).arg(tint.blue())
                        .arg(entry.available ? tint.name() : QString(kTextMuted)));
            }
            auto* textBox = new QWidget(row);
            textBox->setStyleSheet("background: transparent; border: none;");
            auto* textLayout = new QVBoxLayout(textBox);
            textLayout->setContentsMargins(0, 0, 0, 0);
            textLayout->setSpacing(0);
            auto* nameLabel = new QLabel(entry.label, textBox);
            nameLabel->setStyleSheet(QString("color: %1; font-family: 'Segoe UI'; font-size: 11px; font-weight: 600; border: none; background: transparent;")
                                         .arg(kTextPrimary));
            auto* modelLabel = new QLabel(entry.model.isEmpty() ? (entry.available ? QStringLiteral("Ready") : QStringLiteral("Not configured")) : entry.model.left(30), textBox);
            modelLabel->setStyleSheet(QString("color: %1; font-family: 'Segoe UI'; font-size: 9px; border: none; background: transparent;")
                                          .arg(kTextSecondary));
            textLayout->addWidget(nameLabel);
            textLayout->addWidget(modelLabel);
            auto* chevron = new QLabel(QStringLiteral("›"), row);
            chevron->setStyleSheet(QString("color: %1; font-size: 16px; border: none; background: transparent;")
                                       .arg(kTextMuted));
            rowLayout->addWidget(dot, 0, Qt::AlignTop);
            rowLayout->addWidget(textBox, 1);
            rowLayout->addWidget(chevron, 0, Qt::AlignVCenter);
            QObject::connect(row, &QPushButton::clicked, this, [this]() { runQuickAction("ai status"); });
            modelsLayout->addWidget(row);
        }
        heroTopRow->addWidget(modelsCard, 1, Qt::AlignTop);
        heroLayout->addLayout(heroTopRow);

        auto* heroCore = new QWidget(heroFrame_);
        heroCore->setMaximumWidth(920);
        heroCore->setStyleSheet(QStringLiteral("QWidget { background: transparent; }"));
        auto* heroCenterCol = new QVBoxLayout(heroCore);
        heroCenterCol->setContentsMargins(8, 2, 8, 2);
        heroCenterCol->setSpacing(3);
        heroCenterCol->setAlignment(Qt::AlignHCenter);

        // Centrepiece orb (mockup): rotating neon rings + brain mark.
        brainOrb_ = new BrainOrb(heroCore);
        heroCenterCol->addWidget(brainOrb_, 0, Qt::AlignHCenter);

        // Legacy orb frame kept (hidden) as the state/pulse driver object
        // for updateAiHomeSurface(); BrainOrb above is the visible orb.
        aiOrbFrame_ = new QFrame(heroFrame_);
        aiOrbFrame_->setFixedSize(108, 108);
        aiOrbFrame_->setVisible(false);
        aiHomeStateLabel_ = new QLabel(aiOrbFrame_);
        aiHomeStateLabel_->setVisible(false);

        auto* wordmark = new QLabel(
            QStringLiteral("<span style='color:#eaf7ff'>CODE</span><span style='color:#38bdf8'>BEAT</span>"),
            heroCore);
        wordmark->setAlignment(Qt::AlignCenter);
        wordmark->setStyleSheet(
            "font-family: 'Segoe UI'; font-size: 36px; font-weight: 800; border: none; background: transparent;");
        heroCenterCol->addWidget(wordmark);

        auto* tagline = new QLabel(QStringLiteral("Y O U R   A I   C O M P A N I O N"), heroCore);
        tagline->setAlignment(Qt::AlignCenter);
        tagline->setStyleSheet(
            QString("color: %1; font-family: 'Segoe UI'; font-size: 11px; font-weight: 600; border: none; background: transparent;")
                .arg(kAccentCyan));
        heroCenterCol->addWidget(tagline);

        const int hour = QTime::currentTime().hour();
        const QString greetingWord = (hour < 12) ? "Good morning" : (hour < 17) ? "Good afternoon" : "Good evening";
        aiGreetingLabel_ = new QLabel(greetingWord + ", Sir 👋", heroCore);
        aiGreetingLabel_->setAlignment(Qt::AlignCenter);
        aiGreetingLabel_->setStyleSheet(
            QString("color: %1; font-family: 'Segoe UI'; font-size: 20px; font-weight: 800; border: none; background: transparent;")
                .arg(kTextPrimary));
        heroCenterCol->addWidget(aiGreetingLabel_);

        auto* subGreeting = new QLabel(
            QStringLiteral("I'm online and ready. What would you like to do today?"), heroCore);
        subGreeting->setAlignment(Qt::AlignCenter);
        subGreeting->setStyleSheet(
            QString("color: %1; font-family: 'Segoe UI'; font-size: 13px; border: none; background: transparent;")
                .arg(kTextSecondary));
        heroCenterCol->addWidget(subGreeting);

        // Wide glowing prompt pill (mockup's "Ask me anything..." bar).
        // Clicking it focuses the real composer below; the mic button
        // inside starts voice capture directly.
        // Wide glowing composer pill (mockup's "Ask me anything..." bar) —
        // a real QLineEdit: Enter submits through the normal send path and
        // switches to the Chat view; the mic button captures voice.
        auto* heroPrompt = new QLineEdit(heroFrame_);
        heroPrompt->setPlaceholderText(QStringLiteral("Ask me anything..."));
        heroPrompt->setFixedHeight(56);
        heroPrompt->setMinimumWidth(620);
        heroPrompt->setMaximumWidth(840);
        heroPrompt->setTextMargins(38, 0, 54, 0);
        heroPrompt->setStyleSheet(
            "QLineEdit { background-color: rgba(6, 14, 28, 215); border: 1.5px solid #00d8ff; border-radius: 26px; padding: 4px 8px;"
            " color: #e8f6ff; font-family: 'Segoe UI'; font-size: 13px; selection-background-color: #264f78; }"
            "QLineEdit:focus { border: 1.5px solid #66efff; background-color: rgba(10, 24, 44, 225); }"
            "QLineEdit::placeholder { color: #7e93ad; }");
        auto* heroPromptLayout = new QHBoxLayout(heroPrompt);
        heroPromptLayout->setContentsMargins(14, 4, 8, 4);
        heroPromptLayout->setSpacing(10);
        auto* sparkle = new QLabel(QStringLiteral("✦"), heroPrompt);
        sparkle->setStyleSheet(QString("color: %1; font-size: 16px; border: none; background: transparent;").arg(kAccentCyan));
        heroPromptLayout->addWidget(sparkle);
        heroPromptLayout->addStretch();
        auto* heroMicBtn = new QPushButton(QStringLiteral("🎙"), heroPrompt);
        heroMicBtn->setFixedSize(38, 38);
        heroMicBtn->setCursor(Qt::PointingHandCursor);
        heroMicBtn->setToolTip(QStringLiteral("Voice command"));
        heroMicBtn->setStyleSheet(
            "QPushButton { background-color: rgba(2, 132, 199, 180); color: #ffffff; border: 1px solid #38bdf8; border-radius: 19px; font-size: 15px; }"
            "QPushButton:hover { background-color: rgba(2, 160, 220, 210); }");
        QObject::connect(heroMicBtn, &QPushButton::clicked, this, [this]() { startVoiceCapture(); });
        heroPromptLayout->addWidget(heroMicBtn);
        QObject::connect(heroPrompt, &QLineEdit::returnPressed, this, [this, heroPrompt]() {
            const QString text = heroPrompt->text().trimmed();
            if (text.isEmpty()) {
                return;
            }
            heroPrompt->clear();
            input_->setPlainText(text);
            setHeroVisible(false);
            if (navSidebar_ != nullptr) {
                navSidebar_->setActiveItem(QStringLiteral("chat"));
            }
            onSend();
        });
        // Added to heroLayout after the chips row (mockup order).


        heroLayout->addWidget(heroCore, 0, Qt::AlignHCenter);


        auto* statusRow = new QHBoxLayout();
        statusRow->setSpacing(8);
        auto makeStatusChip = [&](const QString& title, QLabel*& valueOut) {
            auto* chip = new QFrame(heroFrame_);
            chip->setStyleSheet(QString("QFrame { background-color: %1; border: 1px solid %2; border-radius: 8px; }")
                                    .arg(kBgInset, kBorder));
            auto* chipLayout = new QVBoxLayout(chip);
            chipLayout->setContentsMargins(10, 4, 10, 4);
            chipLayout->setSpacing(0);
            auto* t = new QLabel(title, chip);
            t->setStyleSheet(mutedLabel());
            valueOut = new QLabel("--", chip);
            valueOut->setStyleSheet(QString("color: %1; font-family: 'Monospace'; font-size: 11px; font-weight: 700; border: none;")
                                    .arg(kTextPrimary));
            chipLayout->addWidget(t);
            chipLayout->addWidget(valueOut);
            chip->setVisible(false);  // values still update; mockup hero has no status chips
            statusRow->addWidget(chip);
        };
        makeStatusChip("Voice", aiVoiceStatusValue_);
        makeStatusChip("AI Models", aiModelStatusValue_);
        makeStatusChip("System", aiSystemStatusValue_);
        heroLayout->addLayout(statusRow);

        auto* heroActions = new QHBoxLayout();
        heroActions->setSpacing(10);
        heroActions->setAlignment(Qt::AlignHCenter);
        auto makeChip = [&](const QString& text, const QString& command) {
            auto* btn = new QPushButton(text, heroFrame_);
            btn->setCursor(Qt::PointingHandCursor);
            btn->setMinimumHeight(42);
            btn->setMinimumWidth(128);
            btn->setStyleSheet(
                "QPushButton { background-color: rgba(8, 24, 46, 215); color: #d9f1ff; border: 1px solid rgba(56,189,248,150); border-radius: 21px; padding: 6px 18px; font-family: 'Segoe UI'; font-size: 12px; font-weight: 600; }"
                "QPushButton:hover { border-color: #38bdf8; color: #ffffff; background-color: rgba(14, 42, 72, 220); }");
            QObject::connect(btn, &QPushButton::clicked, this, [this, command, heroPrompt]() {
                if (command == QStringLiteral("__search__")) {
                    titleBar_->searchInput()->setFocus();
                } else if (command == QStringLiteral("__workflows__")) {
                    workspaceTabBar_->setCurrentIndex(5);
                } else if (command == QStringLiteral("__openapp__")) {
                    heroPrompt->setText(QStringLiteral("open "));
                    heroPrompt->setFocus();
                    heroPrompt->setCursorPosition(heroPrompt->text().size());
                } else if (command == QStringLiteral("__system__")) {
                    workspaceTabBar_->setCurrentIndex(4);
                } else {
                    runQuickAction(command);
                }
            });
            heroActions->addWidget(btn);
            return btn;
        };

        makeChip(QStringLiteral("💻  Code"), QStringLiteral("open vs code"));
        makeChip(QStringLiteral("🔍  Search"), QStringLiteral("__search__"));
        makeChip(QStringLiteral("🔀  Workflows"), QStringLiteral("__workflows__"));
        makeChip(QStringLiteral("📦  Open App"), QStringLiteral("__openapp__"));
        makeChip(QStringLiteral("⚙️  System"), QStringLiteral("__system__"));
        heroLayout->addLayout(heroActions);
        heroLayout->addWidget(heroPrompt, 0, Qt::AlignHCenter);


        // The hero lives inside a scroll area: on a short window it keeps its
        // natural height and scrolls instead of collapsing into overlapping
        // labels, so the chat transcript below always keeps a usable size.
        heroScroll_ = new QScrollArea(chatPage);
        heroScroll_->setWidgetResizable(true);
        heroScroll_->setFrameShape(QFrame::NoFrame);
        heroScroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        heroScroll_->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        heroScroll_->setMinimumHeight(150);
        heroScroll_->setMaximumHeight(780);
        heroScroll_->setStyleSheet(
            "QScrollArea { background: transparent; border: none; }"
            "QScrollArea > QWidget > QWidget { background: transparent; }");
        heroScroll_->setWidget(heroFrame_);
        chatLayout->addWidget(heroScroll_, 1);

        auto* chatSplitLayout = new QHBoxLayout();
        chatSplitLayout->setSpacing(10);
        conversationsPanel_ = new ConversationsPanel(chatPage);
        conversationsPanel_->setVisible(false);  // shown by setHeroVisible(false)
        chatSplitLayout->addWidget(conversationsPanel_);
        QObject::connect(conversationsPanel_, &ConversationsPanel::conversationSelected, this,
                         [this](const QString& id) { switchToConversation(id); });
        QObject::connect(conversationsPanel_, &ConversationsPanel::newChatRequested, this,
                         [this]() { startNewConversation(); });
        QObject::connect(conversationsPanel_, &ConversationsPanel::conversationDeleted, this,
                         [this](const QString& id) { deleteConversationById(id); });
        QObject::connect(conversationsPanel_, &ConversationsPanel::renameRequested, this,
                         [this](const QString& id) { renameConversationById(id); });
        QObject::connect(conversationsPanel_, &ConversationsPanel::exportRequested, this,
                         [this](const QString& id) { exportConversationById(id); });
        QObject::connect(conversationsPanel_, &ConversationsPanel::pinRequested, this,
                         [this](const QString& id) { pinConversationById(id); });
        QObject::connect(conversationsPanel_, &ConversationsPanel::folderRequested, this,
                         [this](const QString& id) { folderConversationById(id); });
        auto* chatMainCol = new QWidget(chatPage);
        chatMainCol->setStyleSheet(QStringLiteral("QWidget { background: transparent; }"));
        auto* chatMainLayout = new QVBoxLayout(chatMainCol);
        chatMainLayout->setContentsMargins(0, 0, 0, 0);
        chatMainLayout->setSpacing(8);
        chatSplitLayout->addWidget(chatMainCol, 1);
        chatSplitLayout_ = chatSplitLayout;
        chatLayout->addLayout(chatSplitLayout, 1);

        auto* chatModelRow = new QHBoxLayout();
        chatModelRow->setSpacing(8);
        chatModelLabel_ = new QLabel(QStringLiteral("Model:"), chatPage);
        chatModelLabel_->setStyleSheet(
            QString("color: %1; font-family: 'Segoe UI'; font-size: 11px; border: none; background: transparent;")
                .arg(kTextMuted));
        chatModelRow->addWidget(chatModelLabel_);
        chatModelCombo_ = new QComboBox(chatPage);
        chatModelCombo_->addItem(QStringLiteral("Auto"));
        chatModelCombo_->setMaximumWidth(260);
        chatModelCombo_->setCursor(Qt::PointingHandCursor);
        chatModelCombo_->setStyleSheet(
            QString("QComboBox {"
                    "  background-color: rgba(13,20,32,220); color: %1; border: 1px solid rgba(255,255,255,36);"
                    "  border-radius: 9px; padding: 4px 10px; font-family: 'Segoe UI'; font-size: 11px;"
                    "}"
                    "QComboBox::drop-down { border: none; width: 22px; }"
                    "QComboBox QAbstractItemView { background-color: #0d1420; color: %1; selection-background-color: #123a52; }")
                .arg(kTextPrimary));
        chatModelCombo_->setToolTip(QStringLiteral("Model for this conversation (Auto = global default)"));
        QObject::connect(chatModelCombo_, &QComboBox::currentTextChanged, this,
                         [this](const QString& text) {
                             if (activeConversationId_.isEmpty()) {
                                 return;
                             }
                             ensureChatStoreLoaded();
                             chatStore_.setModel(activeConversationId_,
                                                 text == QStringLiteral("Auto") ? QString{} : text);
                             chatStore_.save();
                             pushNotification(QStringLiteral("Chat model: ") + text);
                         });
        chatModelRow->addWidget(chatModelCombo_);
        chatModelRow->addStretch();
        chatMainLayout->addLayout(chatModelRow);

        auto* searchRow = new QHBoxLayout();
        searchRow->setSpacing(8);
        chatSearchInput_ = new QLineEdit(chatPage);
        chatSearchInput_->setPlaceholderText("Search conversation history...");
        chatSearchInput_->setMinimumHeight(32);
        chatSearchInput_->setStyleSheet(
            QString("QLineEdit {"
                    "  background-color: %1;"
                    "  color: %2;"
                    "  border: 1px solid %3;"
                    "  border-radius: 8px;"
                    "  padding: 4px 12px;"
                    "  font-family: 'Segoe UI';"
                    "  font-size: 12px;"
                    "}"
                    "QLineEdit:focus { border: 1px solid %4; }")
                .arg(kBgInset, kTextPrimary, kBorder, kAccentCyan));
        searchRow->addWidget(chatSearchInput_, 1);

        auto* conciseBtn = new QPushButton("Concise", chatPage);
        conciseBtn->setCursor(Qt::PointingHandCursor);
        conciseBtn->setMinimumHeight(32);
        conciseBtn->setStyleSheet(
            QString("QPushButton { background-color: %1; color: %2; border: 1px solid %3; border-radius: 8px; "
                    "padding: 4px 10px; font-family: 'Segoe UI'; font-size: 11px; }"
                    "QPushButton:hover { border: 1px solid %4; }")
                .arg(kBgInset, kTextSecondary, kBorder, kAccentCyan));
        searchRow->addWidget(conciseBtn);

        auto* detailedBtn = new QPushButton("Detailed", chatPage);
        detailedBtn->setCursor(Qt::PointingHandCursor);
        detailedBtn->setMinimumHeight(32);
        detailedBtn->setStyleSheet(
            QString("QPushButton { background-color: %1; color: %2; border: 1px solid %3; border-radius: 8px; "
                    "padding: 4px 10px; font-family: 'Segoe UI'; font-size: 11px; }"
                    "QPushButton:hover { border: 1px solid %4; }")
                .arg(kBgInset, kTextSecondary, kBorder, kAccentPurple));
        searchRow->addWidget(detailedBtn);
        chatMainLayout->addLayout(searchRow);
        chatSearchRow_ = searchRow;

        QObject::connect(chatSearchInput_, &QLineEdit::textChanged, this,
                         [this](const QString& q) { applyChatSearch(q); });
        QObject::connect(conciseBtn, &QPushButton::clicked, this,
                         [this]() { runQuickAction("mode concise"); });
        QObject::connect(detailedBtn, &QPushButton::clicked, this,
                         [this]() { runQuickAction("mode detailed"); });

        auto* chatFrame = new QFrame(chatPage);
        chatFrame_ = chatFrame;
        chatFrame->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        chatFrame->setStyleSheet(
            "QFrame {"
            "  background-color: rgba(7, 11, 20, 205);"
            "  border: 1px solid rgba(56,189,248,45);"
            "  border-radius: 16px;"
            "}");
        codebeat::dashboard::theme::applyNeonGlow(chatFrame, QColor("#00e5ff"), 14);
        auto* chatFrameLayout = new QVBoxLayout(chatFrame);
        chatFrameLayout->setContentsMargins(0, 0, 0, 0);
        chatFrameLayout->setSpacing(0);

        chatView_ = new QTextEdit(chatFrame);
        chatView_->setReadOnly(true);
        chatView_->setContextMenuPolicy(Qt::CustomContextMenu);
        QObject::connect(chatView_, &QTextEdit::customContextMenuRequested, this,
                         [this](const QPoint& pos) { showChatMessageMenu(pos); });
        QObject::connect(QApplication::clipboard(), &QClipboard::dataChanged, this, [this]() {
            if (suppressClipboardWatch_) {
                return;
            }
            const QString text = QApplication::clipboard()->text().trimmed();
            if (text.size() < 40) {
                return;
            }
            const qint64 now = QDateTime::currentSecsSinceEpoch();
            if (text == lastClipboardText_ || now - lastClipboardAtSecs_ < 2) {
                return;
            }
            lastClipboardText_ = text;
            lastClipboardAtSecs_ = now;
            pushNotification(QStringLiteral("Clipboard ready — say 'explain clipboard' or 'summarize clipboard', Sir"));
        });
        chatView_->setStyleSheet(
            "QTextEdit {"
            "  background-color: rgba(7, 11, 20, 165);"
            "  color: #d4d4d8;"
            "  border: none;"
            "  font-family: 'Segoe UI', 'Calibri', 'Arial';"
            "  font-size: 15px;"
            "  line-height: 1.75;"
            "  padding: 28px 32px;"
            "  selection-background-color: #264f78;"
            "}"
            "QScrollBar:vertical { width: 6px; background-color: transparent; border-radius: 3px; margin: 8px 2px 8px 0px; }"
            "QScrollBar::handle:vertical { background-color: #2a3548; border-radius: 3px; min-height: 40px; }"
            "QScrollBar::handle:vertical:hover { background-color: #3a4a60; }"
            "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }"
            "QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: none; }");
        chatFrameLayout->addWidget(chatView_, 1);

        // Compact welcome line — the hero above carries the branding now.
        chatView_->append("<p style='text-align: center; color: #8aa0b4; font-size: 13px; padding: 18px 20px;'>Ask me anything below, or tap 🎙 and say it out loud.</p>");

        // Keep the transcript readable: the output area never shrinks below a
        // usable size, and the composer row always stays visible below it.
        chatView_->setMinimumHeight(48);
        chatFrame->setMinimumHeight(118);

        // Auto-follow the tail: without this the transcript keeps its old
        // scroll position while new lines are appended, so a reply to the
        // user's question lands off-screen and looks like "no output".
        QObject::connect(chatView_->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int) {
            if (chatView_ == nullptr) {
                return;
            }
            auto* bar = chatView_->verticalScrollBar();
            chatFollowTail_ = bar->value() >= bar->maximum() - 2;
        });
        QObject::connect(chatView_, &QTextEdit::textChanged, this, [this]() {
            if (chatView_ == nullptr || !chatFollowTail_) {
                return;
            }
            auto* bar = chatView_->verticalScrollBar();
            if (bar != nullptr) {
                bar->setValue(bar->maximum());
            }
        });

auto* inputSection = new QFrame(chatFrame);
        inputSection_ = inputSection;
        inputSection->setStyleSheet(QStringLiteral("QFrame { background: transparent; border: none; }"));
        auto* inputLayout = new QHBoxLayout(inputSection);
        inputLayout->setContentsMargins(14, 10, 14, 10);
        inputLayout->setSpacing(8);

        input_ = new QTextEdit(inputSection);
        input_->setPlaceholderText("Ask me anything...");
        input_->setMinimumHeight(52);
        input_->setMaximumHeight(96);
        input_->setStyleSheet(
            QString("QTextEdit {"
                    "  background-color: rgba(9, 17, 30, 228);"
                    "  color: %1;"
                    "  border: 1.5px solid rgba(56,189,248,120);"
                    "  border-radius: 26px;"
                    "  padding: 8px 20px;"
                    "  font-family: 'Segoe UI';"
                    "  font-size: 14px;"
                    "}"
                    "QTextEdit:focus { border: 1.5px solid #00d8ff; }")
                .arg(kTextPrimary));
        inputLayout->addWidget(input_, 1);

        auto* voiceBtn = new QPushButton(QStringLiteral("🎙"), inputSection);
        voiceBtn->setFixedSize(48, 48);
        voiceBtn->setCursor(Qt::PointingHandCursor);
        voiceBtn->setToolTip(QStringLiteral("Voice command"));
        voiceBtn->setStyleSheet(
            "QPushButton { background-color: rgba(2, 132, 199, 205); color: #fff; border: 1.5px solid #38bdf8; border-radius: 24px; font-size: 17px; }"
            "QPushButton:hover { background-color: rgba(2, 160, 220, 220); }"
            "QPushButton:disabled { background-color: rgba(30,41,59,200); border-color: #475569; }");
        inputLayout->addWidget(voiceBtn);

        auto* recBtn = new QPushButton("\U0001F534 REC", inputSection);
        recBtn->setFixedWidth(80);
        recBtn->setMinimumHeight(38);
        recBtn->setStyleSheet(
            "QPushButton { background-color: #7f1d1d; color: #fff; border: 1px solid #f87171; border-radius: 10px; "
            "font-family: 'Monospace'; font-weight: bold; font-size: 11px; padding: 0 10px; }"
            "QPushButton:hover { background-color: #991b1b; border-color: #fca5a5; }");
        inputLayout->addWidget(recBtn);
        recBtn->setVisible(false);  // legacy fixed-window recorder; VOICE button supersedes it
        QObject::connect(recBtn, &QPushButton::clicked, this, [this, recBtn]() {
            recBtn->setText("... REC");
            recBtn->setEnabled(false);
            QProcess* proc = new QProcess(this);
            QObject::connect(proc, &QProcess::finished, this, [this, recBtn, proc](int, QProcess::ExitStatus) {
                const QString out = QString::fromUtf8(proc->readAllStandardOutput()).trimmed();
                if (!out.isEmpty()) {
                    input_->setPlainText(out);
                }
                recBtn->setText("\U0001F534 REC");
                recBtn->setEnabled(true);
                proc->deleteLater();
            });
            proc->start("/bin/bash", QStringList() << (QCoreApplication::applicationDirPath() + "/../voice_recognize.sh"));
            if (!proc->waitForStarted(3000)) {
                recBtn->setText("\U0001F534 REC");
                recBtn->setEnabled(true);
            }
        });

        auto* sendBtn = new QPushButton(QStringLiteral("↑"), inputSection);
        sendBtn->setFixedSize(48, 48);
        sendBtn->setCursor(Qt::PointingHandCursor);
        sendBtn->setToolTip(QStringLiteral("Send"));
        sendBtn->setStyleSheet(
            QString("QPushButton { background-color: %1; color: #fff; border: 1.5px solid #38bdf8; border-radius: 24px; "
                    "font-family: 'Segoe UI'; font-weight: bold; font-size: 18px; }"
                    "QPushButton:hover { background-color: %2; }")
                .arg(kAccentCyan, "#19bde4"));
        inputLayout->addWidget(sendBtn);

        auto* chartsBtn = new QPushButton("📊", inputSection);
        chartsBtn->setFixedWidth(38);
        chartsBtn->setMinimumHeight(38);
        chartsBtn->setToolTip("Charts");
        chartsBtn->setStyleSheet(
            QString("QPushButton { background-color: %1; color: %2; border: 1px solid %3; border-radius: 10px; "
                    "font-family: 'Segoe UI'; font-size: 14px; }"
                    "QPushButton:hover { border: 1px solid %4; background-color: #1a2a3a; }")
                .arg(kBgInset, kTextPrimary, kBorder, kAccentPurple));
        inputLayout->addWidget(chartsBtn);
        chartsBtn->setVisible(false);  // Charts page stays reachable from the sidebar/dock

        chatFrameLayout->addWidget(inputSection);
        chatMainLayout->addWidget(chatFrame, 1);

        QObject::connect(sendBtn, &QPushButton::clicked, this, &MainWindow::onSend);
        input_->installEventFilter(this);
        QObject::connect(voiceBtn, &QPushButton::clicked, this, [this]() { startVoiceCapture(); });
        QObject::connect(chartsBtn, &QPushButton::clicked, this, [this]() {
            workspaceTabBar_->setCurrentIndex(chartsTabIndex_);
        });
        // (heroPrompt is now a real QLineEdit composer — see hero block.)

        workspaceStack_->addWidget(chatPage);  // index 0
    }

    // --- Terminal page: mini chat preview + real terminal + files, matching the mockup ---
    FilesPanel* terminalFilesPanel = nullptr;
    {
        auto* terminalPage = new QWidget(workspaceStack_);
        auto* terminalLayout = new QHBoxLayout(terminalPage);
        terminalLayout->setContentsMargins(0, 0, 0, 0);
        terminalLayout->setSpacing(10);

        auto* previewFrame = new QFrame(terminalPage);
        previewFrame->setStyleSheet(cardFrame(QColor(kBorder)));
        auto* previewLayout = new QVBoxLayout(previewFrame);
        previewLayout->setContentsMargins(12, 10, 12, 10);
        previewLayout->setSpacing(8);
        auto* previewTitle = new QLabel("AI Chat", previewFrame);
        previewTitle->setStyleSheet(panelTitleLabel());
        previewLayout->addWidget(previewTitle);
        for (const auto& line : {"Codebeat: Good morning! All systems nominal.", "You: show system status",
                                  "Codebeat: Terminal is ready."}) {
            auto* msg = new QLabel(line, previewFrame);
            msg->setWordWrap(true);
            msg->setStyleSheet(QString("color: %1; font-family: 'Segoe UI'; font-size: 10px; border: none;")
                                    .arg(kTextSecondary));
            previewLayout->addWidget(msg);
        }
        previewLayout->addStretch();
        terminalLayout->addWidget(previewFrame, 1);

        terminalPanel_ = new TerminalPanel(terminalPage);
        terminalLayout->addWidget(terminalPanel_, 2);
        terminalFilesPanel = new FilesPanel(terminalPage);
        terminalLayout->addWidget(terminalFilesPanel, 1);

        terminalTabIndex_ = workspaceStack_->count();
        workspaceStack_->addWidget(terminalPage);  // index 1
    }

    auto makeComingSoonPage = [&](const QString& text) {
        auto* page = new QFrame(workspaceStack_);
        page->setStyleSheet(cardFrame(QColor(kBorder)));
        auto* pageLayout = new QVBoxLayout(page);
        auto* label = new QLabel(text, page);
        label->setAlignment(Qt::AlignCenter);
        label->setStyleSheet(mutedLabel());
        pageLayout->addWidget(label);
        return page;
    };

    // --- Editor page: a real text editor fed by FilesPanel selections ---
    editorPanel_ = new EditorPanel(workspaceStack_);
    editorTabIndex_ = workspaceStack_->count();
    workspaceStack_->addWidget(editorPanel_);  // index 2

    auto wireFilesPanel = [this](FilesPanel* panel) {
        QObject::connect(panel, &FilesPanel::fileOpenRequested, this, [this](const QString& path) {
            editorPanel_->openFile(path);
            workspaceTabBar_->setCurrentIndex(editorTabIndex_);
        });
    };
    wireFilesPanel(terminalFilesPanel);

    auto* filesTabPanel = new FilesPanel(workspaceStack_);
    wireFilesPanel(filesTabPanel);
    workspaceStack_->addWidget(filesTabPanel);  // index 3

    monitorPanel_ = new MonitorPanel(workspaceStack_);
    workspaceStack_->addWidget(monitorPanel_);  // index 4

    {
        auto* page = new QFrame(workspaceStack_);
        page->setStyleSheet(cardFrame(QColor(kBorder)));
        auto* pageLayout = new QVBoxLayout(page);
        pageLayout->setContentsMargins(14, 12, 14, 12);
        workflowsPageHost = page;
        workflowsPageLayout = pageLayout;
        workspaceStack_->addWidget(page);  // index 5 (Workflows)
    }

    browserPanel_ = new BrowserPanel(workspaceStack_);
    browserTabIndex_ = workspaceStack_->count();
    workspaceStack_->addWidget(browserPanel_);  // index 6
    QObject::connect(browserPanel_, &BrowserPanel::summarizeRequested, this,
                      [this](const QString& title, const QString& pageText) {
                          workspaceTabBar_->setCurrentIndex(0);  // Chat tab
                          chatView_->append(
                              QString("<span style='color: #ff6b9d; font-weight: bold;'>[Summarize]</span> %1")
                                  .arg(title.toHtmlEscaped()));
                          const QString prompt =
                              QString("Summarize this webpage titled \"%1\" in a few sentences:\n\n%2")
                                  .arg(title, pageText.left(6000));
                          // Async: a sync ollamaReply() here blocked the UI
                          // thread for the whole generation.
                          auto* watcher = new QFutureWatcher<QString>(this);
                          QObject::connect(watcher, &QFutureWatcher<QString>::finished, this,
                                           [this, watcher]() {
                                               const QString summary = watcher->result();
                                               chatView_->append(summary.isEmpty()
                                                                      ? "Codebeat: (enable Ollama with CODEBEAT_OLLAMA_ENABLED=1 to "
                                                                        "summarize pages)"
                                                                      : QStringLiteral("<span style='color: #ff7ab8; font-weight: bold;'>Codebeat:</span> ") +
                                                                            codebeat::dashboard::markdown::toHtml(summary));
                                               watcher->deleteLater();
                                           });
                          watcher->setFuture(QtConcurrent::run([this, prompt]() { return ollamaReply(prompt); }));
                      });

    // --- Charts page: displays stored charts in a grid ---
    chartsPanel_ = new ChartsPanel(workspaceStack_);
    chartsTabIndex_ = workspaceStack_->count();
    workspaceStack_->addWidget(chartsPanel_);  // index 7
    {
        const QString appDir = QCoreApplication::applicationDirPath();
        QDir d(appDir);
        d.cdUp();
        chartsPanel_->setChartDir(codebeatRootDir() + "/data/charts");
    }
    QObject::connect(chartsPanel_, &ChartsPanel::chartOpenRequested, this, [this](const QString& chartId) {
        const QString appDir = QCoreApplication::applicationDirPath();
        QDir d(appDir);
        d.cdUp();
        const QString chartDir = codebeatRootDir() + "/data/charts";
        const QString htmlFile = chartDir + "/chart_" + chartId + ".html";
        if (QFile::exists(htmlFile)) {
            QProcess::startDetached("xdg-open", {htmlFile});
        }
    });

    {
        auto* page = new QFrame(workspaceStack_);
        page->setStyleSheet(cardFrame(QColor(kBorder)));
        auto* pageLayout = new QVBoxLayout(page);
        pageLayout->setContentsMargins(14, 12, 14, 12);
        pluginsPageHost = page;
        pluginsPageLayout = pageLayout;
        workspaceStack_->addWidget(page);  // index 8 (Plugins / AI Models)
    }

    securityPage_ = new SecurityPage(workspaceStack_);
    securityPageIndex_ = workspaceStack_->count();
    workspaceStack_->addWidget(securityPage_);  // index 7

    logsPage_ = new LogsPage(workspaceStack_);
    logsPageIndex_ = workspaceStack_->count();
    workspaceStack_->addWidget(logsPage_);  // index 8

    settingsPage_ = new SettingsPage(workspaceStack_);
    settingsPageIndex_ = workspaceStack_->count();
    workspaceStack_->addWidget(settingsPage_);

    tasksPanel_ = new TasksPanel(workspaceStack_);
    tasksPageIndex_ = workspaceStack_->count();
    workspaceStack_->addWidget(tasksPanel_);
    QObject::connect(tasksPanel_, &TasksPanel::addTaskRequested, this,
                     [this](const QString& text, qint64 dueEpoch) {
                         reminders_.push_back({text, dueEpoch, false});
                         saveReminders();
                         refreshTasksPanel();
                         pushNotification(QStringLiteral("Task added: ") + text);
                     });
    QObject::connect(tasksPanel_, &TasksPanel::completeTaskRequested, this,
                     [this](int idx) {
                         if (idx >= 0 && idx < static_cast<int>(reminders_.size())) {
                             const QString text = reminders_.at(idx).text;
                             reminders_.erase(reminders_.begin() + idx);
                             saveReminders();
                             refreshTasksPanel();
                             pushNotification(QStringLiteral("Task completed: ") + text);
                         }
                     });
    QObject::connect(tasksPanel_, &TasksPanel::deleteTaskRequested, this,
                     [this](int idx) {
                         if (idx >= 0 && idx < static_cast<int>(reminders_.size())) {
                             const QString text = reminders_.at(idx).text;
                             reminders_.erase(reminders_.begin() + idx);
                             saveReminders();
                             refreshTasksPanel();
                             pushNotification(QStringLiteral("Task deleted: ") + text);
                         }
                     });
    QObject::connect(tasksPanel_, &TasksPanel::importIcsRequested, this, [this]() {
        const QString path = QFileDialog::getOpenFileName(
            this, QStringLiteral("Import calendar"), QDir::homePath(),
            QStringLiteral("Calendar files (*.ics);;All files (*)"));
        if (path.isEmpty()) {
            return;
        }
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            return;
        }
        const QStringList lines = QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'));
        int imported = 0;
        QString pendingSummary;
        qint64 pendingEpoch = 0;
        auto finishEvent = [&]() {
            if (!pendingSummary.isEmpty() && pendingEpoch > 0) {
                reminders_.push_back({pendingSummary, pendingEpoch, false});
                ++imported;
            }
            pendingSummary.clear();
            pendingEpoch = 0;
        };
        for (const auto& rawLine : lines) {
            const QString line = rawLine.trimmed();
            if (line == QStringLiteral("BEGIN:VEVENT")) {
                pendingSummary.clear();
                pendingEpoch = 0;
            } else if (line == QStringLiteral("END:VEVENT")) {
                finishEvent();
            } else if (line.startsWith(QStringLiteral("SUMMARY:"))) {
                pendingSummary = line.mid(8).trimmed();
            } else if (line.startsWith(QStringLiteral("DTSTART"))) {
                const int colon = line.indexOf(QLatin1Char(':'));
                if (colon > 0) {
                    const QString value = line.mid(colon + 1).trimmed();
                    const bool utc = value.endsWith(QLatin1Char('Z'));
                    const QString digits = value.left(value.size() - (utc ? 1 : 0));
                    QDateTime dt;
                    if (digits.size() == 8) {
                        dt.setDate(QDate::fromString(digits, QStringLiteral("yyyyMMdd")));
                        dt.setTime(QTime(9, 0));
                    } else {
                        dt = QDateTime::fromString(digits, QStringLiteral("yyyyMMddTHHmmss"));
                    }
                    if (dt.isValid()) {
                        if (utc) {
                            dt.setTimeZone(QTimeZone::utc());
                        }
                        pendingEpoch = dt.toSecsSinceEpoch();
                    }
                }
            }
        }
        saveReminders();
        refreshTasksPanel();
        pushNotification(QStringLiteral("Imported %1 calendar event(s)").arg(imported));
    });  // index 9

    QObject::connect(workspaceTabBar_, &QTabBar::currentChanged, workspaceStack_,
                      &QStackedWidget::setCurrentIndex);
    QObject::connect(workspaceTabBar_, &QTabBar::currentChanged, this, [this](int index) {
        if (index == chartsTabIndex_ && chartsPanel_ != nullptr) {
            chartsPanel_->refreshCharts();
        }
    });
    workspaceTabBar_->setCurrentIndex(0);  // AI Home hero is the landing view (mockup login screen)
    setHeroVisible(true);

    auto* quickActions = new QuickActionsPanel(centerCol);
    recentProjectsPanel_ = new RecentProjectsPanel(centerCol);
    currentTaskPanel_ = new CurrentTaskPanel(centerCol);
    memoryCardPanel_ = new MemoryCardPanel(centerCol);

    // Workflows / Plugins / AI Models live on their nav pages now; the
    // bottom row is the mockup's four home cards.
    auto* workflowsBottom = new WorkflowsPanel(workflowsPageHost);
    workflowsPanel_ = workflowsBottom;
    if (workflowsPageLayout != nullptr) {
        workflowsPageLayout->addWidget(workflowsBottom);
        workflowBuilderPanel_ = new WorkflowBuilderPanel(workflowsPageHost);
        workflowsPageLayout->addWidget(workflowBuilderPanel_);
        workflowsPageLayout->addStretch();
        QObject::connect(workflowBuilderPanel_, &WorkflowBuilderPanel::saveRequested, this,
                         [this](const CustomWorkflowDef& defIn) {
                             CustomWorkflowDef def = defIn;
                             if (def.id.isEmpty()) {
                                 def.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
                             }
                             bool replaced = false;
                             for (auto& w : customWorkflows_) {
                                 if (w.id == def.id) {
                                     w = def;
                                     replaced = true;
                                 }
                             }
                             if (!replaced) {
                                 customWorkflows_.append(def);
                             }
                             saveCustomWorkflows();
                             refreshCustomFileWatchers();
                             refreshWorkflowBuilder();
                             pushNotification(QStringLiteral("Workflow saved: ") + def.name);
                         });
        QObject::connect(workflowBuilderPanel_, &WorkflowBuilderPanel::runRequested, this,
                         [this](const QString& id) {
                             for (const auto& def : customWorkflows_) {
                                 if (def.id == id) {
                                     executeCustomWorkflow(def);
                                 }
                             }
                         });
        QObject::connect(workflowBuilderPanel_, &WorkflowBuilderPanel::deleteRequested, this,
                         [this](const QString& id) {
                             for (int i = customWorkflows_.size() - 1; i >= 0; --i) {
                                 if (customWorkflows_.at(i).id == id) {
                                     customWorkflows_.removeAt(i);
                                 }
                             }
                             saveCustomWorkflows();
                             refreshCustomFileWatchers();
                             refreshWorkflowBuilder();
                         });
        QObject::connect(workflowBuilderPanel_, &WorkflowBuilderPanel::enabledToggled, this,
                         [this](const QString& id, bool on) {
                             for (auto& def : customWorkflows_) {
                                 if (def.id == id) {
                                     def.enabled = on;
                                 }
                             }
                             saveCustomWorkflows();
                             refreshCustomFileWatchers();
                         });
        refreshWorkflowBuilder();
    }
    auto* pluginsBottom = new PluginsPanel(pluginsPageHost);
    auto* modelsBottom = new ModelsPanel(pluginsPageHost);
    pluginsBottom->setPlugins(pluginCommandsSnapshot());
    modelsBottom->setModels(aiModelEntries());
    if (pluginsPageLayout != nullptr) {
        pluginsPageLayout->addWidget(pluginsBottom, 1);
        pluginsPageLayout->addWidget(modelsBottom, 1);
    }

    auto* bottomRow = new QHBoxLayout();
    bottomRow->setSpacing(10);
    bottomRow->addWidget(recentProjectsPanel_, 1);
    bottomRow->addWidget(quickActions, 1);
    bottomRow->addWidget(currentTaskPanel_, 1);
    bottomRow->addWidget(memoryCardPanel_, 1);
    // Morning briefing card (proactive Jarvis summary; Home only).
    {
        auto* briefingCard = new QWidget(centerCol);
        briefingCard_ = briefingCard;
        briefingCard->setObjectName(QStringLiteral("morningBriefingCard"));
        briefingCard->setAttribute(Qt::WA_StyledBackground, true);
        briefingCard->setStyleSheet(
            QStringLiteral("#morningBriefingCard { background-color: rgba(9,16,30,188); border: 1px solid rgba(56,189,248,62); border-radius: 14px; }"));
        auto* briefingLayout = new QHBoxLayout(briefingCard);
        briefingLayout->setContentsMargins(12, 8, 12, 8);
        briefingLayout->setSpacing(10);
        auto* briefIcon = new QLabel(QStringLiteral("☀"), briefingCard);
        briefIcon->setFixedSize(36, 36);
        briefIcon->setAlignment(Qt::AlignCenter);
        briefIcon->setStyleSheet(
            QString("QLabel { background-color: rgba(56,189,248,36); border: 1px solid rgba(56,189,248,90); border-radius: 18px; color: %1; font-size: 17px; }")
                .arg(kAccentCyan));
        briefingLayout->addWidget(briefIcon, 0, Qt::AlignVCenter);
        auto* briefTexts = new QWidget(briefingCard);
        briefTexts->setStyleSheet(QStringLiteral("background: transparent; border: none;"));
        auto* briefTextLayout = new QVBoxLayout(briefTexts);
        briefTextLayout->setContentsMargins(0, 0, 0, 0);
        briefTextLayout->setSpacing(1);
        auto* briefTitle = new QLabel(QStringLiteral("Morning Briefing"), briefTexts);
        briefTitle->setStyleSheet(
            QString("color: %1; font-family: 'Segoe UI'; font-size: 12px; font-weight: 700; border: none; background: transparent;")
                .arg(kTextPrimary));
        briefingText_ = new QLabel(QStringLiteral("Preparing your briefing, Sir…"), briefTexts);
        briefingText_->setWordWrap(true);
        briefingText_->setStyleSheet(
            QString("color: %1; font-family: 'Segoe UI'; font-size: 11px; border: none; background: transparent;")
                .arg(kTextSecondary));
        briefTextLayout->addWidget(briefTitle);
        briefTextLayout->addWidget(briefingText_);
        briefingLayout->addWidget(briefTexts, 1);
        auto* briefBtn = new QPushButton(QStringLiteral("🔊 Brief me"), briefingCard);
        briefBtn->setCursor(Qt::PointingHandCursor);
        briefBtn->setMinimumHeight(34);
        briefBtn->setStyleSheet(
            "QPushButton { background-color: rgba(2,132,199,160); color: #ffffff; border: 1px solid rgba(56,189,248,130); border-radius: 17px; padding: 4px 14px; font-family: 'Segoe UI'; font-size: 11px; font-weight: 600; }"
            "QPushButton:hover { background-color: rgba(2,160,220,190); }");
        QObject::connect(briefBtn, &QPushButton::clicked, this, [this]() {
            speakText(morningBriefingText());
        });
        briefingLayout->addWidget(briefBtn, 0, Qt::AlignVCenter);
        auto* dismissBtn = new QToolButton(briefingCard);
        dismissBtn->setText(QStringLiteral("✕"));
        dismissBtn->setFixedSize(24, 24);
        dismissBtn->setCursor(Qt::PointingHandCursor);
        dismissBtn->setToolTip(QStringLiteral("Dismiss briefing"));
        dismissBtn->setStyleSheet(
            QString("QToolButton { background: transparent; color: %1; border: none; font-size: 11px; }"
                    "QToolButton:hover { color: #f87171; }")
                .arg(kTextMuted));
        QObject::connect(dismissBtn, &QToolButton::clicked, this, [this]() {
            briefingDismissed_ = true;
            if (briefingCard_ != nullptr) {
                briefingCard_->hide();
            }
        });
        briefingLayout->addWidget(dismissBtn, 0, Qt::AlignTop);
        centerLayout->addWidget(briefingCard);
    }

    centerLayout->addLayout(bottomRow);

    QObject::connect(recentProjectsPanel_, &RecentProjectsPanel::projectTriggered, this,
                      [this](const QString& path) {
                          pushNotification("Project opened: " + QFileInfo(path).fileName());
                          runQuickAction("open project file " + path);
                      });
    QObject::connect(memoryCardPanel_, &MemoryCardPanel::memoryCardClicked, this, [this]() {
        setHeroVisible(false);
        runQuickAction("what do you know about me");
    });

    // Hiding the panels frees their whole height for the workspace, which is
    // where the chat transcript lives.
    QObject::connect(panelsToggleBtn, &QToolButton::toggled, this, [this, quickActions](bool visible) {
        recentProjectsPanel_->setVisible(visible);
        quickActions->setVisible(visible);
        currentTaskPanel_->setVisible(visible);
        memoryCardPanel_->setVisible(visible);
    });

    bodyLayout->addWidget(centerCol, 1);
    rightRail_ = new RightRail(body);
    bodyLayout->addWidget(rightRail_);

    outer->addWidget(body, 1);

    dashboardStatusBar_ = new DashboardStatusBar(central);
    outer->addWidget(dashboardStatusBar_);
    dashboardStatusBar_->setVisible(false);  // badges still update; the dock replaces it visually

    dockBar_ = new DockBar(central);
    outer->addWidget(dockBar_);
    QObject::connect(dockBar_, &DockBar::actionRequested, this, [this](const QString& id) {
        if (id == QStringLiteral("home")) {
            navSidebar_->setActiveItem(QStringLiteral("dashboard"));
            workspaceTabBar_->setCurrentIndex(0);
            setHeroVisible(true);
        } else if (id == QStringLiteral("search")) {
            titleBar_->searchInput()->setFocus();
        } else if (id == QStringLiteral("files")) {
            navSidebar_->setActiveItem(QStringLiteral("explorer"));
            workspaceTabBar_->setCurrentIndex(3);
        } else if (id == QStringLiteral("code")) {
            runQuickAction("open vs code");
        } else if (id == QStringLiteral("firefox")) {
            runQuickAction("open firefox");
        } else if (id == QStringLiteral("music")) {
            runQuickAction("open spotify");
        } else if (id == QStringLiteral("terminal")) {
            workspaceTabBar_->setCurrentIndex(1);
            focusEmbeddedTerminal();
        } else if (id == QStringLiteral("voice")) {
            startVoiceCapture();
        } else if (id == QStringLiteral("notifications")) {
            rightRail_->scrollToNotifications();
        }
    });
    heardQueueBadge_ = dashboardStatusBar_->heardQueueLabel();
    autoRefreshBadge_ = dashboardStatusBar_->autoRefreshLabel();
    voiceModeBadge_ = titleBar_->voiceStatusLabel();

    aiOrbPulseTimer_ = new QTimer(this);
    aiOrbPulseTimer_->setInterval(120);
    QObject::connect(aiOrbPulseTimer_, &QTimer::timeout, this, [this]() {
        ++aiOrbPulseTick_;
        updateAiHomeSurface();
    });
    aiOrbPulseTimer_->start();

    setCentralWidget(central);
    setWindowTitle("Codebeat • Neural Assistant");
    resize(1536, 1024);

    QObject::connect(titleBar_->searchInput(), &QLineEdit::returnPressed, this, [this]() {
        const auto text = titleBar_->searchInput()->text().trimmed();
        if (text.isEmpty()) {
            return;
        }
        input_->setPlainText(text);
        onSend();
        titleBar_->searchInput()->clear();
    });
    QObject::connect(titleBar_->voicePlayButton(), &QPushButton::clicked, this,
                      [this]() { startVoiceCapture(); });
    QObject::connect(voiceButton_, &QPushButton::clicked, this, [this]() { startVoiceCapture(); });
    QObject::connect(titleBar_, &TitleBar::minimizeClicked, this, [this]() { showMinimized(); });
    QObject::connect(titleBar_, &TitleBar::maximizeRestoreClicked, this, [this]() {
        if (isMaximized()) {
            showNormal();
        } else {
            showMaximized();
        }
    });
    QObject::connect(titleBar_, &TitleBar::closeClicked, this, [this]() { close(); });
    QObject::connect(titleBar_, &TitleBar::lockRequested, this, [this]() { emit lockRequested(); });

    auto* ctrlKShortcut = new QShortcut(QKeySequence(QStringLiteral("Ctrl+K")), this);
    QObject::connect(ctrlKShortcut, &QShortcut::activated, this, [this]() {
        titleBar_->searchInput()->setFocus();
        titleBar_->searchInput()->selectAll();
    });

QObject::connect(navSidebar_, &NavSidebar::newChatRequested, this, [this]() {
        startNewConversation();
    });

    QObject::connect(navSidebar_, &NavSidebar::conversationSelected, this, [this](const QString& group) {
        loadChat();
        setHeroVisible(false);
        workspaceTabBar_->setCurrentIndex(0);
    });

    QObject::connect(navSidebar_, &NavSidebar::navItemSelected, this, [this](const QString& id) {
        if (id == QStringLiteral("voice")) {
            startVoiceCapture();
            return;
        }
        if (id == QStringLiteral("tasks")) {
            workspaceStack_->setCurrentIndex(tasksPageIndex_);
            refreshTasksPanel();
            return;
        }
        if (id == QStringLiteral("knowledge")) {
            workspaceTabBar_->setCurrentIndex(0);
            setHeroVisible(false);
            runQuickAction("what do you know about me");
            return;
        }
        static const QMap<QString, int> tabForNav = {
            {"dashboard", 0}, {"chat", 0}, {"terminal", 1}, {"explorer", 3}, {"files", 3},
            {"editor", 2}, {"browser", 6}, {"monitor", 4}, {"workflows", 5}, {"automation", 5},
            {"plugins", 8}, {"models", 8}, {"charts", 7},
        };
        if (tabForNav.contains(id)) {
            workspaceTabBar_->setCurrentIndex(tabForNav.value(id));
            // Direct-stack pages (Settings/Tasks/…) bypass the hidden tab
            // bar, so its index can already be 0 while another page shows —
            // setCurrentIndex(0) then emits no signal. Always sync directly.
            workspaceStack_->setCurrentIndex(tabForNav.value(id));
            if (id == "terminal") {
                // Put the caret in the shell so the user can type right away.
                focusEmbeddedTerminal();
            }
            if (id == QStringLiteral("chat")) {
                setHeroVisible(false);
            } else if (id == QStringLiteral("dashboard")) {
                setHeroVisible(true);
            }
            return;
        }
        if (id == "security") {
            securityPage_->setSummary(safetySummary());
            workspaceStack_->setCurrentIndex(securityPageIndex_);
        } else if (id == "charts") {
            workspaceTabBar_->setCurrentIndex(chartsTabIndex_);
        } else if (id == "logs") {
            logsPage_->setLogText(voiceAuditLogTail());
            workspaceStack_->setCurrentIndex(logsPageIndex_);
        } else if (id == "settings") {
            settingsPage_->setInitialToggleState(autoRefreshEnabled(), standbyListeningEnabled(), worklogEnabled_);
            refreshSettingsPickers();
            settingsPage_->setConfigSummary(ollamaStatus());
            workspaceStack_->setCurrentIndex(settingsPageIndex_);
        } else if (id == "memory") {
            rightRail_->scrollToMemory();
        } else if (id == "notifications") {
            rightRail_->scrollToNotifications();
        }
    });

    QObject::connect(quickActions, &QuickActionsPanel::quickActionTriggered, this,
                      [this](const QString& command) {
                          pushNotification("Quick action: " + command);
                          runQuickAction(command);
                      });
    QObject::connect(quickActions, &QuickActionsPanel::voiceCommandRequested, this,
                      [this]() { startVoiceCapture(); });
    QObject::connect(quickActions, &QuickActionsPanel::runCommandRequested, this,
                      [this]() { titleBar_->searchInput()->setFocus(); });

    QObject::connect(workflowsBottom, &WorkflowsPanel::workflowTriggered, this,
                     [this](const QString& id) { runWorkflowById(id); });

    QObject::connect(pluginsBottom, &PluginsPanel::pluginTriggered, this,
                      [this](const QString& trigger) {
                          pushNotification("Plugin ran: " + trigger);
                          runQuickAction(trigger);
                      });

    QObject::connect(rightRail_, &RightRail::addMemoryRequested, this, [this]() {
        titleBar_->searchInput()->setText("learn: ");
        titleBar_->searchInput()->setFocus();
    });
    QObject::connect(rightRail_, &RightRail::markNotificationsReadRequested, this, [this]() {
        markNotificationsRead();
        rightRail_->setNotifications(recentNotifications());
    });

    QObject::connect(rightRail_, &RightRail::quickToolTriggered, this, [this](const QString& id) {
        if (id == QStringLiteral("screenshot")) {
            runQuickAction("take screenshot");
        } else if (id == QStringLiteral("lock")) {
            runQuickAction("lock");
        } else if (id == QStringLiteral("show processes")) {
            runQuickAction("show running processes");
        } else if (id == QStringLiteral("restart") || id == QStringLiteral("shutdown")) {
            const QString verb = (id == QStringLiteral("restart")) ? QStringLiteral("Restart") : QStringLiteral("Shut down");
            const auto answer = QMessageBox::question(
                this, verb + QStringLiteral(" Codebeat"),
                QStringLiteral("Really %1 this computer now? Unsaved work will be lost.").arg(verb.toLower()),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
            if (answer == QMessageBox::Yes) {
                QProcess::startDetached(QStringLiteral("systemctl"),
                                        {id == QStringLiteral("restart") ? QStringLiteral("reboot")
                                                                         : QStringLiteral("poweroff")});
            }
        }
    });

    QObject::connect(titleBar_, &TitleBar::bellClicked, this, [this]() {
        navSidebar_->setActiveItem("notifications");
        rightRail_->scrollToNotifications();
    });
    QObject::connect(titleBar_, &TitleBar::insightsClicked, this, [this]() { runQuickAction("ollama status"); });
    QObject::connect(titleBar_, &TitleBar::settingsClicked, this, [this]() {
        navSidebar_->setActiveItem("settings");
        settingsPage_->setInitialToggleState(autoRefreshEnabled(), standbyListeningEnabled(), worklogEnabled_);
        refreshSettingsPickers();
        settingsPage_->setConfigSummary(ollamaStatus());
        workspaceStack_->setCurrentIndex(settingsPageIndex_);
    });
    // The small gear next to the workspace tab strip was never connected to
    // anything — dead button. Same destination as the title bar's gear.
    QObject::connect(workspaceSettingsBtn, &QToolButton::clicked, this, [this]() {
        navSidebar_->setActiveItem("settings");
        settingsPage_->setInitialToggleState(autoRefreshEnabled(), standbyListeningEnabled(), worklogEnabled_);
        refreshSettingsPickers();
        settingsPage_->setConfigSummary(ollamaStatus());
        workspaceStack_->setCurrentIndex(settingsPageIndex_);
    });

    QObject::connect(logsPage_, &LogsPage::refreshRequested, this,
                      [this]() { logsPage_->setLogText(voiceAuditLogTail()); });
    QObject::connect(settingsPage_, &SettingsPage::autoRefreshToggled, this,
                      [this](bool checked) { runQuickAction(checked ? "refresh auto on" : "refresh auto off"); });
    QObject::connect(settingsPage_, &SettingsPage::standbyListeningToggled, this, [this](bool checked) {
        runQuickAction(checked ? "voice standby on" : "voice standby off");
    });

    auto restartVoiceServerIfRunning = [this]() {
        if (voiceServerProcess_ != nullptr) {
            stopVoiceServer();
            startVoiceServer();
        }
    };
    QObject::connect(settingsPage_, &SettingsPage::ollamaModelChanged, this, [this](const QString& model) {
        ollama_model_ = model;
        model_router_.setOllamaModel(model);
        persistEnvValue(QStringLiteral("CODEBEAT_OLLAMA_MODEL"), model);
        pushNotification(QStringLiteral("AI model: ") + model);
    });
    QObject::connect(settingsPage_, &SettingsPage::pulseSourceChanged, this,
                     [this, restartVoiceServerIfRunning](const QString& source) {
                         persistEnvValue(QStringLiteral("CODEBEAT_PULSE_SOURCE"), source);
                         restartVoiceServerIfRunning();
                         pushNotification(QStringLiteral("Microphone: ") + source);
                     });
    QObject::connect(settingsPage_, &SettingsPage::whisperModelChanged, this,
                     [this, restartVoiceServerIfRunning](const QString& model) {
                         persistEnvValue(QStringLiteral("CODEBEAT_WHISPER_MODEL"), model);
                         restartVoiceServerIfRunning();
                         pushNotification(QStringLiteral("Whisper model: ") + model);
                     });
    QObject::connect(settingsPage_, &SettingsPage::whisperDownloadRequested, this,
                     [this, restartVoiceServerIfRunning](const QString& model) {
                         if (settingsPage_ == nullptr) {
                             return;
                         }
                         settingsPage_->setWhisperStatus(QStringLiteral("Downloading %1…").arg(model), true);
                         auto* proc = new QProcess(this);
                         QObject::connect(proc, &QProcess::finished, this,
                                          [this, proc, model, restartVoiceServerIfRunning](int code, QProcess::ExitStatus status) {
                                              const bool ok = status == QProcess::NormalExit && code == 0;
                                              if (settingsPage_ != nullptr) {
                                                  settingsPage_->setWhisperStatus(
                                                      ok ? QStringLiteral("✓ %1 ready").arg(model)
                                                         : QStringLiteral("Download failed — check connection"),
                                                      false);
                                              }
                                              if (ok) {
                                                  persistEnvValue(QStringLiteral("CODEBEAT_WHISPER_MODEL"), model);
                                                  if (qEnvironmentVariable("CODEBEAT_WHISPER_MODEL") == model) {
                                                      restartVoiceServerIfRunning();
                                                  }
                                              }
                                              proc->deleteLater();
                                          });
                         proc->start(resolvePythonBin(),
                                     {QStringLiteral("-c"),
                                      QStringLiteral("import whisper; whisper.load_model('%1')").arg(model)});
                     });
    QObject::connect(settingsPage_, &SettingsPage::ttsEngineChanged, this, [this](const QString& engine) {
        tts_engine_ = engine;
        persistEnvValue(QStringLiteral("CODEBEAT_TTS_ENGINE"), engine);
    });
    QObject::connect(settingsPage_, &SettingsPage::ttsVoiceChanged, this, [this](const QString& voice) {
        tts_voice_ = voice;
        persistEnvValue(QStringLiteral("CODEBEAT_TTS_VOICE"), voice);
    });
    QObject::connect(settingsPage_, &SettingsPage::ttsStyleChanged, this, [this](const QString& style) {
        applyTtsStyle(style);
        persistEnvValue(QStringLiteral("CODEBEAT_TTS_STYLE"), style);
    });
    QObject::connect(settingsPage_, &SettingsPage::ttsRateChanged, this, [this](int rate) {
        tts_rate_ = rate;
        persistEnvValue(QStringLiteral("CODEBEAT_TTS_RATE"), QString::number(rate));
    });
    QObject::connect(settingsPage_, &SettingsPage::worklogToggled, this, [this](bool on) {
        worklogEnabled_ = on;
        persistEnvValue(QStringLiteral("CODEBEAT_WORKLOG"), on ? QStringLiteral("1") : QStringLiteral("0"));
        if (on) {
            lastWorklogSecs_ = 0;
        }
        pushNotification(QStringLiteral("Screen worklog ") + (on ? QStringLiteral("enabled") : QStringLiteral("disabled")));
    });
    QObject::connect(settingsPage_, &SettingsPage::setupWizardRequested, this,
                     [this]() { showSetupWizard(); });
    QObject::connect(settingsPage_, &SettingsPage::syncToggled, this, [this](bool on) {
        persistEnvValue(QStringLiteral("CODEBEAT_SYNC_ENABLED"), on ? QStringLiteral("1") : QStringLiteral("0"));
        if (on) {
            startSyncServer();
        } else {
            stopSyncServer();
        }
        pushNotification(QStringLiteral("Phone companion server ") + (on ? QStringLiteral("enabled") : QStringLiteral("disabled")));
        refreshSettingsPickers();
    });
    QObject::connect(settingsPage_, &SettingsPage::focusToggled, this, [this](bool on) {
        setFocusModeEnabled(on);
    });
    QObject::connect(settingsPage_, &SettingsPage::themeSceneChanged, this, [this](const QString& key) {
        const int idx = key == QStringLiteral("day") ? 1
            : key == QStringLiteral("night") ? 2
            : key == QStringLiteral("aurora") ? 3 : 0;
        if (homeBackdrop_ != nullptr) {
            homeBackdrop_->setScene(idx);
        }
        persistEnvValue(QStringLiteral("CODEBEAT_THEME_SCENE"), key);
        pushNotification(QStringLiteral("Backdrop: ") + key);
    });
    QObject::connect(tasksPanel_, &TasksPanel::clearWorklogRequested, this, [this]() {
        QFile::remove(codebeatRootDir() + "/data/processed/worklog.jsonl");
        refreshWorklogPanel();
        pushNotification(QStringLiteral("Screen worklog cleared"));
    });
    QObject::connect(settingsPage_, &SettingsPage::semanticIndexRequested, this,
                     [this]() { rebuildSemanticIndex(); });
    QObject::connect(settingsPage_, &SettingsPage::semanticPullRequested, this,
                     [this]() {
                         if (settingsPage_ == nullptr) {
                             return;
                         }
                         settingsPage_->setSemanticStatus(QStringLiteral("Pulling nomic-embed-text (274 MB)…"), true);
                         auto* proc = new QProcess(this);
                         QObject::connect(proc, &QProcess::finished, this,
                                          [this, proc](int code, QProcess::ExitStatus status) {
                                              const bool ok = status == QProcess::NormalExit && code == 0;
                                              if (settingsPage_ != nullptr) {
                                                  settingsPage_->setSemanticStatus(
                                                      ok ? QStringLiteral("✓ nomic-embed-text ready — click Rebuild index")
                                                         : QStringLiteral("Pull failed — check connection / ollama"),
                                                      false);
                                              }
                                              proc->deleteLater();
                                              if (ok) {
                                                  refreshSettingsPickers();
                                              }
                                          });
                         proc->start(QStringLiteral("ollama"),
                                     {QStringLiteral("pull"), QStringLiteral("nomic-embed-text")});
                     });

    // Real system stats: poll every 2s and push into every widget that
    // renders them (stat strip, right rail, status bar, monitor tab).
    systemStats_ = new SystemStats(this);
    statsTimer_ = new QTimer(this);
    statsTimer_->setInterval(2000);
    QObject::connect(statsTimer_, &QTimer::timeout, this, &MainWindow::refreshDashboardData);
    refreshDashboardData();
    statsTimer_->start();

    // Continuous awareness: quietly check every few minutes for things
    // worth proactively mentioning (VS Code left open a long time, low
    // battery) instead of only ever responding when spoken to.
    ambientTimer_ = new QTimer(this);
    ambientTimer_->setInterval(5 * 60 * 1000);
    QObject::connect(ambientTimer_, &QTimer::timeout, this, &MainWindow::checkAmbientAwareness);
    ambientTimer_->start();
    logActivity("Opened Codebeat dashboard");

    updateVoiceModeBadge();
    updateHeardQueueBadge();
    updateAutoRefreshBadge();
    updateAiHomeSurface();

    chatView_->append("<span style='color: #ff6b9d; font-weight: bold;'>[⚡ CODEBEAT COMMAND CENTER]</span>");
    chatView_->append("<span style='color: #00ffff;'>Online and ready. Voice, models, and system controls are active.</span>");
    chatView_->append(
        "<span style='color: #8b3dff;'>Try: open terminal, open vs code, voice standby on, ollama status, "
        "system status, or use 🎙 Talk to Codebeat.</span>");
    chatView_->append("");
    pushNotification("Codebeat initialized and ready");
}

void MainWindow::persistEnvValue(const QString& key, const QString& value) {
    qputenv(key.toUtf8(), value.toUtf8());
    const QString path = codebeatRootDir() + "/.env";
    QStringList lines;
    bool found = false;
    QFile in(path);
    if (in.open(QIODevice::ReadOnly | QIODevice::Text)) {
        lines = QString::fromUtf8(in.readAll()).split(QLatin1Char('\n'));
        in.close();
    }
    const QString rendered = value.contains(QLatin1Char(' '))
        ? key + QStringLiteral("=\"") + value + QStringLiteral("\"")
        : key + QLatin1Char('=') + value;
    for (auto& line : lines) {
        if (line.startsWith(key + QLatin1Char('='))) {
            line = rendered;
            found = true;
        }
    }
    if (!found) {
        if (!lines.isEmpty() && !lines.last().isEmpty()) {
            lines.append(QString{});
        }
        lines.append(rendered);
    }
    QSaveFile out(path);
    if (out.open(QIODevice::WriteOnly | QIODevice::Text)) {
        out.write(lines.join(QStringLiteral("\n")).toUtf8());
        out.commit();
    }
}

void MainWindow::refreshSettingsPickers() {
    if (settingsPage_ == nullptr) {
        return;
    }
    const QString whisper = qEnvironmentVariable("CODEBEAT_WHISPER_MODEL").trimmed();
    settingsPage_->setWhisperModel(whisper.isEmpty() ? QStringLiteral("base.en") : whisper);
    settingsPage_->setTtsSettings(tts_engine_, tts_voice_, tts_style_, tts_rate_);
    settingsPage_->setThemeScene(qEnvironmentVariable("CODEBEAT_THEME_SCENE").trimmed());
    {
        QString lanAddr = QStringLiteral("127.0.0.1");
        for (const auto& iface : QNetworkInterface::allInterfaces()) {
            if (!(iface.flags() & QNetworkInterface::IsUp) || (iface.flags() & QNetworkInterface::IsLoopBack)) {
                continue;
            }
            for (const auto& addr : iface.addressEntries()) {
                const QHostAddress ip = addr.ip();
                if (ip.protocol() == QAbstractSocket::IPv4Protocol && !ip.isLoopback()) {
                    lanAddr = ip.toString();
                    break;
                }
            }
            if (lanAddr != QStringLiteral("127.0.0.1")) {
                break;
            }
        }
        const int portVal = qEnvironmentVariableIntValue("CODEBEAT_SYNC_PORT");
        const int shownPort = syncServer_ != nullptr && syncServer_->isListening() ? syncServer_->port()
            : (portVal > 0 ? portVal : 8765);
        QString addrText = QStringLiteral("%1:%2").arg(lanAddr).arg(shownPort);
        {
            QProcess ts;
            ts.start(QStringLiteral("tailscale"),
                     {QStringLiteral("ip"), QStringLiteral("-4")});
            if (ts.waitForStarted(500) && ts.waitForFinished(2000)) {
                const QString tip = QString::fromUtf8(ts.readAllStandardOutput()).trimmed();
                if (!tip.isEmpty()) {
                    addrText += QStringLiteral("  •  Tailscale %1:%2").arg(tip).arg(shownPort);
                }
            }
        }
        settingsPage_->setSyncInfo(addrText, ensureSyncToken());
        settingsPage_->setSyncEnabled(qEnvironmentVariable("CODEBEAT_SYNC_ENABLED").trimmed() != QStringLiteral("0"));
        settingsPage_->setFocusMode(focusMode_);
    }

    auto* ollamaProc = new QProcess(this);
    QObject::connect(ollamaProc, &QProcess::finished, this,
                     [this, ollamaProc](int, QProcess::ExitStatus) {
                         QStringList models;
                         const auto lines = QString::fromUtf8(ollamaProc->readAllStandardOutput())
                                                .split('\n', Qt::SkipEmptyParts);
                         for (const auto& line : lines) {
                             const QString name = line.section(QLatin1Char(' '), 0, 0).trimmed();
                             if (!name.isEmpty() && name != QStringLiteral("NAME")) {
                                 models.append(name);
                             }
                         }
                         if (settingsPage_ != nullptr) {
                             settingsPage_->setAiModels(models, ollama_model_);
                             const bool hasEmbedModel = models.contains(QStringLiteral("nomic-embed-text"));
                             int chunkCount = 0;
                             QFile idxFile(codebeatRootDir() + "/data/processed/semantic_index.json");
                             if (idxFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
                                 QJsonParseError idxErr;
                                 const auto idxDoc = QJsonDocument::fromJson(idxFile.readAll(), &idxErr);
                                 if (idxErr.error == QJsonParseError::NoError && idxDoc.isObject()) {
                                     chunkCount = idxDoc.object().value(QStringLiteral("chunks")).toArray().size();
                                 }
                             }
                             settingsPage_->setSemanticStatus(
                                 !hasEmbedModel
                                     ? QStringLiteral("Embedding model not installed — Pull to enable semantic search")
                                     : (chunkCount > 0 ? QStringLiteral("Index ready: %1 chunks").arg(chunkCount)
                                                       : QStringLiteral("No index yet — click Rebuild index")),
                                 false);
                         }
                         ollamaProc->deleteLater();
                     });
    ollamaProc->start(QStringLiteral("ollama"), {QStringLiteral("list")});

    auto* pactlProc = new QProcess(this);
    QObject::connect(pactlProc, &QProcess::finished, this,
                     [this, pactlProc](int, QProcess::ExitStatus) {
                         QStringList sources{QStringLiteral("default")};
                         const auto lines = QString::fromUtf8(pactlProc->readAllStandardOutput())
                                                .split('\n', Qt::SkipEmptyParts);
                         for (const auto& line : lines) {
                             const auto fields = line.simplified().split(QLatin1Char(' '));
                             if (fields.size() >= 2) {
                                 const QString name = fields.at(1);
                                 if (!name.endsWith(QStringLiteral(".monitor")) &&
                                     !sources.contains(name)) {
                                     sources.append(name);
                                 }
                             }
                         }
                         const QString current = qEnvironmentVariable("CODEBEAT_PULSE_SOURCE").trimmed();
                         if (settingsPage_ != nullptr) {
                             settingsPage_->setMicSources(sources, current.isEmpty() ? QStringLiteral("default") : current);
                         }
                         pactlProc->deleteLater();
                     });
    pactlProc->start(QStringLiteral("pactl"), {QStringLiteral("list"), QStringLiteral("short"), QStringLiteral("sources")});
}

void MainWindow::captureWorklogEntry() {
    if (worklogCaptureInProgress_) {
        return;
    }
    worklogCaptureInProgress_ = true;
    worklogPendingTitle_.clear();
    const QString shotPath = QDir::tempPath() + "/codebeat_worklog.png";

    auto* titleProc = new QProcess(this);
    QObject::connect(titleProc, &QProcess::finished, this,
                     [this, titleProc, shotPath](int, QProcess::ExitStatus) {
                         worklogPendingTitle_ = QString::fromUtf8(titleProc->readAllStandardOutput()).trimmed();
                         titleProc->deleteLater();
                         auto* shotProc = new QProcess(this);
                         QObject::connect(shotProc, &QProcess::finished, this,
                                          [this, shotProc, shotPath](int code, QProcess::ExitStatus status) {
                                              shotProc->deleteLater();
                                              const bool haveShot =
                                                  status == QProcess::NormalExit && code == 0 && QFileInfo::exists(shotPath);
                                              if (!haveShot) {
                                                  appendWorklogEntry(worklogPendingTitle_, QString{});
                                                  return;
                                              }
                                              auto* ocrProc = new QProcess(this);
                                              QObject::connect(ocrProc, &QProcess::finished, this,
                                                               [this, ocrProc](int, QProcess::ExitStatus) {
                                                                   QString snippet =
                                                                       QString::fromUtf8(ocrProc->readAllStandardOutput())
                                                                           .simplified()
                                                                           .left(220);
                                                                   ocrProc->deleteLater();
                                                                   appendWorklogEntry(worklogPendingTitle_, snippet);
                                                               });
                                              ocrProc->start(QStringLiteral("tesseract"),
                                                             {shotPath, QStringLiteral("stdout")});
                                          });
                         QObject::connect(shotProc, &QProcess::errorOccurred, this,
                                          [this, shotProc](QProcess::ProcessError) {
                                              shotProc->deleteLater();
                                              appendWorklogEntry(worklogPendingTitle_, QString{});
                                          });
                         if (!QStandardPaths::findExecutable(QStringLiteral("grim")).isEmpty()) {
                             shotProc->start(QStringLiteral("grim"), {shotPath});
                         } else {
                             shotProc->start(QStringLiteral("spectacle"),
                                             {QStringLiteral("-b"), QStringLiteral("-n"), QStringLiteral("-o"), shotPath});
                         }
                     });
    QObject::connect(titleProc, &QProcess::errorOccurred, this, [this, titleProc, shotPath](QProcess::ProcessError) {
        (void)shotPath;
        titleProc->deleteLater();
        appendWorklogEntry(worklogPendingTitle_, QString{});
    });
    titleProc->start(QStringLiteral("xdotool"),
                     {QStringLiteral("getactivewindow"), QStringLiteral("getwindowname")});
}

void MainWindow::appendWorklogEntry(const QString& windowTitle, const QString& ocrSnippet) {
    if (!worklogCaptureInProgress_) {
        return;
    }
    worklogCaptureInProgress_ = false;
    const QString path = codebeatRootDir() + "/data/processed/worklog.jsonl";
    QDir().mkpath(codebeatRootDir() + "/data/processed");
    // Rotation cap: the journal appends forever otherwise. Beyond ~2 MB keep
    // only the newest 2000 entries (the panel only ever shows today's).
    {
        const QFileInfo existing(path);
        if (existing.exists() && existing.size() > 2000000) {
            QFile rf(path);
            if (rf.open(QIODevice::ReadOnly | QIODevice::Text)) {
                const QStringList lines = QString::fromUtf8(rf.readAll()).split('\n', Qt::SkipEmptyParts);
                rf.close();
                if (lines.size() > 2000) {
                    QFile wf(path);
                    if (wf.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
                        for (int i = lines.size() - 2000; i < lines.size(); ++i) {
                            wf.write(lines.at(i).toUtf8());
                            wf.write("\n");
                        }
                        wf.close();
                    }
                }
            }
        }
    }
    QJsonObject entry;
    entry.insert(QStringLiteral("ts"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    entry.insert(QStringLiteral("window"), windowTitle);
    entry.insert(QStringLiteral("ocr"), ocrSnippet);
    QFile f(path);
    if (f.open(QIODevice::Append | QIODevice::Text)) {
        f.write(QJsonDocument(entry).toJson(QJsonDocument::Compact));
        f.write("\n");
        f.close();
    }
    refreshWorklogPanel();
}

void MainWindow::refreshWorklogPanel() {
    if (tasksPanel_ == nullptr) {
        return;
    }
    QList<WorklogEntryInfo> items;
    QFile f(codebeatRootDir() + "/data/processed/worklog.jsonl");
    if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const QDate today = QDate::currentDate();
        QList<WorklogEntryInfo> all;
        for (const auto& line : QString::fromUtf8(f.readAll()).split('\n', Qt::SkipEmptyParts)) {
            QJsonParseError err;
            const auto doc = QJsonDocument::fromJson(line.toUtf8(), &err);
            if (err.error != QJsonParseError::NoError || !doc.isObject()) {
                continue;
            }
            const auto o = doc.object();
            const QDateTime dt = QDateTime::fromString(o.value(QStringLiteral("ts")).toString(), Qt::ISODate).toLocalTime();
            if (!dt.isValid() || dt.date() != today) {
                continue;
            }
            QString snippet = o.value(QStringLiteral("ocr")).toString().simplified();
            if (snippet.size() > 140) {
                snippet = snippet.left(137) + QStringLiteral("…");
            }
            all.append({dt.toString(QStringLiteral("HH:mm")),
                        o.value(QStringLiteral("window")).toString(), snippet});
        }
        for (int i = all.size() - 1; i >= 0 && items.size() < 12; --i) {
            items.append(all.at(i));
        }
    }
    tasksPanel_->setWorklogEntries(items);
}

void MainWindow::maybeShowSetupWizard() {
    if (setupWizardShown_) {
        return;
    }
    setupWizardShown_ = true;
    if (qEnvironmentVariable("CODEBEAT_SETUP_DONE").trimmed() == QStringLiteral("1")) {
        return;
    }
    const QString root = codebeatRootDir();
    const bool hasVoice = QFileInfo::exists(root + QStringLiteral("/data/processed/voice_owner_profile.npz"));
    const bool hasFace = QFileInfo::exists(root + QStringLiteral("/data/processed/face_profile.npz"));
    if (!hasVoice && !hasFace) {
        showSetupWizard();
    }
}

void MainWindow::showSetupWizard() {
    if (setupWizard_ == nullptr) {
        setupWizard_ = new SetupWizard(this);
        QObject::connect(setupWizard_, &SetupWizard::enrollVoiceRequested, this,
                         [this]() { runQuickAction("voice enroll owner"); });
        QObject::connect(setupWizard_, &SetupWizard::enrollFaceRequested, this,
                         [this]() { runQuickAction("auth face"); });
        QObject::connect(setupWizard_, &QWizard::finished, this, [this](int result) {
            if (result == QWizard::Accepted) {
                persistEnvValue(QStringLiteral("CODEBEAT_SETUP_DONE"), QStringLiteral("1"));
                if (setupWizard_ != nullptr && setupWizard_->enableStandbyChecked()) {
                    setStandbyListening(true);
                }
            }
        });
    }
    setupWizard_->show();
    setupWizard_->raise();
    setupWizard_->activateWindow();
}

QString MainWindow::ensureSyncToken() {
    const QString fromEnv = qEnvironmentVariable("CODEBEAT_SYNC_TOKEN").trimmed();
    if (!fromEnv.isEmpty()) {
        return fromEnv;
    }
    const QString path = codebeatRootDir() + "/data/processed/sync_token.txt";
    QFile existing(path);
    if (existing.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const QString t = QString::fromUtf8(existing.readAll()).trimmed();
        existing.close();
        if (!t.isEmpty()) {
            return t;
        }
    }
    const QString token = QUuid::createUuid().toString(QUuid::WithoutBraces);
    QDir().mkpath(codebeatRootDir() + "/data/processed");
    QFile out(path);
    if (out.open(QIODevice::WriteOnly | QIODevice::Text)) {
        out.write(token.toUtf8());
        out.close();
        QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    }
    return token;
}

void MainWindow::startSyncServer() {
    if (syncServer_ != nullptr) {
        return;
    }
    syncToken_ = ensureSyncToken();
    syncServer_ = new PhoneSyncServer(this);
    syncServer_->setToken(syncToken_);

    syncServer_->setHandlers(
        [this](const QString& method, const QString& path, const QJsonObject& body) -> QPair<int, QJsonObject> {
            ensureChatStoreLoaded();
            const QString prefix = QStringLiteral("/api/conversations");
            auto convToJson = [](const codebeat::dashboard::Conversation& c, bool withHtml) {
                QJsonObject o;
                o.insert(QStringLiteral("id"), c.id);
                o.insert(QStringLiteral("title"), c.title);
                o.insert(QStringLiteral("updatedAt"), c.updatedAt);
                o.insert(QStringLiteral("pinned"), c.pinned);
                o.insert(QStringLiteral("folder"), c.folder);
                o.insert(QStringLiteral("model"), c.model);
                if (withHtml) {
                    o.insert(QStringLiteral("html"), c.html);
                }
                return o;
            };
            if (method == QStringLiteral("GET") && path == QStringLiteral("/api/status")) {
                QJsonArray rems;
                const qint64 now = QDateTime::currentSecsSinceEpoch();
                std::vector<Reminder> sortedReminders = reminders_;
                std::sort(sortedReminders.begin(), sortedReminders.end(),
                          [](const Reminder& a, const Reminder& b) {
                              return a.due_epoch_secs < b.due_epoch_secs;
                          });
                for (const auto& r : sortedReminders) {
                    if (r.due_epoch_secs >= now - 3600 && rems.size() < 6) {
                        rems.append(QJsonObject{
                            {QStringLiteral("text"), r.text},
                            {QStringLiteral("when"),
                             QDateTime::fromSecsSinceEpoch(r.due_epoch_secs)
                                 .toString(QStringLiteral("yyyy-MM-dd HH:mm"))}});
                    }
                }
                const auto convs = chatStore_.conversations();
                int pinned = 0;
                for (const auto& c : convs) {
                    if (c.pinned) {
                        ++pinned;
                    }
                }
                const int hour = QTime::currentTime().hour();
                const QString greeting = hour < 12 ? QStringLiteral("Good morning, Sir")
                    : hour < 18 ? QStringLiteral("Good afternoon, Sir")
                                : QStringLiteral("Good evening, Sir");
                QString ownerFull = qEnvironmentVariable("CODEBEAT_OWNER_NAME").trimmed();
                // The in-app .env loader keeps surrounding quotes; bash strips them.
                if (ownerFull.size() >= 2 && ownerFull.startsWith(QLatin1Char('"')) &&
                    ownerFull.endsWith(QLatin1Char('"'))) {
                    ownerFull = ownerFull.mid(1, ownerFull.size() - 2);
                }
                const QString ownerFirst = ownerFull.split(QLatin1Char(' '), Qt::SkipEmptyParts).value(0);
                const QString greetingName =
                    ownerFirst.isEmpty()
                        ? greeting
                        : QStringLiteral("%1, %2")
                              .arg(hour < 12 ? QStringLiteral("Good morning")
                                  : hour < 18 ? QStringLiteral("Good afternoon")
                                              : QStringLiteral("Good evening"))
                              .arg(ownerFirst);
                return {200,
                        {{QStringLiteral("greeting"), greeting},
                         {QStringLiteral("greetingName"), greetingName},
                         {QStringLiteral("ownerName"), ownerFull},
                         {QStringLiteral("briefing"), morningBriefingText()},
                         {QStringLiteral("time"), QDateTime::currentDateTime().toString(Qt::ISODate)},
                         {QStringLiteral("model"), ollama_model_},
                         {QStringLiteral("ollamaEnabled"),
                          qEnvironmentVariable("CODEBEAT_OLLAMA_ENABLED").trimmed() !=
                              QStringLiteral("0")},
                         {QStringLiteral("conversations"), static_cast<int>(convs.size())},
                         {QStringLiteral("pinned"), pinned},
                         {QStringLiteral("standby"), standby_listening_enabled_},
                         {QStringLiteral("worklog"), worklogEnabled_},
                         {QStringLiteral("reminders"), rems},
                         {QStringLiteral("phone"),
                          QJsonObject{{QStringLiteral("battery"), phoneBatteryLevel_},
                                      {QStringLiteral("charging"), phoneCharging_},
                                      {QStringLiteral("model"), phoneModel_}}},
                         {QStringLiteral("haConfigured"),
                          !qEnvironmentVariable("CODEBEAT_HA_URL").trimmed().isEmpty()},
                         {QStringLiteral("port"), syncServer_ != nullptr ? static_cast<int>(syncServer_->port()) : 8765}}};
            }
            if (method == QStringLiteral("GET") && path == QStringLiteral("/api/system")) {
                auto readTextFile = [](const QString& p) {
                    QFile f(p);
                    return f.open(QIODevice::ReadOnly | QIODevice::Text)
                               ? QString::fromUtf8(f.readAll())
                               : QString{};
                };
                double cpuPct = 0.0;
                {
                    static qint64 prevIdle = 0;
                    static qint64 prevTotal = 0;
                    const QString firstLine = readTextFile(QStringLiteral("/proc/stat")).section(
                        QLatin1Char('\n'), 0, 0);
                    const QStringList parts = firstLine.split(QLatin1Char(' '), Qt::SkipEmptyParts);
                    if (parts.size() >= 5 && parts.at(0) == QStringLiteral("cpu")) {
                        qint64 total = 0;
                        for (int i = 1; i < parts.size(); ++i) {
                            total += parts.at(i).toLongLong();
                        }
                        const qint64 idleAll =
                            parts.at(4).toLongLong() + (parts.size() > 5 ? parts.at(5).toLongLong() : 0);
                        if (prevTotal > 0 && total > prevTotal) {
                            const double busyDelta = double(total - prevTotal) - double(idleAll - prevIdle);
                            cpuPct = 100.0 * busyDelta / double(total - prevTotal);
                        }
                        prevTotal = total;
                        prevIdle = idleAll;
                    }
                }
                qint64 memTotalKb = 0;
                qint64 memAvailKb = 0;
                for (const QString& line :
                     readTextFile(QStringLiteral("/proc/meminfo")).split(QLatin1Char('\n'))) {
                    if (line.startsWith(QStringLiteral("MemTotal:"))) {
                        memTotalKb = line.section(QLatin1Char(':'), 1).split(
                                         QLatin1Char(' '), Qt::SkipEmptyParts)
                                         .value(0)
                                         .toLongLong();
                    } else if (line.startsWith(QStringLiteral("MemAvailable:"))) {
                        memAvailKb = line.section(QLatin1Char(':'), 1).split(
                                         QLatin1Char(' '), Qt::SkipEmptyParts)
                                         .value(0)
                                         .toLongLong();
                    }
                }
                const double memUsedPct =
                    memTotalKb > 0 ? 100.0 * double(memTotalKb - memAvailKb) / double(memTotalKb) : 0.0;
                const QStorageInfo storage(QDir::rootPath());
                qint64 netRx = 0;
                qint64 netTx = 0;
                for (const QString& line :
                     readTextFile(QStringLiteral("/proc/net/dev")).split(QLatin1Char('\n'))) {
                    const int colon = line.indexOf(QLatin1Char(':'));
                    if (colon < 0 || line.left(colon).trimmed() == QStringLiteral("lo")) {
                        continue;
                    }
                    const QStringList f =
                        line.mid(colon + 1).split(QLatin1Char(' '), Qt::SkipEmptyParts);
                    if (f.size() >= 9) {
                        netRx += f.at(0).toLongLong();
                        netTx += f.at(8).toLongLong();
                    }
                }
                const double uptimeSecs =
                    readTextFile(QStringLiteral("/proc/uptime")).section(QLatin1Char(' '), 0, 0).toDouble();
                const double load1 =
                    readTextFile(QStringLiteral("/proc/loadavg")).section(QLatin1Char(' '), 0, 0).toDouble();
                QJsonArray apps;
                {
                    QProcess proc;
                    proc.start(QStringLiteral("ps"),
                               {QStringLiteral("-eo"), QStringLiteral("comm="),
                                QStringLiteral("--sort=-%cpu")});
                    if (proc.waitForStarted(500) && proc.waitForFinished(2500)) {
                        const QStringList lines =
                            QString::fromUtf8(proc.readAllStandardOutput())
                                .split(QLatin1Char('\n'), Qt::SkipEmptyParts);
                        for (const QString& line : lines) {
                            const QString name = line.trimmed();
                            if (!name.isEmpty() && apps.size() < 6) {
                                apps.append(name);
                            }
                        }
                    }
                }
                return {200,
                        {{QStringLiteral("cpuPercent"), cpuPct},
                         {QStringLiteral("memUsedPercent"), memUsedPct},
                         {QStringLiteral("memTotalMb"), memTotalKb / 1024},
                         {QStringLiteral("diskTotalGb"), storage.bytesTotal() / (1024 * 1024 * 1024)},
                         {QStringLiteral("diskFreeGb"), storage.bytesAvailable() / (1024 * 1024 * 1024)},
                         {QStringLiteral("battery"), batteryCacheText_},
                         {QStringLiteral("uptimeSecs"), static_cast<qint64>(uptimeSecs)},
                         {QStringLiteral("load1"), load1},
                         {QStringLiteral("netRxBytes"), netRx},
                         {QStringLiteral("netTxBytes"), netTx},
                         {QStringLiteral("apps"), apps}}};
            }
            if (method == QStringLiteral("GET") && path == QStringLiteral("/api/models")) {
                QStringList names;
                {
                    QProcess proc;
                    proc.start(QStringLiteral("ollama"), {QStringLiteral("list")});
                    if (proc.waitForStarted(1000) && proc.waitForFinished(3000)) {
                        for (const QString& line :
                             QString::fromUtf8(proc.readAllStandardOutput()).split(
                                 QLatin1Char('\n'), Qt::SkipEmptyParts)) {
                            const QString name = line.section(QLatin1Char(' '), 0, 0).trimmed();
                            if (!name.isEmpty() && name != QStringLiteral("NAME")) {
                                names.append(name);
                            }
                        }
                    }
                }
                QJsonArray modelsArr;
                for (const QString& n : names) {
                    modelsArr.append(n);
                }
                QJsonArray routesArr;
                for (const auto& e : aiModelEntries()) {
                    routesArr.append(QJsonObject{{QStringLiteral("label"), e.label},
                                                  {QStringLiteral("model"), e.model},
                                                  {QStringLiteral("available"), e.available}});
                }
                return {200,
                        {{QStringLiteral("current"), ollama_model_},
                         {QStringLiteral("models"), modelsArr},
                         {QStringLiteral("routes"), routesArr}}};
            }
            if (method == QStringLiteral("POST") && path == QStringLiteral("/api/model")) {
                const QString model = body.value(QStringLiteral("model")).toString().trimmed();
                if (model.isEmpty()) {
                    return {400, {{QStringLiteral("error"), QStringLiteral("empty model")}}};
                }
                ollama_model_ = model;
                model_router_.setOllamaModel(model);
                persistEnvValue(QStringLiteral("CODEBEAT_OLLAMA_MODEL"), model);
                pushNotification(QStringLiteral("AI model switched to %1, Sir").arg(model));
                return {200, {{QStringLiteral("ok"), true}, {QStringLiteral("current"), model}}};
            }
            if (method == QStringLiteral("POST") && path == QStringLiteral("/api/files/list")) {
                auto resolveAllowed = [this, &body](const QString& sub, QString& rootOut) -> QString {
                    const QString sharedRoot =
                        QStandardPaths::writableLocation(QStandardPaths::DownloadLocation) +
                        QStringLiteral("/Codebeat");
                    QStringList roots{sharedRoot, codebeatRootDir()};
                    if (body.value(QStringLiteral("root")).toString() ==
                        QStringLiteral("project")) {
                        roots = {codebeatRootDir(), sharedRoot};
                    }
                    for (const QString& root : roots) {
                        if (root.isEmpty()) {
                            continue;
                        }
                        const QString full = QDir::cleanPath(QDir(root).filePath(sub));
                        if (full == QDir(root).absolutePath() ||
                            full.startsWith(QDir(root).absolutePath() + QLatin1Char('/'))) {
                            rootOut = root;
                            return full;
                        }
                    }
                    return {};
                };
                QString rootUsed;
                const QString full = resolveAllowed(
                    body.value(QStringLiteral("path")).toString(), rootUsed);
                if (full.isEmpty() || !QFileInfo(full).isDir()) {
                    return {404, {{QStringLiteral("error"), QStringLiteral("directory not found")}}};
                }
                QJsonArray entries;
                const QFileInfoList infos = QDir(full).entryInfoList(
                    QDir::AllEntries | QDir::NoDotAndDotDot, QDir::DirsFirst | QDir::Name);
                for (const QFileInfo& info : infos) {
                    if (entries.size() >= 200) {
                        break;
                    }
                    entries.append(QJsonObject{
                        {QStringLiteral("name"), info.fileName()},
                        {QStringLiteral("isDir"), info.isDir()},
                        {QStringLiteral("size"), info.size()},
                        {QStringLiteral("modified"),
                         info.lastModified().toString(QStringLiteral("yyyy-MM-dd HH:mm"))}});
                }
                const QString rel = QDir(rootUsed).relativeFilePath(full);
                return {200,
                        {{QStringLiteral("path"), rel == QStringLiteral(".") ? QString{} : rel},
                         {QStringLiteral("root"), rootUsed == codebeatRootDir()
                                                     ? QStringLiteral("project")
                                                     : QStringLiteral("shared")},
                         {QStringLiteral("entries"), entries}}};
            }
            if (method == QStringLiteral("POST") && path == QStringLiteral("/api/standby")) {
                const bool on = body.value(QStringLiteral("enabled")).toBool(false);
                runQuickAction(on ? QStringLiteral("voice standby on") : QStringLiteral("voice standby off"));
                return {200,
                        {{QStringLiteral("ok"), true},
                         {QStringLiteral("standby"), standby_listening_enabled_}}};
            }
            if (method == QStringLiteral("POST") && path == QStringLiteral("/api/phone-status")) {
                phoneBatteryLevel_ = body.value(QStringLiteral("battery")).toInt(-1);
                phoneCharging_ = body.value(QStringLiteral("charging")).toBool(false);
                phoneModel_ = body.value(QStringLiteral("model")).toString();
                return {200, {{QStringLiteral("ok"), true}}};
            }
            if (path == QStringLiteral("/api/clipboard")) {
                if (method == QStringLiteral("GET")) {
                    return {200, {{QStringLiteral("text"), QGuiApplication::clipboard()->text()}}};
                }
                if (method == QStringLiteral("POST")) {
                    const QString t = body.value(QStringLiteral("text")).toString();
                    if (!t.isEmpty()) {
                        QGuiApplication::clipboard()->setText(t);
                    }
                    return {200,
                            {{QStringLiteral("ok"), true}, {QStringLiteral("length"), t.size()}}};
                }
            }
            if (method == QStringLiteral("POST") && path == QStringLiteral("/api/power")) {
                if (body.value(QStringLiteral("action")).toString() == QStringLiteral("lock")) {
                    const bool started =
                        QProcess::startDetached(QStringLiteral("loginctl"),
                                                {QStringLiteral("lock-session")}) ||
                        QProcess::startDetached(
                            QStringLiteral("gdbus"),
                            {QStringLiteral("call"), QStringLiteral("--session"),
                             QStringLiteral("--dest"), QStringLiteral("org.gnome.SessionManager"),
                             QStringLiteral("--object-path"),
                             QStringLiteral("/org/gnome/SessionManager"),
                             QStringLiteral("--method"),
                             QStringLiteral("org.gnome.SessionManager.Lock")}) ||
                        QProcess::startDetached(QStringLiteral("xdg-screensaver"),
                                                {QStringLiteral("lock")});
                    if (started) {
                        pushNotification(QStringLiteral("Phone locked the PC, Sir"));
                    }
                    return {200,
                            {{QStringLiteral("ok"), started}, {QStringLiteral("action"), QStringLiteral("lock")}}};
                }
                return {400, {{QStringLiteral("error"), QStringLiteral("unknown power action")}}};
            }
            if (method == QStringLiteral("POST") && path == QStringLiteral("/api/ha")) {
                const QString domain = body.value(QStringLiteral("domain")).toString().trimmed().toLower();
                const QString entity = body.value(QStringLiteral("entity")).toString().trimmed().toLower();
                const QString action = body.value(QStringLiteral("action")).toString().trimmed().toLower();
                static const QRegularExpression domainRe(QStringLiteral("^[a-z_]+$"));
                static const QRegularExpression entityRe(QStringLiteral("^[a-z0-9_.]*$"));
                if (!domainRe.match(domain).hasMatch() || !entityRe.match(entity).hasMatch() ||
                    (action != QStringLiteral("on") && action != QStringLiteral("off"))) {
                    return {400, {{QStringLiteral("error"), QStringLiteral("bad smart-home request")}}};
                }
                runSmartHomeAction(domain, entity, action);
                return {200,
                        {{QStringLiteral("ok"), true},
                         {QStringLiteral("configured"),
                          !qEnvironmentVariable("CODEBEAT_HA_URL").trimmed().isEmpty()}}};
            }
            if (method == QStringLiteral("POST") && path == QStringLiteral("/api/ring")) {
                phoneRingPending_ = true;
                return {200, {{QStringLiteral("ok"), true}}};
            }
            if (method == QStringLiteral("GET") && path == QStringLiteral("/api/phone-commands")) {
                QJsonArray commands;
                if (phoneRingPending_) {
                    commands.append(QStringLiteral("ring"));
                    phoneRingPending_ = false;
                }
                return {200, {{QStringLiteral("commands"), commands}}};
            }
            if (method == QStringLiteral("POST") && path == QStringLiteral("/api/media")) {
                const QString a = body.value(QStringLiteral("action")).toString();
                bool ok = false;
                if (a == QStringLiteral("volup")) {
                    ok = QProcess::startDetached(QStringLiteral("pactl"),
                                                 {QStringLiteral("set-sink-volume"),
                                                  QStringLiteral("@DEFAULT_SINK@"),
                                                  QStringLiteral("+5%")});
                } else if (a == QStringLiteral("voldn")) {
                    ok = QProcess::startDetached(QStringLiteral("pactl"),
                                                 {QStringLiteral("set-sink-volume"),
                                                  QStringLiteral("@DEFAULT_SINK@"),
                                                  QStringLiteral("-5%")});
                } else if (a == QStringLiteral("mute")) {
                    ok = QProcess::startDetached(QStringLiteral("pactl"),
                                                 {QStringLiteral("set-sink-mute"),
                                                  QStringLiteral("@DEFAULT_SINK@"),
                                                  QStringLiteral("toggle")});
                } else if (a == QStringLiteral("playpause")) {
                    ok = QProcess::startDetached(QStringLiteral("xdotool"),
                                                 {QStringLiteral("key"), QStringLiteral("XF86AudioPlay")});
                } else if (a == QStringLiteral("next")) {
                    ok = QProcess::startDetached(QStringLiteral("xdotool"),
                                                 {QStringLiteral("key"), QStringLiteral("XF86AudioNext")});
                } else if (a == QStringLiteral("prev")) {
                    ok = QProcess::startDetached(QStringLiteral("xdotool"),
                                                 {QStringLiteral("key"), QStringLiteral("XF86AudioPrev")});
                }
                return {200, {{QStringLiteral("ok"), ok}, {QStringLiteral("action"), a}}};
            }
            if (method == QStringLiteral("GET") && path == prefix) {
                QJsonArray arr;
                for (const auto& c : chatStore_.conversations()) {
                    arr.append(convToJson(c, false));
                }
                return {200, {{QStringLiteral("conversations"), arr}}};
            }
            if (method == QStringLiteral("POST") && path == prefix) {
                const QString id = chatStore_.createConversation(
                    body.value(QStringLiteral("title")).toString());
                chatStore_.save();
                const auto* conv = chatStore_.find(id);
                return {200, conv != nullptr ? convToJson(*conv, false)
                                             : QJsonObject{{QStringLiteral("id"), id}}};
            }
            if (path.startsWith(prefix + QLatin1Char('/'))) {
                const QString rest = path.mid(prefix.size() + 1);
                if (method == QStringLiteral("GET")) {
                    const auto* conv = chatStore_.find(rest);
                    if (conv == nullptr) {
                        return {404, {{QStringLiteral("error"), QStringLiteral("not found")}}};
                    }
                    return {200, convToJson(*conv, true)};
                }
                if (method == QStringLiteral("DELETE")) {
                    const bool wasActive = (rest == activeConversationId_);
                    if (!chatStore_.removeConversation(rest)) {
                        return {404, {{QStringLiteral("error"), QStringLiteral("not found")}}};
                    }
                    chatStore_.save();
                    if (wasActive) {
                        const auto convs = chatStore_.conversations();
                        activeConversationId_ = convs.isEmpty()
                            ? chatStore_.createConversation(QStringLiteral("New Chat"))
                            : convs.first().id;
                        chatStore_.setActiveId(activeConversationId_);
                        chatStore_.save();
                        loadChat();
                    } else {
                        refreshConversationsPanel();
                    }
                    return {200, {{QStringLiteral("ok"), true}}};
                }
                if (method == QStringLiteral("POST") && rest.endsWith(QStringLiteral("/rename"))) {
                    const QString id = rest.left(rest.size() - 7);
                    const QString title = body.value(QStringLiteral("title")).toString().trimmed();
                    if (title.isEmpty() || !chatStore_.renameConversation(id, title)) {
                        return {400, {{QStringLiteral("error"), QStringLiteral("bad rename")}}};
                    }
                    chatStore_.save();
                    refreshConversationsPanel();
                    return {200, {{QStringLiteral("ok"), true}}};
                }
            }
            return {404, {{QStringLiteral("error"), QStringLiteral("not found")}}};
        },
        [this](const QString& conversationId, const QString& text,
               std::function<void(const QJsonObject&)> respond) {
            ensureChatStoreLoaded();
            QString convId = conversationId;
            const auto* existing = convId.isEmpty() ? nullptr : chatStore_.find(convId);
            if (existing == nullptr) {
                convId = chatStore_.createConversation(QStringLiteral("New Chat"));
                chatStore_.save();
                existing = chatStore_.find(convId);
            }
            // Replay recent turns as model history.
            QJsonArray history;
            if (existing != nullptr) {
                QTextDocument doc;
                doc.setHtml(existing->html);
                QList<QPair<QString, QString>> turns;
                // Labels glued to the previous block ("...)You: ...") must
                // still split into turns (mirrors the companion client).
                QString plainHistory = doc.toPlainText();
                for (const QString& label : {QStringLiteral("You:"), QStringLiteral("Codebeat:")}) {
                    for (int i = plainHistory.indexOf(label, 1); i > 0;) {
                        if (plainHistory.at(i - 1) != QLatin1Char('\n')) {
                            plainHistory.insert(i, QLatin1Char('\n'));
                        }
                        i = plainHistory.indexOf(label, i + label.size() + 1);
                    }
                }
                for (const auto& line : plainHistory.split('\n')) {
                    const QString t = line.trimmed();
                    if (t.startsWith(QStringLiteral("You:"))) {
                        turns.append({QStringLiteral("user"), t.mid(4).trimmed()});
                    } else if (t.startsWith(QStringLiteral("Codebeat:"))) {
                        QString bodyText = t.mid(9).trimmed();
                        if (bodyText.startsWith(QStringLiteral("Replying…"))) {
                            bodyText = bodyText.mid(9).trimmed();
                        }
                        if (!bodyText.isEmpty()) {
                            turns.append({QStringLiteral("assistant"), bodyText});
                        }
                    }
                }
                while (turns.size() > 12) {
                    turns.removeFirst();
                }
                for (const auto& turn : turns) {
                    if (!history.isEmpty() &&
                        history.last().toObject().value(QStringLiteral("role")).toString() == turn.first) {
                        auto lastObj = history.last().toObject();
                        lastObj.insert(QStringLiteral("content"),
                                       lastObj.value(QStringLiteral("content")).toString() +
                                           QStringLiteral("\n") + turn.second);
                        history.replace(history.size() - 1, lastObj);
                    } else {
                        history.append(QJsonObject{{QStringLiteral("role"), turn.first},
                                                   {QStringLiteral("content"), turn.second}});
                    }
                }
            }
            const QString promptText = text.trimmed();
            const QString convModel = existing != nullptr ? existing->model : QString{};
            const QString autoModel = convModel.isEmpty() ? pickAutoModel(promptText) : QString{};
            QPointer<MainWindow> self(this);
            auto future = QtConcurrent::run([self, history, promptText, convModel, autoModel, convId, respond]() {
                if (!self) {
                    return;
                }
                self->model_router_.setOllamaModel(!convModel.isEmpty() ? convModel
                                              : (!autoModel.isEmpty() ? autoModel : self->ollama_model_));
                QString reply = self->model_router_.chatWithTools(
                    promptText, history, {}, codebeat::ai::ModelRouter::TokenCallback{},
                    [](const codebeat::ai::ModelRouter::ToolCall&) { return QString{}; });
                if (looksLikeRefusalText(reply)) {
                    const QString retryPrompt =
                        QStringLiteral("This is a benign educational topic. Explain it helpfully, clearly and in detail:\n\n") + promptText;
                    const QString retry = self->model_router_.chatWithTools(
                        retryPrompt, history, {}, codebeat::ai::ModelRouter::TokenCallback{},
                        [](const codebeat::ai::ModelRouter::ToolCall&) { return QString{}; });
                    if (!retry.isEmpty() && !looksLikeRefusalText(retry)) {
                        reply = retry;
                    }
                }
                QMetaObject::invokeMethod(
                    self.data(),
                    [self, convId, promptText, reply, respond]() {
                        if (!self) {
                            return;
                        }
                        if (reply.trimmed().isEmpty()) {
                            respond({{QStringLiteral("error"), QStringLiteral("empty reply — is Ollama running?")}});
                            return;
                        }
                        self->ensureChatStoreLoaded();
                        const auto* conv = self->chatStore_.find(convId);
                        if (conv == nullptr) {
                            respond({{QStringLiteral("error"), QStringLiteral("conversation gone")}});
                            return;
                        }
                        QTextDocument doc;
                        doc.setHtml(conv->html);
                        QTextCursor cursor(&doc);
                        cursor.movePosition(QTextCursor::End);
                        cursor.insertHtml(
                            QStringLiteral("<p><span style='color:#00ffff;font-weight:bold;'>You:</span> %1</p>")
                                .arg(promptText.toHtmlEscaped()));
                        cursor.insertHtml(
                            QStringLiteral("<p><span style='color:#ff7ab8;font-weight:bold;'>Codebeat:</span> </p>") +
                            codebeat::dashboard::markdown::toHtml(reply));
                        const QString newHtml = doc.toHtml();
                        self->chatStore_.upsertHtml(convId, newHtml);
                        self->chatStore_.save();
                        if (convId == self->activeConversationId_) {
                            self->chatView_->setHtml(newHtml);
                        }
                        self->refreshConversationsPanel();
                        respond({{QStringLiteral("reply"), reply},
                                 {QStringLiteral("conversationId"), convId}});
                    },
                    Qt::QueuedConnection);
            });
            (void)future;
        },
        [this](const QByteArray& wav, std::function<void(const QString&)> done) {
            const QString path = QDir::tempPath() + "/codebeat_phone_stt.wav";
            QFile f(path);
            if (!f.open(QIODevice::WriteOnly) || f.write(wav) < 0) {
                done(QString{});
                return;
            }
            f.close();
            const QString python = resolvePythonBin();
            const QString model = qEnvironmentVariable("CODEBEAT_WHISPER_MODEL").trimmed().isEmpty()
                ? QStringLiteral("base.en")
                : qEnvironmentVariable("CODEBEAT_WHISPER_MODEL").trimmed();
            QPointer<MainWindow> self(this);
            auto future = QtConcurrent::run([self, python, path, model, done]() {
                if (!self) {
                    return;
                }
                QProcess proc;
                proc.start(python,
                           {QStringLiteral("-c"),
                            QStringLiteral("import whisper,sys,collections\n"
                                           "m=whisper.load_model(sys.argv[2])\n"
                                           "t=m.transcribe(sys.argv[1], fp16=False, verbose=False)['text'].strip()\n"
                                           "w=t.split()\n"
                                           "if len(w)>=8:\n"
                                           "    top=collections.Counter(x.lower().strip('.,!?') for x in w).most_common(1)[0]\n"
                                           "    if top[1]/len(w)>0.55: t=''\n"
                                           "print(t)"),
                            path, model});
                if (!proc.waitForStarted(5000) || !proc.waitForFinished(120000)) {
                    proc.kill();
                    QMetaObject::invokeMethod(self.data(), [self, done]() {
                        if (self) {
                            done(QString{});
                        }
                    }, Qt::QueuedConnection);
                    return;
                }
                const QString text = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
                QMetaObject::invokeMethod(self.data(), [self, done, text]() {
                    if (self) {
                        done(text);
                    }
                }, Qt::QueuedConnection);
            });
            (void)future;
        },
        [this](const QString& text, std::function<void(const QByteArray&)> done) {
            // Speech-out for the phone: synthesize on the PC (ffmpeg's flite
            // voices — no espeak/piper binaries on this machine) and return
            // WAV bytes; the phone plays them with QMediaPlayer.
            const QString clean = text.trimmed().left(800);
            if (clean.isEmpty()) {
                done(QByteArray{});
                return;
            }
            const QString outPath = QDir::tempPath() + "/codebeat_phone_tts.wav";
            QPointer<MainWindow> self(this);
            auto future = QtConcurrent::run([self, clean, outPath, done]() {
                if (!self) {
                    return;
                }
                QString esc = clean;
                esc.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
                esc.replace(QLatin1Char('\''), QStringLiteral("\\'"));
                esc.replace(QLatin1Char(':'), QStringLiteral("\\:"));
                esc.replace(QLatin1Char(';'), QStringLiteral("\\;"));
                esc.replace(QLatin1Char(','), QStringLiteral("\\,"));
                esc.replace(QLatin1Char('['), QStringLiteral("\\["));
                esc.replace(QLatin1Char(']'), QStringLiteral("\\]"));
                esc.replace(QLatin1Char('\n'), QLatin1Char(' '));
                QByteArray audio;
                QProcess proc;
                proc.start(QStringLiteral("ffmpeg"),
                           {QStringLiteral("-loglevel"), QStringLiteral("error"),
                            QStringLiteral("-y"), QStringLiteral("-f"), QStringLiteral("lavfi"),
                            QStringLiteral("-i"),
                            QStringLiteral("flite=text='%1':voice=slt").arg(esc),
                            QStringLiteral("-ar"), QStringLiteral("22050"),
                            QStringLiteral("-ac"), QStringLiteral("1"), outPath});
                if (proc.waitForStarted(5000) && proc.waitForFinished(60000) &&
                    proc.exitCode() == 0) {
                    QFile f(outPath);
                    if (f.open(QIODevice::ReadOnly)) {
                        audio = f.readAll();
                        f.close();
                    }
                }
                QMetaObject::invokeMethod(self.data(), [self, done, audio]() {
                    if (self) {
                        done(audio);
                    }
                }, Qt::QueuedConnection);
            });
            (void)future;
        },
        [this](const QString& filename, const QByteArray& bytes,
               std::function<void(const QJsonObject&)> respond) {
            QString safe = QFileInfo(filename).fileName().trimmed();
            if (safe.isEmpty() || safe == QStringLiteral(".") || safe == QStringLiteral("..")) {
                safe = QStringLiteral("shared_file");
            }
            QString dir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
            if (dir.isEmpty()) {
                dir = QDir::homePath();
            }
            dir += QStringLiteral("/Codebeat");
            QDir().mkpath(dir);
            QString path = dir + QLatin1Char('/') + safe;
            const QString stem = QFileInfo(safe).completeBaseName();
            const QString suffix = QFileInfo(safe).suffix();
            for (int n = 2; QFileInfo::exists(path); ++n) {
                path = dir + QLatin1Char('/') + stem +
                       QStringLiteral(" (%1)").arg(n) +
                       (suffix.isEmpty() ? QString{} : QLatin1Char('.') + suffix);
            }
            QFile f(path);
            bool ok = f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size();
            f.close();
            if (ok) {
                pushNotification(QStringLiteral("Phone sent a file: %1").arg(safe));
            }
            respond({{QStringLiteral("ok"), ok},
                     {QStringLiteral("path"), ok ? path : QString{}},
                     {QStringLiteral("size"), bytes.size()}});
        },
        [this](const QString& name, const QString& subdir,
               std::function<void(const QByteArray&)> done) {
            // subdir format: "<rootTag>:<relative/path>" (rootTag shared|project)
            QString tag = QStringLiteral("shared");
            QString rel = subdir;
            const int colonIdx = subdir.indexOf(QLatin1Char(':'));
            if (colonIdx > 0) {
                tag = subdir.left(colonIdx);
                rel = subdir.mid(colonIdx + 1);
            }
            const QString sharedRoot =
                QStandardPaths::writableLocation(QStandardPaths::DownloadLocation) +
                QStringLiteral("/Codebeat");
            const QStringList roots = tag == QStringLiteral("project")
                                          ? QStringList{codebeatRootDir(), sharedRoot}
                                          : QStringList{sharedRoot, codebeatRootDir()};
            const QString cleanName = QFileInfo(name).fileName();
            QString full;
            for (const QString& root : roots) {
                if (root.isEmpty()) {
                    continue;
                }
                const QString inner =
                    rel.isEmpty() ? cleanName : rel + QLatin1Char('/') + cleanName;
                const QString candidate = QDir::cleanPath(QDir(root).filePath(inner));
                if ((candidate == QDir(root).absolutePath() ||
                     candidate.startsWith(QDir(root).absolutePath() + QLatin1Char('/'))) &&
                    QFileInfo(candidate).isFile()) {
                    full = candidate;
                    break;
                }
            }
            if (full.isEmpty() || QFileInfo(full).size() > 32 * 1024 * 1024) {
                done(QByteArray{});
                return;
            }
            QFile f(full);
            done(f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray{});
        },
        [this](const QString& session, const QString& command,
               std::function<void(const QJsonObject&)> respond) {
            const QString cwd = terminalCwd_.value(session, QDir::homePath());
            QPointer<MainWindow> self(this);
            auto future = QtConcurrent::run([self, cwd, command, session, respond]() {
                if (!self) {
                    return;
                }
                QString escCwd = cwd;
                escCwd.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
                const QString script =
                    QStringLiteral("cd -- '%1' 2>/dev/null || cd ~; %2; "
                                   "printf '\\n__CB_PWD__:%s\\n' \"$PWD\"")
                        .arg(escCwd, command);
                QProcess proc;
                proc.start(QStringLiteral("bash"), {QStringLiteral("-lc"), script});
                const bool finished = proc.waitForStarted(5000) && proc.waitForFinished(120000);
                QString out = finished ? QString::fromUtf8(proc.readAllStandardOutput()) +
                                             QString::fromUtf8(proc.readAllStandardError())
                                       : QStringLiteral("[timeout]");
                const int exitCode = finished ? proc.exitCode() : -1;
                QString newCwd = cwd;
                const QString marker = QStringLiteral("__CB_PWD__:");
                const int mi = out.lastIndexOf(marker);
                if (mi >= 0) {
                    newCwd = out.mid(mi + marker.size()).trimmed().split(QLatin1Char('\n')).first();
                    out = out.left(mi).trimmed();
                }
                QMetaObject::invokeMethod(
                    self.data(),
                    [self, session, newCwd, out, exitCode, respond]() {
                        if (!self) {
                            return;
                        }
                        self->terminalCwd_.insert(session, newCwd);
                        QString trimmed = out;
                        if (trimmed.size() > 60000) {
                            trimmed = trimmed.left(30000) + QStringLiteral("\n...[truncated]...\n") +
                                      trimmed.right(30000);
                        }
                        respond({{QStringLiteral("output"), trimmed},
                                 {QStringLiteral("exitCode"), exitCode},
                                 {QStringLiteral("cwd"), newCwd},
                                 {QStringLiteral("session"), session}});
                    },
                    Qt::QueuedConnection);
            });
            (void)future;
        });

    bool ok = false;
    const int portVal = qEnvironmentVariableIntValue("CODEBEAT_SYNC_PORT", &ok);
    const quint16 port = (ok && portVal > 0 && portVal < 65536) ? static_cast<quint16>(portVal) : 8765;
    if (syncServer_->listen(port)) {
        qInfo() << "[sync] phone companion listening on port" << syncServer_->port();
    } else {
        qWarning() << "[sync] failed to listen on port" << port;
    }

    // LAN discovery beacon: phones listening on UDP 8766 learn our current
    // address automatically (survives DHCP changes; no manual IP entry).
    if (syncServer_->isListening()) {
        if (syncBeaconSocket_ == nullptr) {
            syncBeaconSocket_ = new QUdpSocket(this);
        }
        if (syncBeaconTimer_ == nullptr) {
            syncBeaconTimer_ = new QTimer(this);
            connect(syncBeaconTimer_, &QTimer::timeout, this, [this]() {
                if (syncBeaconSocket_ == nullptr || syncServer_ == nullptr) {
                    return;
                }
                const QByteArray payload = QStringLiteral("CODEBEAT1 %1")
                                               .arg(syncServer_->port())
                                               .toUtf8();
                syncBeaconSocket_->writeDatagram(payload, QHostAddress::Broadcast, 8766);
                syncBeaconSocket_->writeDatagram(payload, QHostAddress::LocalHost, 8766);
            });
        }
        syncBeaconTimer_->start(4000);
        // Fire one beacon right away:
        const QByteArray payload =
            QStringLiteral("CODEBEAT1 %1").arg(syncServer_->port()).toUtf8();
        syncBeaconSocket_->writeDatagram(payload, QHostAddress::Broadcast, 8766);
        syncBeaconSocket_->writeDatagram(payload, QHostAddress::LocalHost, 8766);
    }
}

void MainWindow::stopSyncServer() {
    if (syncBeaconTimer_ != nullptr) {
        syncBeaconTimer_->stop();
    }
    if (syncBeaconSocket_ != nullptr) {
        syncBeaconSocket_->close();
        syncBeaconSocket_->deleteLater();
        syncBeaconSocket_ = nullptr;
    }
    if (syncServer_ != nullptr) {
        syncServer_->stop();
    }
}

QString MainWindow::morningBriefingText() {
    const int hour = QTime::currentTime().hour();
    const QString greetingWord =
        (hour < 12) ? QStringLiteral("Good morning") : (hour < 17) ? QStringLiteral("Good afternoon") : QStringLiteral("Good evening");

    QStringList parts;
    parts.append(QStringLiteral("%1, Sir").arg(greetingWord));

    const qint64 now = QDateTime::currentSecsSinceEpoch();
    int dueCount = 0;
    QString firstDueText;
    QString nextText;
    qint64 nextDue = 0;
    for (const auto& r : reminders_) {
        if (r.due_epoch_secs <= now) {
            ++dueCount;
            if (firstDueText.isEmpty()) {
                firstDueText = r.text;
            }
        } else if (nextDue == 0 || r.due_epoch_secs < nextDue) {
            nextDue = r.due_epoch_secs;
            nextText = r.text;
        }
    }
    if (dueCount > 0) {
        parts.append(QStringLiteral("%1 reminder(s) due%2")
                         .arg(dueCount)
                         .arg(firstDueText.isEmpty() ? QString{} : QStringLiteral(": ") + firstDueText));
    } else if (!nextText.isEmpty()) {
        parts.append(QStringLiteral("Next reminder at %1: %2")
                         .arg(QDateTime::fromSecsSinceEpoch(nextDue).toString(QStringLiteral("HH:mm")), nextText));
    }

    {
        // Today's remaining agenda, so the briefing doubles as the day's plan.
        QList<const Reminder*> todayItems;
        for (const auto& r : reminders_) {
            const auto dt = QDateTime::fromSecsSinceEpoch(r.due_epoch_secs);
            if (dt.date() == QDate::currentDate() && r.due_epoch_secs > now) {
                todayItems.push_back(&r);
            }
        }
        std::sort(todayItems.begin(), todayItems.end(),
                  [](const Reminder* a, const Reminder* b) { return a->due_epoch_secs < b->due_epoch_secs; });
        if (todayItems.size() > 1) {
            QStringList agenda;
            for (const Reminder* r : todayItems) {
                if (agenda.size() >= 4) {
                    break;
                }
                agenda.append(QDateTime::fromSecsSinceEpoch(r->due_epoch_secs).toString(QStringLiteral("HH:mm")) +
                              QStringLiteral(" ") + r->text);
            }
            parts.append(QStringLiteral("Today: ") + agenda.join(QStringLiteral("; ")));
        }
    }

    const int unread = static_cast<int>(notifications_.size()) - notificationsReadMark_;
    if (unread > 0) {
        parts.append(QStringLiteral("%1 unread notification(s)").arg(unread));
    }

    if (haveSnapshot_) {
        const double freeGb = lastSnapshot_.diskTotalGb - lastSnapshot_.diskUsedGb;
        if (lastSnapshot_.diskTotalGb > 0) {
            parts.append(QStringLiteral("Disk: %1 GB free%2")
                             .arg(freeGb, 0, 'f', 0)
                             .arg(freeGb < 10.0 ? QStringLiteral(" — time to clean up, Sir") : QString{}));
        }
    }

    if (!batteryCacheText_.isEmpty()) {
        parts.append(batteryCacheText_);
    }

    if (phoneBatteryLevel_ >= 0) {
        parts.append(QStringLiteral("Phone battery: %1% (%2)")
                         .arg(phoneBatteryLevel_)
                         .arg(phoneCharging_ ? QStringLiteral("charging") : QStringLiteral("not charging")));
    }

    ensureChatStoreLoaded();
    const auto convs = chatStore_.conversations();
    if (!convs.isEmpty()) {
        parts.append(QStringLiteral("Latest chat: %1").arg(convs.first().title));
    }

    return parts.join(QStringLiteral(". ")) + QStringLiteral(".");
}

void MainWindow::refreshTasksPanel() {
    if (tasksPanel_ == nullptr) {
        return;
    }
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    QList<TaskItemInfo> items;
    for (int i = 0; i < static_cast<int>(reminders_.size()); ++i) {
        const auto& r = reminders_.at(i);
        items.append({r.text, r.due_epoch_secs, r.due_epoch_secs <= now, i});
    }
    std::sort(items.begin(), items.end(),
              [](const TaskItemInfo& a, const TaskItemInfo& b) { return a.dueEpoch < b.dueEpoch; });
    tasksPanel_->setTasks(items);
}

void MainWindow::refreshBatteryCacheAsync() {
    if (batteryProc_ != nullptr) {
        return;
    }
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    if (!batteryCacheText_.isEmpty() && now - batteryCacheAtSecs_ < 60) {
        return;
    }
    auto* proc = new QProcess(this);
    batteryProc_ = proc;
    QObject::connect(proc, &QProcess::finished, this, [this, proc](int, QProcess::ExitStatus) {
        const QString out = QString::fromUtf8(proc->readAllStandardOutput());
        QString pct;
        QString state;
        for (const auto& line : out.split('\n')) {
            const QString t = line.trimmed();
            if (t.startsWith(QStringLiteral("percentage:"))) {
                pct = t.mid(11).trimmed();
            } else if (t.startsWith(QStringLiteral("state:"))) {
                state = t.mid(6).trimmed();
            }
        }
        if (!pct.isEmpty()) {
            batteryCacheText_ = QStringLiteral("Battery %1%2").arg(pct, state.isEmpty() ? QString{} : QStringLiteral(" (%1)").arg(state));
        }
        batteryCacheAtSecs_ = QDateTime::currentSecsSinceEpoch();
        batteryProc_ = nullptr;
        proc->deleteLater();
        if (briefingText_ != nullptr && !briefingDismissed_) {
            briefingText_->setText(morningBriefingText());
        }
    });
    QObject::connect(proc, &QProcess::errorOccurred, this, [this, proc](QProcess::ProcessError) {
        batteryCacheAtSecs_ = QDateTime::currentSecsSinceEpoch();
        batteryProc_ = nullptr;
        proc->deleteLater();
    });
    proc->start(QStringLiteral("bash"),
                {QStringLiteral("-lc"), QStringLiteral("upower -i \"$(upower -e 2>/dev/null | grep -i battery | head -n 1)\" 2>/dev/null")});
}

void MainWindow::refreshDashboardData() {
    if (heroClockLabel_ != nullptr) {
        heroClockLabel_->setText(QDateTime::currentDateTime().toString("hh:mm AP"));
    }
    const auto snap = systemStats_->sample();
    lastSnapshot_ = snap;
    haveSnapshot_ = true;
if (statStrip_ != nullptr) {
        statStrip_->updateStats(snap);
    }
    rightRail_->updateSystemStats(snap);
    dashboardStatusBar_->updateStats(snap);
    monitorPanel_->updateStats(snap);

    rightRail_->setTasks(reminderSummaries());
    refreshTasksPanel();
    refreshWorklogPanel();
    rightRail_->setMemoryFacts(recentLearnedFacts());
    rightRail_->setNotifications(recentNotifications());
    if (recentProjectsPanel_ != nullptr) {
        recentProjectsPanel_->refreshProjects();
    }
    if (memoryCardPanel_ != nullptr) {
        memoryCardPanel_->setMemoryInfo(recentLearnedFacts(200).size(),
                                        loadProfile().value(QStringLiteral("goals")).toArray().size());
    }
    if (briefingText_ != nullptr && !briefingDismissed_) {
        briefingText_->setText(morningBriefingText());
        refreshBatteryCacheAsync();
    }
    updateAiHomeSurface();
}

void MainWindow::checkAmbientAwareness() {
    if (chatView_ == nullptr) {
        return;
    }

    // VS Code left open a long time — nudge to save/commit (once per session).
    if (!ambientVsCodeNagged_) {
        QProcess proc;
        proc.start("bash", {"-lc", "ps -eo etimes,comm | grep -w code | awk '{print $1}' | sort -rn | head -1"});
        if (proc.waitForFinished(4000)) {
            const auto out = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
            bool ok = false;
            const qint64 elapsedSecs = out.toLongLong(&ok);
            if (ok && elapsedSecs >= 4 * 3600) {
                ambientVsCodeNagged_ = true;
                chatView_->append(QString("<span style='color: #ff6b9d; font-weight: bold;'>[Codebeat]</span> "
                                           "VS Code has been open for %1 hours. Want me to run `code status` "
                                           "or commit your work?")
                                       .arg(elapsedSecs / 3600));
                pushNotification(QString("VS Code open %1h — consider committing").arg(elapsedSecs / 3600));
            }
        }
    }

    // Low battery — warn once per session while discharging.
    if (!ambientLowBatteryNagged_) {
        QProcess proc;
        proc.start("bash", {"-lc",
                             "upower -i $(upower -e | grep BAT | head -1) 2>/dev/null | "
                             "grep -E 'state|percentage'"});
        if (proc.waitForFinished(4000)) {
            const auto out = QString::fromUtf8(proc.readAllStandardOutput());
            const bool discharging = out.contains("discharging", Qt::CaseInsensitive);
            const auto pctMatch = QRegularExpression(R"((\d+)%)").match(out);
            if (discharging && pctMatch.hasMatch() && pctMatch.captured(1).toInt() <= 15) {
                ambientLowBatteryNagged_ = true;
                chatView_->append(QString("<span style='color: #ff6b9d; font-weight: bold;'>[Codebeat]</span> "
                                           "Battery is at %1%% and dropping — might want to plug in.")
                                       .arg(pctMatch.captured(1)));
                pushNotification(QString("Battery at %1%% — plug in soon").arg(pctMatch.captured(1)));
            }
        }
    }
}

QJsonArray MainWindow::pluginCommandsSnapshot() {
    ensurePluginCommandsLoaded();
    return plugin_commands_;
}

QStringList MainWindow::recentLearnedFacts(int max) {
    ensureKnowledgeLoaded();
    QStringList out;
    const int start = std::max(0, static_cast<int>(knowledge_corpus_.size()) - max);
    for (int i = static_cast<int>(knowledge_corpus_.size()) - 1; i >= start; --i) {
        out.push_back(knowledge_corpus_[static_cast<std::size_t>(i)]);
    }
    return out;
}

QStringList MainWindow::recentConversation(int max) const {
    QStringList out;
    for (const auto& line : memory_.recent(static_cast<std::size_t>(std::max(0, max)))) {
        out.push_back(QString::fromStdString(line));
    }
    return out;
}

QStringList MainWindow::reminderSummaries() const {
    QStringList out;
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    for (const auto& reminder : reminders_) {
        const qint64 delta = reminder.due_epoch_secs - now;
        QString when;
        if (reminder.notified) {
            when = "Done";
        } else if (delta <= 0) {
            when = "Overdue";
        } else if (delta < 3600) {
            when = QString("in %1m").arg(std::max<qint64>(1, delta / 60));
        } else if (delta < 86400) {
            when = QString("in %1h").arg(delta / 3600);
        } else {
            when = QDateTime::fromSecsSinceEpoch(reminder.due_epoch_secs).toString("MMM d, h:mm AP");
        }
        out.push_back(reminder.text + "\t" + when);
    }
    return out;
}

QStringList MainWindow::recentHeardCommands(int max) const {
    QStringList out;
    const int start = std::max(heardQueueReadMark_, static_cast<int>(heard_queue_.size()) - max);
    for (int i = heard_queue_.size() - 1; i >= start; --i) {
        out.push_back(heard_queue_.at(i));
    }
    return out;
}

void MainWindow::setFocusModeEnabled(bool enabled) {
    if (enabled == focusMode_) {
        if (settingsPage_ != nullptr) {
            settingsPage_->setFocusMode(enabled);
        }
        return;
    }
    focusMode_ = enabled;
    persistEnvValue(QStringLiteral("CODEBEAT_FOCUS_MODE"),
                    enabled ? QStringLiteral("1") : QStringLiteral("0"));
    if (settingsPage_ != nullptr) {
        settingsPage_->setFocusMode(enabled);
    }
    if (!enabled && queuedFocusNotifications_ > 0) {
        const int held = queuedFocusNotifications_;
        queuedFocusNotifications_ = 0;
        pushNotification(QStringLiteral("Focus mode off, Sir. %1 notification(s) arrived while you were focusing.")
                             .arg(held));
    } else if (!enabled) {
        queuedFocusNotifications_ = 0;
    }
}

void MainWindow::checkScheduledBriefings() {
    const QString slotSpec = qEnvironmentVariable("CODEBEAT_BRIEFING_TIMES").trimmed();
    const QStringList slotList =
        slotSpec.isEmpty() ? QStringList{QStringLiteral("08:00"), QStringLiteral("20:00")}
                           : slotSpec.split(QLatin1Char(','), Qt::SkipEmptyParts);
    const QDateTime now = QDateTime::currentDateTime();
    for (const QString& raw : slotList) {
        const QTime at = QTime::fromString(raw.trimmed(), QStringLiteral("HH:mm"));
        if (!at.isValid()) {
            continue;
        }
        const QDateTime slotAt(QDate::currentDate(), at);
        const qint64 delta = slotAt.secsTo(now);
        if (delta < 0 || delta > 120) {
            continue;
        }
        const QString key = now.date().toString(QStringLiteral("yyyy-MM-dd")) + QLatin1Char(' ') +
                            at.toString(QStringLiteral("HH:mm"));
        if (firedBriefingSlots_.contains(key)) {
            continue;
        }
        firedBriefingSlots_.append(key);
        while (firedBriefingSlots_.size() > 40) {
            firedBriefingSlots_.removeFirst();
        }
        const QString briefing = morningBriefingText();
        const bool idleLong = lastUserActivitySecs_ > 0 &&
                              (now.toSecsSinceEpoch() - lastUserActivitySecs_ > 15 * 60);
        pushNotification(idleLong
                             ? QStringLiteral("Briefing (silent, you seem away): %1").arg(briefing)
                             : briefing);
        if (!idleLong) {
            speakText(briefing);
        }
    }
}

void MainWindow::pushNotification(const QString& text) {
    notifications_.push_back(QDateTime::currentDateTime().toString("HH:mm") + "  " + text);
    while (notifications_.size() > 30) {
        notifications_.pop_front();
        if (notificationsReadMark_ > 0) {
            --notificationsReadMark_;
        }
    }
    if (focusMode_) {
        // Recorded in history, but held silently: no unread badge bump.
        ++queuedFocusNotifications_;
        notificationsReadMark_ = static_cast<int>(notifications_.size());
    }
    if (navSidebar_ != nullptr) {
        const int unread = static_cast<int>(notifications_.size()) - notificationsReadMark_;
        navSidebar_->setBadge("chat", unread > 0 ? QString::number(unread) : QString());
    }
    if (rightRail_ != nullptr) {
        rightRail_->setNotifications(recentNotifications());
    }
}

QStringList MainWindow::recentNotifications(int max) const {
    QStringList out;
    const int start = std::max(0, static_cast<int>(notifications_.size()) - max);
    for (int i = notifications_.size() - 1; i >= start; --i) {
        out.push_back(notifications_.at(i));
    }
    return out;
}

void MainWindow::markNotificationsRead() {
    heardQueueReadMark_ = heard_queue_.size();
    notificationsReadMark_ = notifications_.size();
    if (navSidebar_ != nullptr) {
        navSidebar_->setBadge("chat", QString());
    }
}

QString MainWindow::safetySummary() {
    return loadSafetyPolicy();
}

QString MainWindow::voiceAuditLogTail(int maxLines) const {
    const QString appDir = QCoreApplication::applicationDirPath();
    QDir root(appDir);
    root.cdUp();
    const QString logPath = root.absoluteFilePath("data/logs/voice_commands.log");

    QFile f(logPath);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return "No voice audit log yet — it's created the first time you issue a voice command.";
    }

    QStringList lines;
    QTextStream in(&f);
    while (!in.atEnd()) {
        lines.push_back(in.readLine());
    }
    const int start = std::max(0, static_cast<int>(lines.size()) - maxLines);
    return lines.mid(start).join("\n");
}

QList<codebeat::ai::ModelRouter::ModelEntry> MainWindow::aiModelEntries() const {
    return model_router_.modelEntries();
}

QString MainWindow::pickAutoModel(const QString& prompt) {
    if (qEnvironmentVariable("CODEBEAT_AUTO_MODEL").trimmed() == QStringLiteral("0")) {
        return {};
    }
    const QString lower = prompt.toLower();
    static const QStringList codeKeys = {
        QStringLiteral("code"), QStringLiteral("compile"), QStringLiteral("debug"),
        QStringLiteral("bug"), QStringLiteral("fix the"), QStringLiteral("function"),
        QStringLiteral("class "), QStringLiteral("method"), QStringLiteral("script"),
        QStringLiteral("python"), QStringLiteral("c++"), QStringLiteral("java"),
        QStringLiteral("sql"), QStringLiteral("regex"), QStringLiteral("docker"),
        QStringLiteral("stack trace"), QStringLiteral("build error"), QStringLiteral("segfault"),
        QStringLiteral("refactor"), QStringLiteral("unit test")};
    bool codeLike = false;
    for (const QString& key : codeKeys) {
        if (lower.contains(key)) {
            codeLike = true;
            break;
        }
    }
    const QString wanted = codeLike ? QStringLiteral("Coding")
                             : (prompt.trimmed().size() < 40 ? QStringLiteral("Fast") : QString{});
    if (wanted.isEmpty()) {
        return {};
    }
    for (const auto& entry : aiModelEntries()) {
        if (entry.label == wanted && entry.available && !entry.model.trimmed().isEmpty()) {
            return entry.model;
        }
    }
    return {};
}

void MainWindow::runSmartHomeAction(const QString& domain, const QString& entityId,
                                    const QString& action) {
    const QString base = qEnvironmentVariable("CODEBEAT_HA_URL").trimmed();
    const QString token = qEnvironmentVariable("CODEBEAT_HA_TOKEN").trimmed();
    if (base.isEmpty()) {
        pushNotification(QStringLiteral("Smart home not configured, Sir. Set CODEBEAT_HA_URL in .env"));
        return;
    }
    const QString verb = action == QStringLiteral("on") ? QStringLiteral("turn_on")
                                                        : QStringLiteral("turn_off");
    QPointer<MainWindow> self(this);
    auto future = QtConcurrent::run([self, base, token, domain, entityId, verb, action]() {
        if (!self) {
            return;
        }
        QJsonObject payload;
        if (!entityId.isEmpty()) {
            payload.insert(QStringLiteral("entity_id"), entityId);
        }
        QProcess proc;
        proc.start(QStringLiteral("curl"),
                   {QStringLiteral("-s"), QStringLiteral("-m"), QStringLiteral("15"),
                    QStringLiteral("-w"), QStringLiteral("\n%{http_code}"),
                    QStringLiteral("-X"), QStringLiteral("POST"),
                    base + QStringLiteral("/api/services/") + domain + QLatin1Char('/') + verb,
                    QStringLiteral("-H"),
                    QStringLiteral("Authorization: Bearer ") + token,
                    QStringLiteral("-H"), QStringLiteral("Content-Type: application/json"),
                    QStringLiteral("-d"),
                    QString::fromUtf8(QJsonDocument(payload).toJson(QJsonDocument::Compact))});
        bool ok = false;
        QString httpCode;
        if (proc.waitForStarted(5000) && proc.waitForFinished(20000)) {
            const QString out = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
            httpCode = out.section(QLatin1Char('\n'), -1).trimmed();
            ok = proc.exitCode() == 0 && (httpCode == QStringLiteral("200") ||
                                          httpCode == QStringLiteral("201") ||
                                          httpCode == QStringLiteral("204"));
        }
        QMetaObject::invokeMethod(
            self.data(),
            [self, domain, entityId, action, ok, httpCode]() {
                if (!self) {
                    return;
                }
                const QString what = entityId.isEmpty() ? domain : entityId;
                self->pushNotification(ok ? QStringLiteral("Smart home: %1 %2, Sir").arg(what, action)
                                          : QStringLiteral("Smart home action failed (HTTP %1), Sir")
                                                .arg(httpCode.isEmpty() ? QStringLiteral("?") : httpCode));
                if (ok) {
                    self->speakText(QStringLiteral("%1 %2, Sir").arg(what, action));
                }
            },
            Qt::QueuedConnection);
    });
    (void)future;
}

void MainWindow::runProjectTests() {
    const QString root = codebeatRootDir();
    QString program;
    QStringList args;
    QString what;
    if (QFileInfo::exists(root + QStringLiteral("/build_gui/CMakeCache.txt"))) {
        program = QStringLiteral("ctest");
        args = {QStringLiteral("--test-dir"), root + QStringLiteral("/build_gui"),
                QStringLiteral("--output-on-failure")};
        what = QStringLiteral("ctest (build_gui)");
    } else if (QFileInfo::exists(root + QStringLiteral("/pytest.ini")) ||
               QDir(root).entryList({QStringLiteral("test_*.py")}).isEmpty() == false) {
        program = resolvePythonBin();
        args = {QStringLiteral("-m"), QStringLiteral("pytest"), QStringLiteral("-q")};
        what = QStringLiteral("pytest");
    } else if (QFileInfo::exists(root + QStringLiteral("/Cargo.toml"))) {
        program = QStringLiteral("cargo");
        args = {QStringLiteral("test")};
        what = QStringLiteral("cargo test");
    } else if (QFileInfo::exists(root + QStringLiteral("/package.json"))) {
        program = QStringLiteral("npm");
        args = {QStringLiteral("test")};
        what = QStringLiteral("npm test");
    } else if (QFileInfo::exists(root + QStringLiteral("/Makefile"))) {
        program = QStringLiteral("make");
        args = {QStringLiteral("test")};
        what = QStringLiteral("make test");
    }
    if (program.isEmpty()) {
        pushNotification(QStringLiteral("No test runner detected in this project, Sir"));
        return;
    }
    pushNotification(QStringLiteral("Running tests (%1)…").arg(what));
    QPointer<MainWindow> self(this);
    auto future = QtConcurrent::run([self, root, program, args, what]() {
        if (!self) {
            return;
        }
        QProcess proc;
        proc.setWorkingDirectory(root);
        proc.start(program, args);
        const bool finished = proc.waitForStarted(5000) && proc.waitForFinished(600000);
        QString out;
        if (finished) {
            out = QString::fromUtf8(proc.readAllStandardOutput()) +
                  QString::fromUtf8(proc.readAllStandardError());
        }
        const int exitCode = finished ? proc.exitCode() : -1;
        if (!out.isEmpty()) {
            QDir().mkpath(root + QStringLiteral("/data/processed"));
            QFile f(root + QStringLiteral("/data/processed/last_test_output.txt"));
            if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
                f.write(out.toUtf8());
                f.close();
            }
        }
        QMetaObject::invokeMethod(
            self.data(),
            [self, what, exitCode, out]() {
                if (!self) {
                    return;
                }
                const bool pass = exitCode == 0;
                self->pushNotification(pass ? QStringLiteral("Tests passed (%1), Sir").arg(what)
                                            : QStringLiteral("Tests FAILED (%1, exit %2), Sir — full output in data/processed/last_test_output.txt")
                                                  .arg(what)
                                                  .arg(exitCode));
                self->speakText(pass ? QStringLiteral("All tests pass, Sir")
                                     : QStringLiteral("Tests failed, Sir. Details are in notifications."));
                (void)out;
            },
            Qt::QueuedConnection);
    });
    (void)future;
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event) {
    if (watched == centerCol_ && event->type() == QEvent::Resize && homeBackdrop_ != nullptr) {
        homeBackdrop_->setGeometry(centerCol_->rect());
        homeBackdrop_->lower();
    }
    if (watched == input_ && event->type() == QEvent::KeyPress) {
        auto* keyEvent = static_cast<QKeyEvent*>(event);
        if (keyEvent->key() == Qt::Key_Return && !(keyEvent->modifiers() & Qt::ShiftModifier)) {
            onSend();
            return true;
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::onSend() {
    lastUserActivitySecs_ = QDateTime::currentSecsSinceEpoch();
    const auto text = input_->toPlainText().trimmed();
    if (text.isEmpty()) {
        return;
    }

    // Capture voice-origin NOW: the reply lands asynchronously long after
    // submitVoiceCommand set the flag, and other sends must not clobber it
    // (that reset used to silence every voice reply).
    pending_from_voice_ = current_send_from_voice_;
    current_send_from_voice_ = false;

    chatView_->append(QString("<span style='color: #00ffff; font-weight: bold;'>You:</span> %1").arg(text));
    memory_.push("user: " + text.toStdString());

    if (text.trimmed().compare("lock", Qt::CaseInsensitive) == 0 ||
        text.trimmed().compare("lock app", Qt::CaseInsensitive) == 0 ||
        text.trimmed().compare("relock", Qt::CaseInsensitive) == 0) {
        chatView_->append("<span style='color: #ff7ab8; font-weight: bold;'>Codebeat:</span> Locking and returning to access screen...");
        input_->clear();
        current_send_from_voice_ = false;
        emit lockRequested();
        return;
    }

    ++interaction_count_;

    // Exact-match only (not .contains()): a substring match here would hijack
    // any normal sentence that happens to contain "analyze"/"clear" — e.g.
    // "can you analyze this" or "is the path clear?" — before it ever reaches
    // the real AI reply below.
    if (text.trimmed().toLower() == "analyze") {
        chatView_->append(
            QString("<span style='color: #ff6b9d; font-weight: bold;'>Codebeat:</span> %1")
                .arg("🧠 Analysis mode: Send code or text for intelligent analysis."));
        memory_.push("assistant: " + QString("🧠 Analysis mode: Send code or text for intelligent analysis.").toStdString());
        last_user_message_ = text;
        current_send_from_voice_ = false;
        speakText("Analysis mode: Send code or text for intelligent analysis.");
        input_->clear();
        input_->setFocus();
        return;
    }

    const auto lowerText = text.trimmed().toLower();
if (lowerText == "clear" || lowerText == "clear chat" || lowerText == "clear screen") {
        current_send_from_voice_ = false;
        chatView_->clear();
        input_->clear();
        focusChatInput();
        saveChat();
        return;
    }

    if (ollama_watcher_.isRunning()) {
        // Never block the UI thread on a generation (the window manager
        // flags the app Not Responding after a few seconds). Queue the
        // prompt; onOllamaReplyReady() submits it when the reply lands.
        queued_ollama_prompt_ = text;
        queued_from_voice_ = pending_from_voice_;
        chatView_->append("<span style='color:#ffcc66;'>Codebeat:</span> Still working on your previous request, sir — I've queued that one.");
        input_->clear();
        focusChatInput();
        saveChat();
        return;
    }

    pending_ollama_prompt_ = text;

    ollama_watcher_.setFuture(
        QtConcurrent::run([this, text]() -> QString { return generateAssistantReply(text); }));
    QObject::connect(&ollama_watcher_, &QFutureWatcher<QString>::finished, this,
                     &MainWindow::onOllamaReplyReady, Qt::UniqueConnection);

    input_->clear();
    focusChatInput();
    saveChat();
}

void MainWindow::onOllamaReplyReady() {
    if (!ollama_watcher_.isFinished()) {
        return;
    }

    disconnect(&ollama_watcher_, &QFutureWatcher<QString>::finished, this,
               &MainWindow::onOllamaReplyReady);

    const auto text = pending_ollama_prompt_;
    pending_ollama_prompt_.clear();
    QString response = ollama_watcher_.result();
    if (response.isEmpty() && !streaming_response_.isEmpty()) {
        response = streaming_response_;
    }
    streaming_response_.clear();

    if (text.toLower().contains("analyze") && response == "[processing]") {
        response = "Analysis mode: Send code or text for intelligent analysis.";
    } else {
        const auto loweredInput = text.trimmed().toLower();
        const bool reminderContext =
            loweredInput.contains("remind") || loweredInput.contains("reminder") ||
            loweredInput.contains("schedule") || loweredInput.contains("agenda") ||
            loweredInput.contains("alarm");
        if (!reminderContext) {
            if (const auto nudge = dueReminderNudge(); !nudge.isEmpty()) {
                response += "\n\n" + nudge;
            }
        }
    }

    if (response.trimmed().isEmpty()) {
        response = "I’m here and ready. Ask me anything or give me a task to handle.";
    }

    if (chatView_ != nullptr) {
        const QString prefix = QStringLiteral("<span style='color: #ff7ab8; font-weight: bold;'>Codebeat:</span> ");
        const QString rendered = prefix + codebeat::dashboard::markdown::toHtml(response);
        bool replaced = false;
        if (assistant_reply_rendered_) {
            // The reply was streamed as plain text after a "Replying…"
            // marker — swap that whole tail segment for the rendered
            // Markdown final answer instead of appending a duplicate.
            QTextDocument* doc = chatView_->document();
            QTextCursor probe(doc);
            QTextCursor last;
            const int docLength = doc->characterCount();
            int searchGuard = 0;
            while (searchGuard++ < 100) {
                QTextCursor found = doc->find(QStringLiteral("Replying…"), probe);
                if (found.isNull()) {
                    break;
                }
                last = found;
                const int nextPos = found.position() + found.selectedText().size();
                // Marker at the very end of the document (e.g. Ollama died
                // mid-stream, leaving no streamed text after the marker):
                // nextPos can exceed the document length, and a failed
                // setPosition leaves the probe unmoved — find then returns
                // the same match forever, freezing the UI thread (224k
                // warnings on 2026-12-17). Break instead of advancing.
                if (nextPos <= found.position() || nextPos > docLength) {
                    break;
                }
                probe.setPosition(nextPos);
            }
            if (!last.isNull()) {
                QTextCursor sel(last.block());
                sel.setPosition(last.block().position());
                sel.movePosition(QTextCursor::End, QTextCursor::KeepAnchor);
                sel.removeSelectedText();
                sel.insertHtml(rendered);
                replaced = true;
            }
        }
        if (!replaced) {
            chatView_->append(rendered);
        }
    }
    assistant_reply_rendered_ = false;

    memory_.push("assistant: " + response.toStdString());
    last_user_message_ = text;
    {
        // Jarvis addresses Sir: every spoken reply carries a short polite
        // acknowledgement. The chat text itself is unchanged. Voice-origin
        // turns ALWAYS speak (hands-free loop); typed turns speak when
        // voice output is on or the prompt explicitly asked for voice.
        const bool wasFromVoice = pending_from_voice_;
        pending_from_voice_ = false;
        current_send_from_voice_ = false;
        static const char* acks[] = {"Certainly, sir. ", "At once, sir. ",
                                     "Very good, sir. ", "Of course, sir. "};
        const QString ack = QString::fromLatin1(acks[voiceReplyAckIndex_++ % 4]);
        // Spoken reply for voice turns always; for typed turns when voice
        // output is on, or whenever the prompt explicitly asked for voice.
        const QString loweredPrompt = text.toLower();
        const bool askedVoice = loweredPrompt.contains(QStringLiteral("reply by voice")) ||
                                loweredPrompt.contains(QStringLiteral("say it out loud")) ||
                                loweredPrompt.contains(QStringLiteral("answer out loud")) ||
                                loweredPrompt.contains(QStringLiteral("read it out")) ||
                                loweredPrompt.contains(QStringLiteral("speak it"));
        speakText(ack + response, wasFromVoice || askedVoice);
    }
    checkReminders();
    focusChatInput();
    saveChat();

    if (!queued_ollama_prompt_.trimmed().isEmpty()) {
        const QString queued = queued_ollama_prompt_;
        queued_ollama_prompt_.clear();
        current_send_from_voice_ = queued_from_voice_;
        queued_from_voice_ = false;
        input_->setPlainText(queued);
        onSend();
    }
}

void MainWindow::loadReminders() {
    const QString appDir = QCoreApplication::applicationDirPath();
    QDir d(appDir);
    d.cdUp();
    const QString path = d.absoluteFilePath("data/processed/reminders.json");

    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return;
    }

    const auto raw = f.readAll();
    f.close();

    const auto doc = QJsonDocument::fromJson(raw);
    if (!doc.isArray()) {
        return;
    }

    reminders_.clear();
    const auto arr = doc.array();
    for (const auto& v : arr) {
        const auto obj = v.toObject();
        Reminder r;
        r.text = obj.value("text").toString();
        r.due_epoch_secs = obj.value("due").toInteger();
        r.notified = obj.value("notified").toBool(false);
        if (!r.text.isEmpty() && r.due_epoch_secs > 0) {
            reminders_.push_back(r);
        }
    }
}

void MainWindow::saveReminders() const {
    const QString appDir = QCoreApplication::applicationDirPath();
    QDir d(appDir);
    d.cdUp();
    const QString path = d.absoluteFilePath("data/processed/reminders.json");
    QDir().mkpath(d.absoluteFilePath("data/processed"));

    QJsonArray arr;
    for (const auto& r : reminders_) {
        arr.append(QJsonObject{
            {"text", r.text},
            {"due", r.due_epoch_secs},
            {"notified", r.notified}
        });
    }

    QFile f(path);
    if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        f.write(QJsonDocument(arr).toJson(QJsonDocument::Compact));
        f.close();
    }
}

void MainWindow::saveChat() {
    if (chatView_ == nullptr) {
        return;
    }
    ensureChatStoreLoaded();
    if (activeConversationId_.isEmpty()) {
        activeConversationId_ = chatStore_.createConversation(QStringLiteral("New Chat"));
        chatStore_.setActiveId(activeConversationId_);
    }
    // Adopt conversations saved by any other (legacy) instance since our
    // load instead of clobbering the whole file with our older snapshot.
    {
        const QFileInfo fi(chatStore_.path());
        const qint64 diskMtime = fi.lastModified().toMSecsSinceEpoch();
        if (diskMtime > chatStoreMtimeMs_ && diskMtime > 0) {
            codebeat::dashboard::ChatStore other;
            if (other.load(chatStore_.path())) {
                chatStore_.mergeFrom(other);
            }
        }
    }
    const QString html = chatView_->toHtml();
    QString suggested;
    const auto* cur = chatStore_.find(activeConversationId_);
    if (cur == nullptr || cur->title.isEmpty() || cur->title == QStringLiteral("New Chat")) {
        suggested = codebeat::dashboard::ChatStore::deriveTitleFromHtml(html);
    }
    chatStore_.upsertHtml(activeConversationId_, html, suggested);
    chatStore_.save();
    chatStoreMtimeMs_ = QFileInfo(chatStore_.path()).lastModified().toMSecsSinceEpoch();

    // Legacy mirror: keep chat_history.html in sync for anything that
    // still reads the old single-blob format.
    const QString legacyPath = codebeatRootDir() + "/data/processed/chat_history.html";
    QDir().mkpath(codebeatRootDir() + "/data/processed");
    QFile f(legacyPath);
    if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        f.write(html.toUtf8());
        f.close();
    }
    refreshConversationsPanel();
}

void MainWindow::ensureChatStoreLoaded() {
    if (chatStoreInitialized_) {
        return;
    }
    chatStoreInitialized_ = true;
    const QString path = codebeatRootDir() + "/data/processed/conversations.json";
    chatStore_.load(path);

    const auto splitBanners = [](const QString& html) -> QStringList {
        const QString marker = QStringLiteral("[⚡ NEW CHAT]");
        QStringList parts;
        int segStart = 0;
        int searchFrom = 0;
        while (true) {
            const int idx = html.indexOf(marker, searchFrom);
            if (idx < 0) {
                parts.append(html.mid(segStart));
                break;
            }
            if (idx > segStart) {
                parts.append(html.mid(segStart, idx - segStart));
            }
            segStart = idx;
            searchFrom = idx + marker.length();  // advance past this marker (was: infinite loop)
        }
        QStringList keep;
        for (const auto& part : parts) {
            // Drop content-free preamble fragments (doctype/head/style
            // before the first banner) — they carry no conversation.
            const bool hasTurn = part.contains(QStringLiteral("You:")) ||
                                 part.contains(QStringLiteral("Codebeat:"));
            if (hasTurn) {
                keep.append(part);
            }
        }
        return keep.isEmpty() ? QStringList{html} : keep;
    };

    // Retro-split: a migrated conversation whose HTML contains several
    // "[⚡ NEW CHAT]" banners is really several chats glued together.
    bool repaired = false;
    for (const auto& conv : chatStore_.conversations()) {
        const QStringList segments = splitBanners(conv.html);
        if (segments.size() <= 1) {
            continue;
        }
        chatStore_.removeConversation(conv.id);
        for (int i = 0; i < segments.size(); ++i) {
            QString title = codebeat::dashboard::ChatStore::deriveTitleFromHtml(segments.at(i));
            if (title.isEmpty()) {
                title = (i == 0) ? conv.title : QStringLiteral("Previous conversation");
            }
            const QString newId = (i == 0) ? conv.id : chatStore_.createConversation(title);
            if (i > 0) {
                chatStore_.setFolder(newId, conv.folder);
                chatStore_.setModel(newId, conv.model);
            }
            chatStore_.upsertHtml(newId, segments.at(i), title);
            if (i == 0 && conv.pinned) {
                chatStore_.setPinned(newId, true);
            }
        }
        if (chatStore_.activeId() == conv.id) {
            chatStore_.setActiveId(conv.id);
        }
        repaired = true;
    }
    if (repaired) {
        chatStore_.save();
    }

    if (chatStore_.count() == 0) {
        // One-time migration from the legacy single-blob history, split at
        // New-Chat banners so each old thread gets its own list entry.
        QFile legacy(codebeatRootDir() + "/data/processed/chat_history.html");
        if (legacy.open(QIODevice::ReadOnly | QIODevice::Text)) {
            const QString html = QString::fromUtf8(legacy.readAll());
            legacy.close();
            if (!html.trimmed().isEmpty()) {
                const QStringList segments = splitBanners(html);
                QString firstId;
                for (const auto& segment : segments) {
                    QString title = codebeat::dashboard::ChatStore::deriveTitleFromHtml(segment);
                    if (title.isEmpty()) {
                        title = QStringLiteral("Previous conversation");
                    }
                    const QString id = chatStore_.createConversation(title);
                    chatStore_.upsertHtml(id, segment);
                    if (firstId.isEmpty()) {
                        firstId = id;
                    }
                }
                if (!firstId.isEmpty()) {
                    chatStore_.setActiveId(firstId);
                    chatStore_.save();
                }
            }
        }
    }
    if (!chatStore_.activeId().isEmpty()) {
        activeConversationId_ = chatStore_.activeId();
    }

    // Session-per-launch: returning after a break (>30 min since the last
    // activity in the active thread) opens a fresh conversation instead of
    // appending forever to the same one — previous chats stay listed.
    // (Decided here, on first store load of this process, because other
    // startup paths may load the store before loadChat() runs.)
    if (const auto* cur = chatStore_.find(activeConversationId_); cur != nullptr) {
        const QDateTime last = QDateTime::fromString(cur->updatedAt, Qt::ISODate);
        if (last.isValid() && cur->html.contains(QStringLiteral("You:")) &&
            last.secsTo(QDateTime::currentDateTimeUtc()) > 30 * 60) {
            activeConversationId_ = chatStore_.createConversation(QStringLiteral("New Chat"));
            chatStore_.setActiveId(activeConversationId_);
            chatStore_.save();
            pendingSessionSplit_ = true;
        }
    }

    chatStoreMtimeMs_ = QFileInfo(path).lastModified().toMSecsSinceEpoch();
    qInfo() << "[chat] store:" << path << "conversations:" << chatStore_.count()
            << "active:" << activeConversationId_;
}

void MainWindow::refreshConversationsPanel() {
    if (conversationsPanel_ == nullptr) {
        return;
    }
    conversationsPanel_->setConversations(chatStore_.conversations(), activeConversationId_);
}

void MainWindow::startNewConversation() {
    ensureChatStoreLoaded();
    saveChat();
    activeConversationId_ = chatStore_.createConversation(QStringLiteral("New Chat"));
    chatStore_.setActiveId(activeConversationId_);
    chatView_->clear();
    chatView_->append("<span style='color: #ff6b9d; font-weight: bold;'>[⚡ NEW CHAT]</span>");
    chatView_->append("<span style='color: #00ffff;'>New conversation started. What would you like to work on?</span>");
    setHeroVisible(false);
    if (navSidebar_ != nullptr) {
        navSidebar_->setActiveItem(QStringLiteral("chat"));
    }
    workspaceTabBar_->setCurrentIndex(0);
    saveChat();
    if (input_ != nullptr) {
        input_->setFocus();
    }
}

void MainWindow::switchToConversation(const QString& id) {
    if (id.isEmpty() || id == activeConversationId_) {
        return;
    }
    ensureChatStoreLoaded();
    saveChat();
    activeConversationId_ = id;
    chatStore_.setActiveId(id);
    const auto* conv = chatStore_.find(id);
    chatView_->setHtml(conv != nullptr ? conv->html : QString{});
    setHeroVisible(false);
    if (navSidebar_ != nullptr) {
        navSidebar_->setActiveItem(QStringLiteral("chat"));
    }
    workspaceTabBar_->setCurrentIndex(0);
    syncChatModelCombo();
    refreshConversationsPanel();
    if (input_ != nullptr) {
        input_->setFocus();
    }
}

void MainWindow::deleteConversationById(const QString& id) {
    ensureChatStoreLoaded();
    const bool wasActive = (id == activeConversationId_);
    chatStore_.removeConversation(id);
    if (wasActive) {
        const auto convs = chatStore_.conversations();
        if (!convs.isEmpty()) {
            activeConversationId_ = convs.first().id;
            chatStore_.setActiveId(activeConversationId_);
            const auto* conv = chatStore_.find(activeConversationId_);
            chatView_->setHtml(conv != nullptr ? conv->html : QString{});
        } else {
            activeConversationId_ = chatStore_.createConversation(QStringLiteral("New Chat"));
            chatStore_.setActiveId(activeConversationId_);
            chatView_->clear();
            chatView_->append("<p style='text-align: center; color: #8aa0b4; font-size: 13px; padding: 18px 20px;'>Ask me anything below, or tap 🎙 and say it out loud.</p>");
        }
    }
    chatStore_.save();
    refreshConversationsPanel();
}

void MainWindow::pinConversationById(const QString& id) {
    ensureChatStoreLoaded();
    const auto* conv = chatStore_.find(id);
    if (conv == nullptr) {
        return;
    }
    chatStore_.setPinned(id, !conv->pinned);
    chatStore_.save();
    refreshConversationsPanel();
}

void MainWindow::folderConversationById(const QString& id) {
    ensureChatStoreLoaded();
    const auto* conv = chatStore_.find(id);
    if (conv == nullptr) {
        return;
    }
    bool ok = false;
    const QString folder = QInputDialog::getText(
        this, QStringLiteral("Chat folder"), QStringLiteral("Folder (empty = unfiled):"), QLineEdit::Normal,
        conv->folder, &ok);
    if (!ok) {
        return;
    }
    chatStore_.setFolder(id, folder.trimmed());
    chatStore_.save();
    refreshConversationsPanel();
}

void MainWindow::populateChatModels(const QStringList& models) {
    if (chatModelCombo_ == nullptr) {
        return;
    }
    chatModelCombo_->blockSignals(true);
    chatModelCombo_->clear();
    chatModelCombo_->addItem(QStringLiteral("Auto"));
    chatModelCombo_->addItems(models);
    chatModelCombo_->blockSignals(false);
    syncChatModelCombo();
}

void MainWindow::syncChatModelCombo() {
    if (chatModelCombo_ == nullptr) {
        return;
    }
    QString target = QStringLiteral("Auto");
    if (const auto* conv = chatStore_.find(activeConversationId_);
        conv != nullptr && !conv->model.isEmpty()) {
        target = conv->model;
    }
    chatModelCombo_->blockSignals(true);
    if (chatModelCombo_->findText(target) < 0) {
        chatModelCombo_->insertItem(1, target);
    }
    chatModelCombo_->setCurrentText(target);
    chatModelCombo_->blockSignals(false);
}

void MainWindow::exportConversationById(const QString& id) {
    ensureChatStoreLoaded();
    const auto* conv = chatStore_.find(id);
    if (conv == nullptr) {
        return;
    }
    QString base = conv->title;
    base.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9-_ ]+")), QStringLiteral("_"));
    base = base.trimmed();
    if (base.isEmpty()) {
        base = QStringLiteral("chat");
    }
    const QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("Export chat"), QDir::homePath() + "/" + base + ".md",
        QStringLiteral("Markdown (*.md);;HTML (*.html)"));
    if (path.isEmpty()) {
        return;
    }
    QString content;
    if (path.endsWith(QStringLiteral(".html"), Qt::CaseInsensitive)) {
        content = conv->html;
    } else {
        QTextDocument doc;
        doc.setHtml(conv->html);
        content = QStringLiteral("# ") + conv->title + QStringLiteral("\n\n") + doc.toMarkdown();
    }
    QFile f(path);
    if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        f.write(content.toUtf8());
        f.close();
        pushNotification(QStringLiteral("Exported chat: ") + path);
    }
}

void MainWindow::renameConversationById(const QString& id) {
    ensureChatStoreLoaded();
    const auto* conv = chatStore_.find(id);
    if (conv == nullptr) {
        return;
    }
    bool ok = false;
    const QString title = QInputDialog::getText(this, QStringLiteral("Rename chat"),
                                                QStringLiteral("Title:"), QLineEdit::Normal,
                                                conv->title, &ok);
    if (ok && !title.trimmed().isEmpty()) {
        chatStore_.renameConversation(id, title.trimmed());
        chatStore_.save();
        refreshConversationsPanel();
    }
}

void MainWindow::loadChat() {
    if (chatView_ == nullptr) {
        return;
    }
    ensureChatStoreLoaded();
    if (activeConversationId_.isEmpty()) {
        const auto convs = chatStore_.conversations();
        activeConversationId_ = convs.isEmpty()
                                     ? chatStore_.createConversation(QStringLiteral("New Chat"))
                                     : convs.first().id;
        chatStore_.setActiveId(activeConversationId_);
    }

    if (pendingSessionSplit_) {
        pendingSessionSplit_ = false;
        chatView_->clear();
        chatView_->append("<span style='color: #ff6b9d; font-weight: bold;'>[⚡ NEW CHAT]</span>");
        chatView_->append("<span style='color: #00ffff;'>New conversation started. What would you like to work on?</span>");
        saveChat();
    } else if (const auto* conv = chatStore_.find(activeConversationId_);
               conv != nullptr && !conv->html.isEmpty()) {
        chatView_->setHtml(conv->html);
    }
    if (!chatModelsLoaded_) {
        chatModelsLoaded_ = true;
        auto* proc = new QProcess(this);
        QObject::connect(proc, &QProcess::finished, this, [this, proc](int, QProcess::ExitStatus) {
            QStringList models;
            for (const auto& line : QString::fromUtf8(proc->readAllStandardOutput()).split('\n', Qt::SkipEmptyParts)) {
                const QString name = line.section(QLatin1Char(' '), 0, 0).trimmed();
                if (!name.isEmpty() && name != QStringLiteral("NAME")) {
                    models.append(name);
                }
            }
            populateChatModels(models);
            proc->deleteLater();
        });
        proc->start(QStringLiteral("ollama"), {QStringLiteral("list")});
    }
    syncChatModelCombo();
    refreshConversationsPanel();
}

void MainWindow::checkReminders() {
    if (reminders_.empty()) {
        return;
    }

    const auto now = QDateTime::currentDateTime().toSecsSinceEpoch();
    QStringList dueNow;
    bool changed = false;

    for (auto& r : reminders_) {
        if (!r.notified && now >= r.due_epoch_secs) {
            dueNow.append(r.text);
            r.notified = true;
            changed = true;
        }
    }

    if (changed) {
        saveReminders();
    }

    if (!dueNow.isEmpty()) {
        const auto nudge = dueNow.join("\n");
        if (chatView_ != nullptr) {
            chatView_->append("<span style='color:#ffd36e; font-weight: bold;'>🔔 Reminder:</span> " + nudge);
        }
        speakText("Reminder: " + nudge);
    }
}

QString MainWindow::dueReminderNudge() const {
    if (reminders_.empty()) {
        return {};
    }

    const auto now = QDateTime::currentDateTime().toSecsSinceEpoch();
    QStringList upcoming;
    for (const auto& r : reminders_) {
        if (!r.notified && now < r.due_epoch_secs) {
            const auto dt = QDateTime::fromSecsSinceEpoch(r.due_epoch_secs);
            upcoming.append(r.text + " (" + dt.toString("yyyy-MM-dd hh:mm") + ")");
            if (upcoming.size() >= 3) {
                break;
            }
        }
    }

    if (upcoming.isEmpty()) {
        return {};
    }

    return "Upcoming reminders:\n" + upcoming.join("\n");
}

#else
MainWindow::MainWindow(void* /*parent*/) noexcept {}
#endif
