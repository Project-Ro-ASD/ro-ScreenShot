#include "UiPreferencesManager.hpp"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QPalette>
#include <QSettings>
#include <QStandardPaths>
#include <QStyleHints>
#include <QtGlobal>
#include <cmath>

namespace ro_screenshot {
UiPreferencesManager::UiPreferencesManager(QObject *parent) : QObject(parent) {
  m_systemDarkMode = detectSystemDarkMode();
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
  auto *guiApplication =
      qobject_cast<QGuiApplication *>(QCoreApplication::instance());
  if (guiApplication != nullptr && guiApplication->styleHints() != nullptr) {
    connect(guiApplication->styleHints(), &QStyleHints::colorSchemeChanged,
            this, [this]() {
              const bool systemDarkMode = detectSystemDarkMode();
              if (systemDarkMode == m_systemDarkMode) {
                return;
              }

              m_systemDarkMode = systemDarkMode;
              m_themeMode = systemThemeMode();
              emit themeModeChanged();
            });
  }
#endif

  m_themeMode = systemThemeMode();

  QSettings settings;
  // Older versions stored the theme once and then ignored the system.
  settings.remove(QStringLiteral("ui/themeMode"));
  m_sidebarCollapsed =
      settings.value(QStringLiteral("ui/sidebarCollapsed"), false).toBool();
}

qreal UiPreferencesManager::animationDurationFactor() const {
  const auto paths = QStandardPaths::locateAll(
      QStandardPaths::GenericConfigLocation, QStringLiteral("kdeglobals"));
  for (const auto &path : paths) {
    QSettings settings(path, QSettings::IniFormat);
    const QString key = QStringLiteral("KDE/AnimationDurationFactor");
    if (!settings.contains(key))
      continue;
    bool ok = false;
    const qreal value = settings.value(key).toDouble(&ok);
    return ok && std::isfinite(value) && value >= 0 ? value : 1;
  }
  return 1;
}

QString UiPreferencesManager::themeMode() const { return m_themeMode; }

bool UiPreferencesManager::isSidebarCollapsed() const {
  return m_sidebarCollapsed;
}

void UiPreferencesManager::setSidebarCollapsed(bool collapsed) {
  if (m_sidebarCollapsed == collapsed) {
    return;
  }

  m_sidebarCollapsed = collapsed;
  persistValue(QStringLiteral("ui/sidebarCollapsed"), m_sidebarCollapsed);
  emit sidebarCollapsedChanged();
}

void UiPreferencesManager::toggleSidebar() {
  setSidebarCollapsed(!m_sidebarCollapsed);
}

void UiPreferencesManager::resetToDefaults() { setSidebarCollapsed(false); }

bool UiPreferencesManager::detectSystemDarkMode() const {
  auto *guiApplication =
      qobject_cast<QGuiApplication *>(QCoreApplication::instance());
  if (guiApplication == nullptr) {
    return false;
  }

#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
  if (guiApplication->styleHints() != nullptr) {
    const Qt::ColorScheme colorScheme =
        guiApplication->styleHints()->colorScheme();
    if (colorScheme == Qt::ColorScheme::Dark) {
      return true;
    }
    if (colorScheme == Qt::ColorScheme::Light) {
      return false;
    }
  }
#endif

  const QColor windowColor = guiApplication->palette().window().color();
  return ((0.2126 * windowColor.redF()) + (0.7152 * windowColor.greenF()) +
          (0.0722 * windowColor.blueF())) < 0.5;
}

QString UiPreferencesManager::systemThemeMode() const {
  return m_systemDarkMode ? QStringLiteral("dark") : QStringLiteral("light");
}

void UiPreferencesManager::persistValue(const QString &key,
                                        const QVariant &value) const {
  QSettings settings;
  settings.setValue(key, value);
}

} // namespace ro_screenshot
