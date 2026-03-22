#pragma once

#include <QSettings>
#include <QString>

namespace Runtime {

void Initialize(const QString& appDirPath);
QSettings CreateSettings();
void LogEvent(const QString& eventText);
QString SettingsFilePath();
QString LogFilePath();

}  // namespace Runtime
