#include "core/DesktopFeedback.hpp"
#include "core/LanguageManager.hpp"
#include "core/advanced/AutostartManager.hpp"
#include "core/advanced/CloudShareManager.hpp"
#include "core/advanced/OcrEngine.hpp"
#include "core/advanced/QrCodeDetector.hpp"
#include "core/advanced/ScreenRecorderEngine.hpp"
#include "core/shortcuts/ShortcutManager.hpp"
#include <QColor>
#include <QDir>
#include <QFile>
#include <QKeySequence>
#include <QMap>
#include <QQmlEngine>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QTranslator>

using namespace ro_screenshot;

namespace {
QString translatedAppName(const QString &language) {
  QTranslator translator;
  const QString dir = QStringLiteral(RO_SOURCE_DIR "/i18n/");
  if (!translator.load(dir + "ro-screenshot_" + language + ".qm")) {
    return {};
  }
  return translator.translate("MainHub", "Screenshot");
}
} // namespace

class TestShortcutsAndAdvanced : public QObject {
  Q_OBJECT

  QTemporaryDir m_envDir;

private slots:
  void initTestCase() {
    QVERIFY(m_envDir.isValid());
    QStandardPaths::setTestModeEnabled(true);
    const QString configDir = m_envDir.filePath(QStringLiteral("config"));
    const QString dataDir = m_envDir.filePath(QStringLiteral("data"));
    const QString cacheDir = m_envDir.filePath(QStringLiteral("cache"));
    QVERIFY(QDir().mkpath(configDir));
    QVERIFY(QDir().mkpath(dataDir));
    QVERIFY(QDir().mkpath(cacheDir));
    qputenv("XDG_CONFIG_HOME", configDir.toUtf8());
    qputenv("XDG_DATA_HOME", dataDir.toUtf8());
    qputenv("XDG_CACHE_HOME", cacheDir.toUtf8());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, configDir);
    QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope,
                       configDir);
  }

  void testShortcutManagerDefinitions() {
    ShortcutManager mgr;
    const auto list = mgr.shortcuts();
    QCOMPARE(list.size(), 12);

    // Verify key shortcut actions exist
    QCOMPARE(mgr.keySequence(ShortcutAction::CaptureRegion),
             QStringLiteral("Ctrl+Shift+Print"));
    QCOMPARE(mgr.keySequence(ShortcutAction::CaptureFullscreen),
             QStringLiteral("Print"));
    QCOMPARE(mgr.keySequence(ShortcutAction::CaptureWindow),
             QStringLiteral("Alt+Print"));
    QCOMPARE(mgr.keySequence(ShortcutAction::CaptureLastRegion),
             QStringLiteral("Shift+Print"));
    QCOMPARE(mgr.keySequence(ShortcutAction::ColorPicker),
             QStringLiteral("Meta+Shift+C"));
    QCOMPARE(mgr.keySequence(ShortcutAction::ToggleRecording),
             QStringLiteral("Ctrl+Shift+R"));
  }

  void testShortcutConflictDetection() {
    ShortcutManager mgr;
    mgr.resetToDefaults();

    // No conflicts initially
    QCOMPARE(mgr.allConflicts().size(), 0);

    // Try setting region shortcut to match fullscreen (Print)
    ShortcutAction conflict;
    const bool hasConf =
        mgr.hasConflict(ShortcutAction::CaptureRegion, "Print", &conflict);
    QVERIFY(hasConf);
    QCOMPARE(conflict, ShortcutAction::CaptureFullscreen);

    // Change sequence and verify
    mgr.setKeySequence(ShortcutAction::CaptureRegion, "Ctrl+F12");
    QCOMPARE(mgr.keySequence(ShortcutAction::CaptureRegion),
             QStringLiteral("Ctrl+F12"));

    // Reset to defaults
    mgr.resetToDefaults();
    QCOMPARE(mgr.keySequence(ShortcutAction::CaptureRegion),
             QStringLiteral("Ctrl+Shift+Print"));
  }

  void testShortcutConfigGenerators() {
    ShortcutManager mgr;
    mgr.resetToDefaults();

    const QString kde = mgr.generateKdeShortcutsConfig();
    QVERIFY(kde.contains("org.ro_asd.ro_screenshot.desktop"));
    QVERIFY(kde.contains("ro-screenshot --region"));
    // Real .desktop action names are emitted instead of internal ids
    for (const QString &actionName :
         {QStringLiteral("CaptureRegion"), QStringLiteral("CaptureFullscreen"),
          QStringLiteral("CaptureWindow"), QStringLiteral("CaptureLastRegion"),
          QStringLiteral("CaptureRegionCopy"),
          QStringLiteral("CaptureRegionSave"), QStringLiteral("CaptureDelayed"),
          QStringLiteral("OpenLibrary"), QStringLiteral("OpenSettings")}) {
      QVERIFY2(kde.contains(QStringLiteral("\n%1=").arg(actionName)),
               qPrintable(actionName));
    }
    QVERIFY(!kde.contains(QStringLiteral("\nregion=")));
    QVERIFY(!kde.contains(QStringLiteral("\nfullscreen=")));
    QVERIFY(!kde.contains(QStringLiteral("\nwindow=")));

    const QString gnome = mgr.generateGnomeShortcutsScript();
    QVERIFY(gnome.contains("custom-keybindings"));
    QVERIFY(gnome.contains("ro-screenshot-region/"));
    QVERIFY(gnome.contains("ro-screenshot-fullscreen/"));
    QVERIFY(!gnome.contains("custom0/"));
    QVERIFY(gnome.contains("case \"$UPDATED\" in"));
    QVERIFY(gnome.contains("ro-screenshot --fullscreen"));

    const QString hypr = mgr.generateHyprlandConfig();
    QVERIFY(hypr.contains("bind ="));
    QVERIFY(hypr.contains("ro-screenshot --last-region"));

    const QString sway = mgr.generateSwayConfig();
    QVERIFY(sway.contains("bindsym"));
    QVERIFY(sway.contains("ro-screenshot --library"));

    // Clearing a key sequence must skip emitting invalid empty binds
    QVERIFY(mgr.setKeySequence(ShortcutAction::CaptureRegion, QString()));
    const QString hyprCleared = mgr.generateHyprlandConfig();
    QVERIFY(!hyprCleared.contains(
        QStringLiteral("exec, ro-screenshot --region\n")));
    QVERIFY(!hyprCleared.contains(QStringLiteral("bind = , ,")));

    const QString swayCleared = mgr.generateSwayConfig();
    QVERIFY(
        !swayCleared.contains(QStringLiteral("exec ro-screenshot --region\n")));
    QVERIFY(!swayCleared.contains(QStringLiteral("bindsym  exec")));

    mgr.resetToDefaults();
  }

  void testDesktopShortcutsParity() {
    QFile entry(RO_SOURCE_DIR "/data/org.ro_asd.ro_screenshot.desktop");
    QVERIFY(entry.open(QIODevice::ReadOnly | QIODevice::Text));
    const QString content = QString::fromUtf8(entry.readAll());

    QSet<QString> declaredActions;
    QMap<QString, QString> desktopShortcuts;
    QString currentAction;
    for (const QString &rawLine : content.split(QLatin1Char('\n'))) {
      const QString line = rawLine.trimmed();
      if (line.startsWith(QStringLiteral("Actions="))) {
        const QStringList parts =
            line.mid(8).split(QLatin1Char(';'), Qt::SkipEmptyParts);
        for (const QString &act : parts) {
          declaredActions.insert(act);
        }
      } else if (line.startsWith(QStringLiteral("[Desktop Action ")) &&
                 line.endsWith(QLatin1Char(']'))) {
        currentAction = line.mid(16, line.size() - 17);
      } else if (line.startsWith(QLatin1Char('['))) {
        currentAction.clear();
      } else if (!currentAction.isEmpty() &&
                 line.startsWith(QStringLiteral("X-KDE-Shortcuts="))) {
        desktopShortcuts.insert(currentAction, line.mid(16).trimmed());
      }
    }

    QCOMPARE(desktopShortcuts.size(), 7);

    // Every X-KDE-Shortcuts in .desktop must be unique (zero collisions)
    QSet<QString> seenDesktopSeqs;
    for (auto it = desktopShortcuts.constBegin();
         it != desktopShortcuts.constEnd(); ++it) {
      QVERIFY(declaredActions.contains(it.key()));
      const QString normalized = QKeySequence::fromString(it.value())
                                     .toString(QKeySequence::PortableText);
      QVERIFY2(!normalized.isEmpty(), qPrintable(it.key()));
      QVERIFY2(!seenDesktopSeqs.contains(normalized),
               qPrintable(QStringLiteral("Duplicate .desktop shortcut: %1")
                              .arg(normalized)));
      seenDesktopSeqs.insert(normalized);
    }

    // Reconcile .desktop X-KDE-Shortcuts with ShortcutManager defaults
    ShortcutManager mgr;
    mgr.resetToDefaults();
    QCOMPARE(mgr.allConflicts().size(), 0);

    const QMap<QString, ShortcutAction> actionMap = {
        {QStringLiteral("CaptureRegion"), ShortcutAction::CaptureRegion},
        {QStringLiteral("CaptureFullscreen"),
         ShortcutAction::CaptureFullscreen},
        {QStringLiteral("CaptureWindow"), ShortcutAction::CaptureWindow},
        {QStringLiteral("CaptureLastRegion"),
         ShortcutAction::CaptureLastRegion},
        {QStringLiteral("CaptureRegionCopy"),
         ShortcutAction::CaptureRegionCopyOnly},
        {QStringLiteral("CaptureRegionSave"),
         ShortcutAction::CaptureRegionSaveOnly},
        {QStringLiteral("CaptureDelayed"),
         ShortcutAction::CaptureFullscreenDelayed},
    };

    for (auto it = actionMap.constBegin(); it != actionMap.constEnd(); ++it) {
      QVERIFY(desktopShortcuts.contains(it.key()));
      QCOMPARE(QKeySequence::fromString(desktopShortcuts.value(it.key()))
                   .toString(QKeySequence::PortableText),
               QKeySequence::fromString(mgr.keySequence(it.value()))
                   .toString(QKeySequence::PortableText));
    }

    // Ensure no .desktop shortcut collides with non-mapped ShortcutManager
    // defaults
    const QSet<ShortcutAction> mappedActions(actionMap.constBegin(),
                                             actionMap.constEnd());
    for (const ShortcutItem &item : mgr.shortcuts()) {
      if (mappedActions.contains(item.action)) {
        continue;
      }
      const QString normalized =
          QKeySequence::fromString(item.defaultKeySequence)
              .toString(QKeySequence::PortableText);
      QVERIFY2(!seenDesktopSeqs.contains(normalized),
               qPrintable(QStringLiteral("Collision with .desktop: %1 (%2)")
                              .arg(item.id, normalized)));
    }

    // Every emitted key in generateKdeShortcutsConfig() must match a .desktop
    // action
    const QString kde = mgr.generateKdeShortcutsConfig();
    for (const QString &rawLine : kde.split(QLatin1Char('\n'))) {
      const QString line = rawLine.trimmed();
      if (line.isEmpty() || line.startsWith(QLatin1Char('#')) ||
          line.startsWith(QLatin1Char('[')) ||
          line.startsWith(QStringLiteral("_k_friendly_name="))) {
        continue;
      }
      const qsizetype eq = line.indexOf(QLatin1Char('='));
      QVERIFY(eq > 0);
      const QString emittedAction = line.left(eq);
      QVERIFY2(declaredActions.contains(emittedAction),
               qPrintable(emittedAction));
    }
  }

  void testDesktopFeedbackColorFormats() {
    const QColor redColor(255, 0, 0);
    const ColorSample sample = DesktopFeedback::sampleColor(redColor);
    QCOMPARE(sample.hex, QStringLiteral("#FF0000"));
    QCOMPARE(sample.rgb, QStringLiteral("rgb(255, 0, 0)"));
    QCOMPARE(sample.hsl, QStringLiteral("hsl(0, 100%, 50%)"));

    QCOMPARE(DesktopFeedback::formatColor(redColor, ColorFormat::Hex),
             QStringLiteral("#FF0000"));
    QCOMPARE(DesktopFeedback::formatColor(redColor, ColorFormat::Rgb),
             QStringLiteral("rgb(255, 0, 0)"));
    QCOMPARE(DesktopFeedback::formatColor(redColor, ColorFormat::Hsl),
             QStringLiteral("hsl(0, 100%, 50%)"));
  }

  void testSecureCredentialStore() {
    SecureCredentialStore store;
    const QString service = "Nextcloud";
    const QString account = "user@test.org";
    const QString secret = "super_secret_token_12345";

    QVERIFY(store.storeSecret(service, account, secret));
    const QString retrieved = store.retrieveSecret(service, account);
    QCOMPARE(retrieved, secret);

    QVERIFY(store.deleteSecret(service, account));
    QVERIFY(store.retrieveSecret(service, account).isEmpty());
  }

  void testApplicationDisplayNameTranslations() {
    QCOMPARE(translatedAppName("tr"), QString("Ekran Görüntüsü"));
    QCOMPARE(translatedAppName("en"), QString("Screenshot"));
    QCOMPARE(translatedAppName("de"), QString("Bildschirmfoto"));
    QCOMPARE(translatedAppName("es"), QString("Captura de pantalla"));
  }

  void testDesktopEntryDisplayName() {
    QFile entry(RO_SOURCE_DIR "/data/org.ro_asd.ro_screenshot.desktop");
    QVERIFY(entry.open(QIODevice::ReadOnly | QIODevice::Text));
    const QString content = QString::fromUtf8(entry.readAll());
    const QString mainEntry = content.section("\n\n", 0, 0);
    QVERIFY(mainEntry.contains("\nName=Screenshot\n"));
    QVERIFY(mainEntry.contains("\nName[tr]=Ekran Görüntüsü\n"));
    // Eski marka adı aramada bulunmaya devam eder.
    QVERIFY(mainEntry.contains("Keywords=ro-ScreenShot;"));
    QVERIFY(mainEntry.contains("Keywords[tr]=ro-ScreenShot;"));
    QVERIFY(mainEntry.contains("\nExec=ro-screenshot\n"));
  }

  void testAutostartManager() {
    QVERIFY(QStandardPaths::isTestModeEnabled());
    AutostartManager autostart;
    const QString path = autostart.autostartFilePath();
    QVERIFY(path.contains("autostart"));
    // Ensure we never touch the user's real autostart file
    QVERIFY(path.contains(QStringLiteral("qttest"), Qt::CaseInsensitive) ||
            path.startsWith(m_envDir.path()));

    QVERIFY(autostart.setAutostartEnabled(true));
    QVERIFY(autostart.isAutostartEnabled());
    QVERIFY(QFile::exists(path));
    {
      QFile entry(path);
      QVERIFY(entry.open(QIODevice::ReadOnly | QIODevice::Text));
      const QString content = QString::fromUtf8(entry.readAll());
      // Görünen ad işlevseldir; "ro-" takısı komut ve kimlikte kalır.
      QVERIFY(content.contains("\nName=Screenshot\n"));
      QVERIFY(content.contains("\nName[tr]=Ekran Görüntüsü\n"));
      QVERIFY(content.contains("Exec=ro-screenshot --tray"));
    }

    QVERIFY(autostart.setAutostartEnabled(false));
    QVERIFY(!autostart.isAutostartEnabled());
    QVERIFY(!QFile::exists(path));
  }

  void testScreenRecorderEngineStateMachine() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    ScreenRecorderEngine recorder;
    QCOMPARE(recorder.state(), ScreenRecorderEngine::RecordingState::Idle);
    QCOMPARE(recorder.isRecording(), false);

    ScreenRecorderEngine::RecordingOptions opt;
    opt.outputPath = tempDir.filePath(QStringLiteral("test_rec.mp4"));

    QVERIFY(recorder.startRecording(opt));
    QCOMPARE(recorder.state(), ScreenRecorderEngine::RecordingState::Recording);
    QVERIFY(recorder.isRecording());

    QVERIFY(recorder.pauseRecording());
    QCOMPARE(recorder.state(), ScreenRecorderEngine::RecordingState::Paused);
    QVERIFY(recorder.isPaused());

    QVERIFY(recorder.resumeRecording());
    QCOMPARE(recorder.state(), ScreenRecorderEngine::RecordingState::Recording);

    QVERIFY(recorder.stopRecording());
    QCOMPARE(recorder.state(), ScreenRecorderEngine::RecordingState::Idle);
  }

  void testOcrEngineLanguages() {
    OcrEngine ocr;
    const auto langs = ocr.availableLanguages();
    QVERIFY(!langs.isEmpty());
    ocr.setDefaultLanguage("tur");
    QCOMPARE(ocr.defaultLanguage(), QStringLiteral("tur"));
  }

  void testLanguageManagerCleansLegacyKeysAndLoadsSupportedLanguages() {
    {
      QSettings seeded(QStringLiteral("ro-asd"),
                       QStringLiteral("ro-screenshot"));
      seeded.setValue(QStringLiteral("General/FollowSystemLanguage"), false);
      seeded.setValue(QStringLiteral("General/LanguageOverride"),
                      QStringLiteral("de"));
      seeded.setValue(QStringLiteral("General/Language"), QStringLiteral("tr"));
      seeded.sync();
      QVERIFY(seeded.contains(QStringLiteral("General/FollowSystemLanguage")));
      QVERIFY(seeded.contains(QStringLiteral("General/LanguageOverride")));
      QVERIFY(seeded.contains(QStringLiteral("General/Language")));
    }

    QQmlEngine qmlEngine;
    QTranslator translator;
    LanguageManager manager(QCoreApplication::instance(), &qmlEngine,
                            &translator);

    QSettings after(QStringLiteral("ro-asd"), QStringLiteral("ro-screenshot"));
    after.sync();
    QVERIFY(!after.contains(QStringLiteral("General/FollowSystemLanguage")));
    QVERIFY(!after.contains(QStringLiteral("General/LanguageOverride")));
    QVERIFY(!after.contains(QStringLiteral("General/Language")));

    const QStringList supported = {QStringLiteral("tr"), QStringLiteral("en"),
                                   QStringLiteral("de"), QStringLiteral("es")};
    QVERIFY(supported.contains(manager.currentLanguage()));
    QVERIFY(!manager.currentLanguageLabel().isEmpty());

    QCOMPARE(manager.displayNameForLanguage(QStringLiteral("tr")),
             QStringLiteral("Türkçe"));
    QCOMPARE(manager.displayNameForLanguage(QStringLiteral("en")),
             QStringLiteral("English"));
    QCOMPARE(manager.displayNameForLanguage(QStringLiteral("de")),
             QStringLiteral("Deutsch"));
    QCOMPARE(manager.displayNameForLanguage(QStringLiteral("es")),
             QStringLiteral("Español"));
    QCOMPARE(manager.displayNameForLanguage(QStringLiteral("fr")),
             QStringLiteral("Français"));
    QCOMPARE(manager.displayNameForLanguage(QStringLiteral("xx")),
             QStringLiteral("xx"));

    // Verify all supported language catalogs load cleanly without crashing
    for (const QString &code : supported) {
      QTranslator langTranslator;
      const QString qmPath =
          QStringLiteral(RO_SOURCE_DIR "/i18n/ro-screenshot_") + code +
          QStringLiteral(".qm");
      QVERIFY2(langTranslator.load(qmPath), qPrintable(qmPath));
    }

    // Null dependencies must also be handled safely without crashing
    LanguageManager headlessManager(nullptr, nullptr, nullptr);
    QVERIFY(supported.contains(headlessManager.currentLanguage()));

    QCoreApplication::removeTranslator(&translator);
  }

  void testAutostartManagerHonorsHiddenAndGnomeDisabledFlags() {
    QVERIFY(QStandardPaths::isTestModeEnabled());
    AutostartManager autostart;
    const QString path = autostart.autostartFilePath();
    QVERIFY(path.contains(QStringLiteral("qttest"), Qt::CaseInsensitive) ||
            path.startsWith(m_envDir.path()));
    QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));

    auto writeDesktopFile = [&path](const QByteArray &content) {
      QFile f(path);
      if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate |
                  QIODevice::Text)) {
        return false;
      }
      const bool ok = (f.write(content) == content.size());
      f.close();
      return ok;
    };

    // Baseline enabled entry
    QVERIFY(writeDesktopFile("[Desktop Entry]\n"
                             "Type=Application\n"
                             "Name=Screenshot\n"
                             "Exec=ro-screenshot --tray\n"
                             "X-GNOME-Autostart-enabled=true\n"));
    QVERIFY(autostart.isAutostartEnabled());

    // Hidden=true disables autostart
    QVERIFY(writeDesktopFile("[Desktop Entry]\n"
                             "Type=Application\n"
                             "Name=Screenshot\n"
                             "Exec=ro-screenshot --tray\n"
                             "Hidden=true\n"));
    QVERIFY(!autostart.isAutostartEnabled());

    // Case-insensitive Hidden=True also disables autostart
    QVERIFY(writeDesktopFile("[Desktop Entry]\n"
                             "Type=Application\n"
                             "Hidden = True\n"));
    QVERIFY(!autostart.isAutostartEnabled());

    // X-GNOME-Autostart-enabled=false disables autostart
    QVERIFY(writeDesktopFile("[Desktop Entry]\n"
                             "Type=Application\n"
                             "Name=Screenshot\n"
                             "Exec=ro-screenshot --tray\n"
                             "X-GNOME-Autostart-enabled=false\n"));
    QVERIFY(!autostart.isAutostartEnabled());

    // Case-insensitive X-GNOME-Autostart-enabled=FALSE also disables autostart
    QVERIFY(writeDesktopFile("[Desktop Entry]\n"
                             "Type=Application\n"
                             "X-GNOME-Autostart-enabled = FALSE\n"));
    QVERIFY(!autostart.isAutostartEnabled());

    // Hidden=true in another section must not disable [Desktop Entry]
    QVERIFY(writeDesktopFile("[Desktop Entry]\n"
                             "Type=Application\n"
                             "X-GNOME-Autostart-enabled=true\n"
                             "\n"
                             "[Desktop Action Extra]\n"
                             "Hidden=true\n"));
    QVERIFY(autostart.isAutostartEnabled());

    QVERIFY(autostart.setAutostartEnabled(false));
    QVERIFY(!QFile::exists(path));
  }
};

QTEST_MAIN(TestShortcutsAndAdvanced)
#include "test_shortcuts_and_advanced.moc"
