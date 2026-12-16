#include <QCoreApplication>
#include <QSettings>
#include <QSignalSpy>
#include <QTest>

#include "core/UiPreferencesManager.hpp"

using namespace ro_screenshot;

class TestUiPreferences : public QObject {
  Q_OBJECT

private slots:
  void init();
  void defaults();
  void persistAndRestore();
  void ignoresStoredThemeMode();
  void sidebarPreference();
  void resetToDefaults();
};

void TestUiPreferences::init() {
  QCoreApplication::setOrganizationName(
      QStringLiteral("Project-Ro-ASD-TestSuite"));
  QCoreApplication::setApplicationName(
      QStringLiteral("ro-screenshot-ui-prefs"));

  QSettings settings;
  settings.clear();
  settings.sync();
}

void TestUiPreferences::defaults() {
  UiPreferencesManager preferences;

  QVERIFY(preferences.themeMode() == QStringLiteral("light") ||
          preferences.themeMode() == QStringLiteral("dark"));
  QCOMPARE(preferences.isSidebarCollapsed(), false);
}

void TestUiPreferences::persistAndRestore() {
  {
    UiPreferencesManager preferences;
    QSignalSpy sidebarSpy(&preferences,
                          &UiPreferencesManager::sidebarCollapsedChanged);

    preferences.setSidebarCollapsed(true);

    QCOMPARE(sidebarSpy.count(), 1);
  }

  UiPreferencesManager reloadedPreferences;
  QCOMPARE(reloadedPreferences.isSidebarCollapsed(), true);
}

void TestUiPreferences::ignoresStoredThemeMode() {
  // A theme saved by an older version must not override the system scheme.
  const QString systemMode = UiPreferencesManager().themeMode();
  const QString otherMode = systemMode == QStringLiteral("dark")
                                ? QStringLiteral("light")
                                : QStringLiteral("dark");
  {
    QSettings settings;
    settings.setValue(QStringLiteral("ui/themeMode"), otherMode);
    settings.sync();
  }

  UiPreferencesManager preferences;
  QCOMPARE(preferences.themeMode(), systemMode);
  QSettings settings;
  QVERIFY(!settings.contains(QStringLiteral("ui/themeMode")));
}

void TestUiPreferences::sidebarPreference() {
  UiPreferencesManager preferences;
  QSignalSpy sidebarSpy(&preferences,
                        &UiPreferencesManager::sidebarCollapsedChanged);

  preferences.toggleSidebar();
  QCOMPARE(preferences.isSidebarCollapsed(), true);
  QCOMPARE(sidebarSpy.count(), 1);

  preferences.toggleSidebar();
  QCOMPARE(preferences.isSidebarCollapsed(), false);
  QCOMPARE(sidebarSpy.count(), 2);
}

void TestUiPreferences::resetToDefaults() {
  UiPreferencesManager preferences;

  preferences.setSidebarCollapsed(true);
  preferences.resetToDefaults();
  QVERIFY(preferences.themeMode() == QStringLiteral("light") ||
          preferences.themeMode() == QStringLiteral("dark"));
  QCOMPARE(preferences.isSidebarCollapsed(), false);
}

QTEST_GUILESS_MAIN(TestUiPreferences)

#include "test_ui_preferences.moc"