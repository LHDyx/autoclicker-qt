#include <QApplication>
#include <QCoreApplication>
#include <QLocalServer>
#include <QLocalSocket>
#include <QStringList>
#include <QTimer>

#include "mainwindow.h"
#include "runtime_utils.h"

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("LHDyx"));
    QCoreApplication::setApplicationName(QStringLiteral("AutoClickerQt"));

    Runtime::Initialize(QCoreApplication::applicationDirPath());
    Runtime::LogEvent("application launch begin");

    const QStringList args = QCoreApplication::arguments();
    const bool startupMinimized = args.contains(QStringLiteral("--startup-minimized"), Qt::CaseInsensitive);

    const QString serverName = QStringLiteral("Dyx.AutoClickerQt.InstanceServer");

    QLocalSocket probe;
    probe.connectToServer(serverName, QIODevice::WriteOnly);
    if (probe.waitForConnected(150)) {
        probe.write("ACTIVATE");
        probe.flush();
        probe.waitForBytesWritten(150);
        probe.disconnectFromServer();
        Runtime::LogEvent("found existing instance, sent ACTIVATE and exit");
        return 0;
    }

    QLocalServer::removeServer(serverName);
    QLocalServer server;
    if (!server.listen(serverName)) {
        Runtime::LogEvent(QStringLiteral("failed to listen instance server: %1").arg(server.errorString()));
    } else {
        Runtime::LogEvent("instance server listening");
    }

    MainWindow w;

    QObject::connect(&server, &QLocalServer::newConnection, &w, [&server, &w] {
        while (server.hasPendingConnections()) {
            QLocalSocket* client = server.nextPendingConnection();
            Runtime::LogEvent("received activation connection");
            QTimer::singleShot(0, &w, [&w] {
                w.showNormal();
                w.raise();
                w.activateWindow();
            });
            QObject::connect(client, &QLocalSocket::disconnected, client, &QLocalSocket::deleteLater);
            client->disconnectFromServer();
        }
    });

    QObject::connect(&app, &QCoreApplication::aboutToQuit, [] {
        Runtime::LogEvent("application about to quit");
    });

    if (startupMinimized) {
        w.startHiddenToTray();
        Runtime::LogEvent("main window hidden by --startup-minimized");
    } else {
        w.show();
        Runtime::LogEvent("main window shown");
    }
    return app.exec();
}
