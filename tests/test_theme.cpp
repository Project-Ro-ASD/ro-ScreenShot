#include "ui/ThemeIconProvider.hpp"
#include <QObject>
#include <QQmlContext>
#include <QQmlEngine>
#include <QtQuickTest/quicktest.h>

// Test double for ro_screenshot::UiPreferencesManager.
// In production, themeMode is read-only (follows the system color scheme) and
// animationDurationFactor is CONSTANT (read from kdeglobals). Here both are
// writable with dedicated notify signals so tst_theme.qml can switch palettes
// and motion scales within a single QML engine instance.
class ThemePreferences : public QObject {
  Q_OBJECT
  Q_PROPERTY(QString themeMode MEMBER themeMode NOTIFY themeModeChanged)
  Q_PROPERTY(qreal animationDurationFactor MEMBER factor NOTIFY
                 animationDurationFactorChanged)

public:
  QString themeMode = QStringLiteral("light");
  qreal factor = 1.0;

signals:
  void themeModeChanged();
  void animationDurationFactorChanged();
};

class ThemeSetup : public QObject {
  Q_OBJECT
public slots:
  void qmlEngineAvailable(QQmlEngine *engine) {
    engine->addImageProvider(QStringLiteral("ro-theme-icon"),
                             new ro_screenshot::ThemeIconProvider);
    engine->rootContext()->setContextProperty("UiPreferencesManager",
                                              &preferences);
  }

private:
  ThemePreferences preferences;
};

QUICK_TEST_MAIN_WITH_SETUP(ro_theme, ThemeSetup)
#include "test_theme.moc"
