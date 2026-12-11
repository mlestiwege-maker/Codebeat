#include "runtime/mainwindow.hpp"
#include "runtime/splash.hpp"

#include <QApplication>
#include <QDir>
#include <QLocalServer>
#include <QLocalSocket>
#include <QLockFile>

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);

    // Single-instance enforcement. Two Codebeat processes competing over
    // conversations.json silently clobbered each other's chat history
    // (last saver wins the whole file). The second launch now activates
    // the running window and exits.
    QString userName = qEnvironmentVariable("USER", QStringLiteral("user"));
    // Test harnesses (Xvfb) launch beside a real desktop instance: a suffix
    // gives them their own lock namespace without weakening the default.
    const QString instanceSuffix = qEnvironmentVariable("CODEBEAT_INSTANCE_SUFFIX").trimmed();
    if (!instanceSuffix.isEmpty()) {
        userName += QLatin1Char('-') + instanceSuffix;
    }
    const QString serverName = QStringLiteral("codebeat-gui-") + userName;
    static QLockFile instanceLock(QDir::tempPath() + "/codebeat_gui_" + userName + ".lock");
    instanceLock.setStaleLockTime(0);
    if (!instanceLock.tryLock(100)) {
        QLocalSocket socket;
        socket.connectToServer(serverName);
        if (socket.waitForConnected(500)) {
            socket.write("activate");
            socket.waitForBytesWritten(500);
        }
        qWarning() << "Codebeat is already running — activating the existing window";
        return 0;
    }

    SplashScreen splash;
    splash.show();
    QApplication::processEvents();

    MainWindow window;

    QLocalServer server;
    QLocalServer::removeServer(serverName);
    if (server.listen(serverName)) {
        QObject::connect(&server, &QLocalServer::newConnection, [&]() {
            while (server.hasPendingConnections()) {
                auto* sock = server.nextPendingConnection();
                (void)sock->readAll();
                if (window.isVisible()) {
                    window.show();
                    window.raise();
                    window.activateWindow();
                } else {
                    splash.show();
                    splash.raise();
                    splash.activateWindow();
                }
                sock->deleteLater();
            }
        });
    }

    QObject::connect(&splash, &SplashScreen::finished, [&]() {
        splash.close();
        window.showMaximized();
        window.beginUnlockedSession();
    });

    QObject::connect(&window, &MainWindow::lockRequested, [&]() {
        window.endUnlockedSession();
        window.hide();
        splash.prepareForAuth();
        splash.show();
        QApplication::processEvents();
    });

    return app.exec();
}
