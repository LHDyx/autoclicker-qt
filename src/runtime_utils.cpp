#include "runtime_utils.h"

#include <QDateTime>
#include <QDir>
#include <QFile>

namespace Runtime {
namespace {

QString g_appDirPath;
QString g_settingsFilePath;
QString g_logFilePath;
QFile g_logFile;

void EnsureLogOpen(bool truncate) {
    if (g_logFile.fileName().isEmpty()) {
        g_logFile.setFileName(g_logFilePath);
    }

    if (g_logFile.isOpen()) {
        if (!truncate) {
            return;
        }
        g_logFile.close();
    }

    const QIODevice::OpenMode mode = truncate
        ? (QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)
        : (QIODevice::WriteOnly | QIODevice::Text | QIODevice::Append);
    g_logFile.open(mode);
}

}  // namespace

void Initialize(const QString& appDirPath) {
    g_appDirPath = appDirPath;
    g_settingsFilePath = QDir(g_appDirPath).filePath("autoclicker.ini");
    g_logFilePath = QDir(g_appDirPath).filePath("autoclicker.log");

    EnsureLogOpen(true);
    LogEvent("runtime initialized");
}

QSettings CreateSettings() {
    return QSettings(g_settingsFilePath, QSettings::IniFormat);
}

void LogEvent(const QString& eventText) {
    EnsureLogOpen(false);
    if (!g_logFile.isOpen()) {
        return;
    }

    const QString line = QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss.zzz")
        + QStringLiteral(" | ") + eventText + QStringLiteral("\n");
    g_logFile.write(line.toUtf8());
    g_logFile.flush();
}

QString SettingsFilePath() {
    return g_settingsFilePath;
}

QString LogFilePath() {
    return g_logFilePath;
}

}  // namespace Runtime
