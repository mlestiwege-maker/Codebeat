// Quick test to verify ModelRouter loads .env correctly
#include <QCoreApplication>
#include <QDebug>
#include "ai/model_router.hpp"

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    codebeat::ai::ModelRouter router;
    qDebug() << "Ollama enabled:" << router.config_.ollamaEnabled;
    qDebug() << "Ollama URL:" << QString::fromStdString(router.config_.ollamaBaseUrl.toStdString());
    qDebug() << "Model:" << QString::fromStdString(router.config_.ollamaModel.toStdString());
    qDebug() << "Provider:" << QString::fromStdString(router.config_.preferredProvider.toStdString());
    return 0;
}
