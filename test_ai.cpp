#include "ai/model_router.hpp"
#include <QCoreApplication>
#include <QDebug>

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    
    // Load .env (same logic as ModelRouter)
    QDir current = QDir::current();
    if (current.exists(".env")) {
        QFile f(current.absoluteFilePath(".env"));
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
    
    codebeat::ai::ModelRouter router;
    qDebug() << "Ollama enabled:" << router.config_.ollamaEnabled;
    qDebug() << "Base URL:" << QString::fromStdString(router.config_.ollamaBaseUrl.toStdString());
    qDebug() << "Model:" << QString::fromStdString(router.config_.ollamaModel.toStdString());
    
    if (router.config_.ollamaEnabled) {
        qDebug() << "Testing AI with prompt: 'Hello'";
        const auto reply = router.reply("Hello");
        qDebug() << "AI Reply:" << reply.left(100);
    } else {
        qWarning() << "Ollama not enabled!";
    }
    
    return 0;
}
