#include "AutostartManager.hpp"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QTextStream>

namespace ro_screenshot {

AutostartManager::AutostartManager(QObject *parent) : QObject(parent) {}

QString AutostartManager::autostartFilePath() const {
  QString configDir = qEnvironmentVariable("XDG_CONFIG_HOME");
  if (configDir.isEmpty()) {
    configDir =
        QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);
  }
  if (configDir.isEmpty()) {
    configDir = QDir::homePath() + QStringLiteral("/.config");
  }
  return configDir + QStringLiteral("/autostart/") + m_desktopFileName;
}

bool AutostartManager::isAutostartEnabled() const {
  const QString path = autostartFilePath();
  QFile file(path);
  if (!file.exists() || !file.open(QIODevice::ReadOnly | QIODevice::Text)) {
    return false;
  }

  bool inDesktopEntry = false;
  QTextStream in(&file);
  while (!in.atEnd()) {
    const QString line = in.readLine().trimmed();
    if (line.isEmpty() || line.startsWith(QLatin1Char('#'))) {
      continue;
    }
    if (line.startsWith(QLatin1Char('[')) && line.endsWith(QLatin1Char(']'))) {
      inDesktopEntry = (line == QStringLiteral("[Desktop Entry]"));
      continue;
    }
    if (!inDesktopEntry) {
      continue;
    }
    const qsizetype eqIdx = line.indexOf(QLatin1Char('='));
    if (eqIdx <= 0) {
      continue;
    }
    const QString key = line.left(eqIdx).trimmed();
    const QString value = line.mid(eqIdx + 1).trimmed().toLower();
    if (key == QStringLiteral("Hidden") && value == QStringLiteral("true")) {
      return false;
    }
    if (key == QStringLiteral("X-GNOME-Autostart-enabled") &&
        value == QStringLiteral("false")) {
      return false;
    }
  }
  return true;
}

bool AutostartManager::setAutostartEnabled(bool enabled) {
  const bool wasEnabled = isAutostartEnabled();
  const QString path = autostartFilePath();
  if (!enabled) {
    bool removed = true;
    if (QFile::exists(path)) {
      removed = QFile::remove(path);
    }
    if (removed && wasEnabled) {
      emit autostartEnabledChanged();
    }
    return removed;
  }

  if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
    return false;
  }
  QFile file(path);
  if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
    return false;
  }

  QTextStream out(&file);
  out << "[Desktop Entry]\n";
  out << "Type=Application\n";
  // Kullanıcıya görünen ad işlevseldir ve sistem diline göre gösterilir.
  out << "Name=Screenshot\n";
  out << "Name[tr]=Ekran Görüntüsü\n";
  out << "Comment=Modern Linux & Wayland Screen Capture Tool\n";
  out << "Exec=ro-screenshot --tray\n";
  out << "Icon=org.ro_asd.ro_screenshot\n";
  out << "Terminal=false\n";
  out << "Categories=Utility;\n";
  out << "X-GNOME-Autostart-enabled=true\n";
  out.flush();
  const bool streamOk = (out.status() == QTextStream::Ok);
  const bool flushOk = file.flush();
  const bool fileOk = (file.error() == QFileDevice::NoError);
  file.close();
  const bool ok = streamOk && flushOk && fileOk;
  if (ok && !wasEnabled) {
    emit autostartEnabledChanged();
  }
  return ok;
}

} // namespace ro_screenshot
