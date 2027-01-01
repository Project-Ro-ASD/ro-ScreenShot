#pragma once

#include <QObject>
#include <QString>
#include <QVariant>

namespace ro_screenshot {

class UiPreferencesManager : public QObject {
  Q_OBJECT

  Q_PROPERTY(
      qreal animationDurationFactor READ animationDurationFactor CONSTANT)
  // Light/dark always follows the system colour scheme; it is not a setting.
  Q_PROPERTY(QString themeMode READ themeMode NOTIFY themeModeChanged)
  Q_PROPERTY(bool sidebarCollapsed READ isSidebarCollapsed WRITE
                 setSidebarCollapsed NOTIFY sidebarCollapsedChanged)

public:
  explicit UiPreferencesManager(QObject *parent = nullptr);

  QString themeMode() const;
  qreal animationDurationFactor() const;
  bool isSidebarCollapsed() const;

  Q_INVOKABLE void setSidebarCollapsed(bool collapsed);
  Q_INVOKABLE void toggleSidebar();
  Q_INVOKABLE void resetToDefaults();

signals:
  void themeModeChanged();
  void sidebarCollapsedChanged();

private:
  void persistValue(const QString &key, const QVariant &value) const;
  bool detectSystemDarkMode() const;
  QString systemThemeMode() const;

  QString m_themeMode = QStringLiteral("light");
  bool m_systemDarkMode = false;
  bool m_sidebarCollapsed = false;
};

} // namespace ro_screenshot
