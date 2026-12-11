#include "companion_client.hpp"

#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>

int main(int argc, char* argv[]) {
    // Deterministic dark Material look on Android (desktop builds unaffected
    // in practice: Material dark matches the companion palette).
    qputenv("QT_QUICK_CONTROLS_STYLE", "Material");
    qputenv("QT_QUICK_CONTROLS_MATERIAL_THEME", "Dark");
    qputenv("QT_QUICK_CONTROLS_MATERIAL_ACCENT", "Teal");

    QGuiApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("Codebeat"));
    app.setApplicationName(QStringLiteral("CodebeatCompanion"));

    CompanionClient client;

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("client"), &client);
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app,
        []() { QCoreApplication::exit(-1); }, Qt::QueuedConnection);
    // loadFromModule resolves via the qml-module registration (AOT-compiled
    // units may not exist as raw qrc files, so a qrc: URL load can miss).
    engine.loadFromModule(QStringLiteral("CodebeatCompanion"), QStringLiteral("Main"));
    if (engine.rootObjects().isEmpty()) {
        return -1;
    }
    return app.exec();
}
