#include "core/CaptureEngine.hpp"
#include "core/DBusService.hpp"
#include "core/DesktopFeedback.hpp"
#include "core/LanguageManager.hpp"
#include "core/LibraryManager.hpp"
#include "core/SettingsManager.hpp"
#include "core/Types.hpp"
#include "core/UiPreferencesManager.hpp"
#include "core/advanced/AiAssistantEngine.hpp"
#include "core/advanced/AutostartManager.hpp"
#include "core/advanced/EphemeralShotManager.hpp"
#include "core/advanced/LivePresentationOverlay.hpp"
#include "core/advanced/ScreenRecorderEngine.hpp"
#include "core/advanced/SystemTrayManager.hpp"
#include "core/advanced/VaultManager.hpp"
#include "core/shortcuts/ShortcutManager.hpp"
#include "ui/ThemeIconProvider.hpp"

#include <QBuffer>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QDBusInterface>
#include <QDBusReply>
#include <QDebug>
#include <QDesktopServices>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QPointer>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlError>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QTimer>
#include <QTranslator>
#include <QUrl>
#include <iostream>

using namespace ro_screenshot;

int main(int argc, char *argv[]) {
  // Silence verbose Qt internal framework info logs
  QLoggingCategory::setFilterRules(
      QStringLiteral("qt.multimedia.ffmpeg*=false\n"
                     "qt.multimedia*=false\n"
                     "qt.qpa.services.info=false"));

  // The application only uses Qt Multimedia for QSoundEffect. Loading its
  // FFmpeg plugin probes every hardware video device, which makes
  // libvdpau print a driver error on systems without the NVIDIA VDPAU driver.
  if (qEnvironmentVariableIsEmpty("QT_FFMPEG_DECODING_HW_DEVICE_TYPES")) {
    qputenv("QT_FFMPEG_DECODING_HW_DEVICE_TYPES", QByteArrayLiteral(","));
  }
  if (qEnvironmentVariableIsEmpty("QT_FFMPEG_ENCODING_HW_DEVICE_TYPES")) {
    qputenv("QT_FFMPEG_ENCODING_HW_DEVICE_TYPES", QByteArrayLiteral(","));
  }

  if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE"))
    QQuickStyle::setStyle(QStringLiteral("Material"));
  QGuiApplication app(argc, argv);
  app.setApplicationName("ro-screenshot");
  // Kullanıcıya görünen ad; çeviri yüklendikten sonra sistem diline göre
  // yeniden ayarlanır (Ekran Görüntüsü / Screenshot). Kimlik ve ayar yolu
  // "ro-screenshot" olarak kalır.
  app.setApplicationDisplayName(QStringLiteral("Screenshot"));
  app.setOrganizationName("ro-asd");
  app.setOrganizationDomain("ro-asd.org");
  app.setApplicationVersion(QStringLiteral(RO_SCREENSHOT_VERSION));
  // Wayland matches the window to the .desktop entry (taskbar icon, name) and
  // xdg-desktop-portal uses it to identify the application. An uninstalled
  // build has no entry yet, so skip it rather than failing host registration.
  const QString desktopFileName = QStringLiteral("org.ro_asd.ro_screenshot");
  if (!QStandardPaths::locate(QStandardPaths::ApplicationsLocation,
                              desktopFileName + QStringLiteral(".desktop"))
           .isEmpty()) {
    QGuiApplication::setDesktopFileName(desktopFileName);
  }

  QCommandLineParser parser;
  parser.setApplicationDescription(
      "ro-ScreenShot: Modern Linux & Wayland Screen Capture and Gallery Tool");
  parser.addHelpOption();
  parser.addVersionOption();

  QCommandLineOption regionOption({"r", "region"},
                                  "Bölge seçimi (Sniper) modunda başlat.");
  QCommandLineOption fullscreenOption({"f", "fullscreen"},
                                      "Tam ekran yakalama modunda başlat.");
  QCommandLineOption windowOption({"w", "window"},
                                  "Pencere yakalama modunda başlat.");
  QCommandLineOption lastRegionOption(
      "last-region", "Önceki bölge sınırlarıyla yeniden yakala.");
  QCommandLineOption libraryOption({"l", "library"},
                                   "Galeri / Kütüphane görünümünü aç.");
  QCommandLineOption settingsOption({"s", "settings"},
                                    "Ayarlar görünümünü aç.");
  QCommandLineOption delayOption({"d", "delay"},
                                 "Yakalama öncesi gecikme süresi (saniye).",
                                 "saniye", "0");
  QCommandLineOption outputOption({"o", "output"},
                                  "Özel kayıt dosya veya dizin yolu.", "yol");
  QCommandLineOption formatOption("format", "Görsel formatı (png, jpg, webp).",
                                  "format");
  QCommandLineOption qualityOption("quality", "Görsel kalitesi (1-100).",
                                   "kalite");
  QCommandLineOption copyOnlyOption("copy-only",
                                    "Yalnızca panoya kopyala; diske kaydetme.");
  QCommandLineOption saveOnlyOption("save-only",
                                    "Yalnızca diske kaydet; panoya kopyalama.");
  QCommandLineOption stdoutOption(
      "stdout", "Görsel verisini standart çıktıya (stdout) aktar.");
  QCommandLineOption jsonOption(
      "json", "Sonuçları yapılandırılmış JSON olarak döndür.");
  QCommandLineOption colorPickerOption("color-picker",
                                       "Renk seçici damlalık modunu başlat.");
  QCommandLineOption recordOption("record",
                                  "Ekran kaydını başlat veya durdur.");
  QCommandLineOption genShortcutsOption(
      "generate-shortcuts",
      "Kısayol yapılandırmasını yazdır (gnome, hyprland, sway, kde).", "ortam");
  QCommandLineOption autostartOption(
      "autostart", "Başlangıçta çalışmayı ayarla (enable, disable).", "durum");
  QCommandLineOption trayOption("tray",
                                "Sistem tepsisinde arka planda başlat.");
  QCommandLineOption renderOption(
      "render-to", "Main pencereyi PNG olarak çiz ve çık (doc).", "file");

  parser.addOption(regionOption);
  parser.addOption(fullscreenOption);
  parser.addOption(windowOption);
  parser.addOption(lastRegionOption);
  parser.addOption(libraryOption);
  parser.addOption(settingsOption);
  parser.addOption(delayOption);
  parser.addOption(outputOption);
  parser.addOption(formatOption);
  parser.addOption(qualityOption);
  parser.addOption(copyOnlyOption);
  parser.addOption(saveOnlyOption);
  parser.addOption(stdoutOption);
  parser.addOption(jsonOption);
  parser.addOption(colorPickerOption);
  parser.addOption(recordOption);
  parser.addOption(genShortcutsOption);
  parser.addOption(autostartOption);
  parser.addOption(trayOption);
  parser.addOption(renderOption);

  parser.process(app);

  // Shortcut generation CLI handler
  if (parser.isSet(genShortcutsOption)) {
    ShortcutManager shortcutMgr;
    const QString target = parser.value(genShortcutsOption).toLower();
    if (target == "kde") {
      std::cout << shortcutMgr.generateKdeShortcutsConfig().toStdString();
    } else if (target == "gnome") {
      std::cout << shortcutMgr.generateGnomeShortcutsScript().toStdString();
    } else if (target == "hyprland") {
      std::cout << shortcutMgr.generateHyprlandConfig().toStdString();
    } else if (target == "sway") {
      std::cout << shortcutMgr.generateSwayConfig().toStdString();
    } else {
      std::cerr << "Geçersiz kısayol ortamı. Desteklenenler: kde, gnome, "
                   "hyprland, sway\n";
      return static_cast<int>(StructuredExitCode::InvalidArguments);
    }
    return static_cast<int>(StructuredExitCode::Success);
  }

  // Autostart CLI handler
  if (parser.isSet(autostartOption)) {
    AutostartManager autostartMgr;
    const QString action = parser.value(autostartOption).toLower();
    if (action == "enable") {
      const bool ok = autostartMgr.setAutostartEnabled(true);
      std::cout << (ok ? "Başlangıçta çalıştırma aktif edildi.\n"
                       : "Başlangıçta çalıştırma ayarlanamadı.\n");
      return ok ? static_cast<int>(StructuredExitCode::Success)
                : static_cast<int>(StructuredExitCode::GeneralError);
    } else if (action == "disable") {
      const bool ok = autostartMgr.setAutostartEnabled(false);
      std::cout << (ok ? "Başlangıçta çalıştırma devre dışı bırakıldı.\n"
                       : "Başlangıçta çalıştırma ayarlanamadı.\n");
      return ok ? static_cast<int>(StructuredExitCode::Success)
                : static_cast<int>(StructuredExitCode::GeneralError);
    } else {
      std::cerr << "Geçersiz autostart parametresi. Desteklenenler: enable, "
                   "disable\n";
      return static_cast<int>(StructuredExitCode::InvalidArguments);
    }
  }

  // Delay argument validation
  bool delayIsValid = false;
  const int delaySec = parser.value(delayOption).toInt(&delayIsValid);
  if (!delayIsValid || delaySec < 0 || delaySec > 3600) {
    qCritical("--delay must be an integer between 0 and 3600 seconds.");
    return static_cast<int>(StructuredExitCode::InvalidArguments);
  }

  if (parser.isSet(copyOnlyOption) && parser.isSet(saveOnlyOption)) {
    qCritical("--copy-only and --save-only cannot be used together.");
    return static_cast<int>(StructuredExitCode::InvalidArguments);
  }

  if (parser.isSet(jsonOption) && parser.isSet(stdoutOption)) {
    qCritical("--json and --stdout cannot be used together.");
    return static_cast<int>(StructuredExitCode::InvalidArguments);
  }

  if (parser.isSet(formatOption)) {
    const QString format = parser.value(formatOption).toLower();
    if (format != QStringLiteral("png") && format != QStringLiteral("jpg") &&
        format != QStringLiteral("jpeg") && format != QStringLiteral("webp")) {
      qCritical("--format must be one of: png, jpg, jpeg, webp.");
      return static_cast<int>(StructuredExitCode::InvalidArguments);
    }
  }

  if (parser.isSet(qualityOption)) {
    bool qualityIsValid = false;
    const int quality = parser.value(qualityOption).toInt(&qualityIsValid);
    if (!qualityIsValid || quality < 1 || quality > 100) {
      qCritical("--quality must be an integer between 1 and 100.");
      return static_cast<int>(StructuredExitCode::InvalidArguments);
    }
  }

  const QString captureAction =
      parser.isSet(copyOnlyOption)
          ? QStringLiteral("copy")
          : (parser.isSet(saveOnlyOption) ? QStringLiteral("save") : QString());

  const bool hasCaptureRequest =
      parser.isSet(regionOption) || parser.isSet(fullscreenOption) ||
      parser.isSet(windowOption) || parser.isSet(lastRegionOption) ||
      parser.isSet(colorPickerOption) || parser.isSet(delayOption);

  const bool bypassSingleInstanceDBus =
      parser.isSet(stdoutOption) || parser.isSet(jsonOption) ||
      parser.isSet(renderOption) || parser.isSet(outputOption) ||
      parser.isSet(formatOption) || parser.isSet(qualityOption);

  // Check if an instance is already running via D-Bus
  if (!bypassSingleInstanceDBus) {
    QDBusInterface iface("org.ro_asd.ScreenShot", "/org/ro_asd/ScreenShot",
                         "org.ro_asd.ScreenShot",
                         QDBusConnection::sessionBus());
    if (iface.isValid()) {
      const auto dispatchCapture =
          [&iface, delaySec, captureAction](const QString &defaultMethod,
                                            const QString &actionMethod) {
            if (captureAction.isEmpty()) {
              iface.call(QDBus::NoBlock, defaultMethod, delaySec);
            } else {
              iface.call(QDBus::NoBlock, actionMethod, delaySec, captureAction);
            }
          };

      if (parser.isSet(lastRegionOption)) {
        dispatchCapture(QStringLiteral("CaptureLastRegion"),
                        QStringLiteral("CaptureLastRegionWithAction"));
        return static_cast<int>(StructuredExitCode::Success);
      } else if (parser.isSet(fullscreenOption)) {
        dispatchCapture(QStringLiteral("CaptureFullscreen"),
                        QStringLiteral("CaptureFullscreenWithAction"));
        return static_cast<int>(StructuredExitCode::Success);
      } else if (parser.isSet(windowOption)) {
        dispatchCapture(QStringLiteral("CaptureWindow"),
                        QStringLiteral("CaptureWindowWithAction"));
        return static_cast<int>(StructuredExitCode::Success);
      } else if (parser.isSet(colorPickerOption)) {
        iface.call(QDBus::NoBlock, QStringLiteral("StartColorPicker"));
        return static_cast<int>(StructuredExitCode::Success);
      } else if (parser.isSet(recordOption)) {
        iface.call(QDBus::NoBlock, QStringLiteral("ToggleRecording"));
        return static_cast<int>(StructuredExitCode::Success);
      } else if (parser.isSet(regionOption) || parser.isSet(delayOption)) {
        dispatchCapture(QStringLiteral("CaptureRegion"),
                        QStringLiteral("CaptureRegionWithAction"));
        return static_cast<int>(StructuredExitCode::Success);
      } else if (parser.isSet(settingsOption)) {
        iface.call(QDBus::NoBlock, QStringLiteral("OpenSettings"));
        return static_cast<int>(StructuredExitCode::Success);
      } else {
        iface.call(QDBus::NoBlock, QStringLiteral("OpenLibrary"));
        return static_cast<int>(StructuredExitCode::Success);
      }
    }
  }

  // First instance initialization
  SettingsManager settingsManager;

  // Ephemeral CLI overrides (not persisted to QSettings)
  CaptureOverrides cliOverrides;
  if (parser.isSet(outputOption)) {
    const QString outVal = parser.value(outputOption);
    const QFileInfo fi(outVal);
    if (fi.isDir() || outVal.endsWith(QLatin1Char('/'))) {
      cliOverrides.saveDirectory = fi.absoluteFilePath();
    } else {
      cliOverrides.saveDirectory = fi.absolutePath();
      const QString suffix = fi.suffix().toLower();
      const bool hasImageSuffix =
          suffix == QStringLiteral("png") || suffix == QStringLiteral("jpg") ||
          suffix == QStringLiteral("jpeg") || suffix == QStringLiteral("webp");
      if (hasImageSuffix) {
        if (!fi.completeBaseName().isEmpty()) {
          cliOverrides.fileNameTemplate = fi.completeBaseName();
        }
        cliOverrides.imageFormat = suffix;
      } else if (!fi.fileName().isEmpty()) {
        cliOverrides.fileNameTemplate = fi.fileName();
      }
    }
  }
  if (parser.isSet(formatOption)) {
    cliOverrides.imageFormat = parser.value(formatOption).toLower();
  }
  if (parser.isSet(qualityOption)) {
    cliOverrides.jpegQuality = parser.value(qualityOption).toInt();
  }

  LibraryManager libraryManager(&settingsManager);
  CaptureEngine captureEngine(&settingsManager, &libraryManager);
  if (cliOverrides.hasAny()) {
    captureEngine.setCaptureOverrides(cliOverrides);
  }
  DesktopFeedback desktopFeedback;
  ShortcutManager shortcutManager;
  AutostartManager autostartManager;
  SystemTrayManager systemTrayManager;
  ScreenRecorderEngine screenRecorderEngine;
  VaultManager vaultManager;
  AiAssistantEngine aiAssistantEngine;
  EphemeralShotManager ephemeralManager;
  LivePresentationOverlay presentationOverlay;

  bool trayInitialized = false;
  if (parser.isSet(trayOption)) {
    trayInitialized = systemTrayManager.initTray();
    if (!trayInitialized) {
      qWarning() << "[tray] System tray registration unavailable; falling back "
                    "to visible main window.";
    }
  }

  DBusService dbusService(&captureEngine);
  if (!bypassSingleInstanceDBus && !dbusService.registerService()) {
    qWarning() << "[dbus] Single-instance service registration failed; "
                  "continuing without D-Bus command routing.";
  }

  QTranslator translator;
  LanguageManager languageManager(&app, nullptr, &translator);
  qmlRegisterSingletonInstance("ro_screenshot", 1, 0, "LanguageManager",
                               &languageManager);
  UiPreferencesManager uiPreferencesManager;
  qmlRegisterSingletonInstance("ro_screenshot", 1, 0, "UiPreferencesManager",
                               &uiPreferencesManager);
  QQmlApplicationEngine engine;
  languageManager.setEngine(&engine);
  engine.rootContext()->setContextProperty("UiPreferencesManager",
                                           &uiPreferencesManager);
  engine.addImageProvider(QStringLiteral("ro-theme-icon"),
                          new ThemeIconProvider);

  // Görünen ad ana pencere başlığıyla aynı çeviriyi kullanır ve dil
  // değiştiğinde güncellenir.
  const auto updateDisplayName = [&app]() {
    app.setApplicationDisplayName(
        QCoreApplication::translate("MainHub", "Screenshot"));
  };
  updateDisplayName();
  QObject::connect(&languageManager, &LanguageManager::currentLanguageChanged,
                   &app, updateDisplayName);

  engine.rootContext()->setContextProperty("settingsManager", &settingsManager);
  engine.rootContext()->setContextProperty("libraryManager", &libraryManager);
  engine.rootContext()->setContextProperty("captureEngine", &captureEngine);
  engine.rootContext()->setContextProperty("languageManager", &languageManager);
  engine.rootContext()->setContextProperty("shortcutManager", &shortcutManager);
  engine.rootContext()->setContextProperty("autostartManager",
                                           &autostartManager);
  engine.rootContext()->setContextProperty("screenRecorderEngine",
                                           &screenRecorderEngine);
  engine.rootContext()->setContextProperty("vaultManager", &vaultManager);
  engine.rootContext()->setContextProperty("aiAssistantEngine",
                                           &aiAssistantEngine);
  engine.rootContext()->setContextProperty("ephemeralManager",
                                           &ephemeralManager);
  engine.rootContext()->setContextProperty("presentationOverlay",
                                           &presentationOverlay);

  // Load Main Hub using modern QML module API
  QObject::connect(&engine, &QQmlEngine::warnings,
                   [](const QList<QQmlError> &warnings) {
                     for (const auto &warning : warnings) {
                       fprintf(stderr, "[qml] %s\n",
                               warning.toString().toUtf8().constData());
                     }
                   });
  engine.loadFromModule("ro_screenshot", "MainHub");
  if (engine.rootObjects().isEmpty()) {
    return static_cast<int>(StructuredExitCode::GeneralError);
  }

  QPointer<QObject> rootObject = engine.rootObjects().first();
  QPointer<QQuickWindow> mainWindow =
      qobject_cast<QQuickWindow *>(rootObject.data());
  const bool captureOnlyLaunch = hasCaptureRequest;

  if (parser.isSet(trayOption) && trayInitialized && mainWindow &&
      !parser.isSet(libraryOption) && !parser.isSet(settingsOption)) {
    mainWindow->hide();
  }

  // Output handling for stdout and JSON
  const bool wantsStdout = parser.isSet(stdoutOption);
  const bool wantsJson = parser.isSet(jsonOption);
  StructuredExitCode captureExitCode = StructuredExitCode::Success;
  bool jsonEmittedForCapture = false;
  bool colorPickerOnly = parser.isSet(colorPickerOption);
  bool colorPickedSuccessfully = false;

  // Progress notification gate: only show desktop progress notifications for
  // long delayed captures so instant captures are never cluttered or polluted.
  QTimer progressDelayTimer;
  progressDelayTimer.setSingleShot(true);
  bool isLongDelayedCapture = false;
  int pendingProgressPercent = 0;
  QString pendingProgressStatus;

  QObject::connect(&progressDelayTimer, &QTimer::timeout, &app,
                   [&settingsManager, &desktopFeedback, &isLongDelayedCapture,
                    &pendingProgressPercent, &pendingProgressStatus]() {
                     isLongDelayedCapture = true;
                     if (settingsManager.showNotification()) {
                       desktopFeedback.showProgress(pendingProgressPercent,
                                                    pendingProgressStatus);
                     }
                   });

  QObject::connect(
      &captureEngine, &CaptureEngine::captureProgress, &app,
      [&settingsManager, &desktopFeedback, &progressDelayTimer,
       &isLongDelayedCapture, &pendingProgressPercent,
       &pendingProgressStatus](int percent, const QString &statusText) {
        if (percent <= 10) {
          pendingProgressPercent = percent;
          pendingProgressStatus = statusText;
          isLongDelayedCapture = false;
          progressDelayTimer.start(1000);
          return;
        }
        if (progressDelayTimer.isActive()) {
          progressDelayTimer.stop();
        }
        if (!isLongDelayedCapture) {
          return;
        }
        if (percent >= 100) {
          isLongDelayedCapture = false;
          return;
        }
        if (percent == 30) {
          desktopFeedback.closeLastNotification();
          return;
        }
        if (settingsManager.showNotification()) {
          desktopFeedback.showProgress(percent, statusText);
        }
      });

  // Hide UI on capture
  QObject::connect(&captureEngine, &CaptureEngine::captureUiShouldHide, &app,
                   [mainWindow, &desktopFeedback, &captureExitCode,
                    &jsonEmittedForCapture, &colorPickedSuccessfully,
                    &progressDelayTimer, &isLongDelayedCapture]() {
                     captureExitCode = StructuredExitCode::Success;
                     jsonEmittedForCapture = false;
                     colorPickedSuccessfully = false;
                     progressDelayTimer.stop();
                     isLongDelayedCapture = false;
                     if (mainWindow) {
                       mainWindow->hide();
                     }
                     // The previous capture's notification must not end up
                     // in the next screenshot.
                     desktopFeedback.closeLastNotification();
                   });

  QObject::connect(&desktopFeedback, &DesktopFeedback::copyImageRequested,
                   &captureEngine, &CaptureEngine::copyImageToClipboard);
  QObject::connect(&desktopFeedback, &DesktopFeedback::openFileRequested, &app,
                   [](const QString &filePath) {
                     if (!filePath.isEmpty()) {
                       QDesktopServices::openUrl(QUrl::fromLocalFile(filePath));
                     }
                   });
  QObject::connect(&desktopFeedback, &DesktopFeedback::openFolderRequested,
                   &app, [](const QString &filePath) {
                     if (!filePath.isEmpty()) {
                       const QFileInfo fi(filePath);
                       QDesktopServices::openUrl(
                           QUrl::fromLocalFile(fi.absolutePath()));
                     }
                   });

  QObject::connect(&captureEngine, &CaptureEngine::captureSuccess, &app,
                   [wantsStdout, wantsJson, &captureEngine, &captureExitCode,
                    &jsonEmittedForCapture](const QString &path,
                                            const QString &fileName, bool saved,
                                            bool copied) {
                     captureExitCode = StructuredExitCode::Success;
                     if (wantsJson && !jsonEmittedForCapture) {
                       jsonEmittedForCapture = true;
                       const QImage img = captureEngine.lastCapturedImage();
                       QJsonObject jsonObj;
                       jsonObj["success"] = true;
                       jsonObj["filePath"] = path;
                       jsonObj["fileName"] = fileName;
                       jsonObj["savedToDisk"] = saved;
                       jsonObj["copiedToClipboard"] = copied;
                       jsonObj["width"] = img.width();
                       jsonObj["height"] = img.height();
                       jsonObj["timestamp"] =
                           QDateTime::currentDateTime().toString(Qt::ISODate);
                       std::cout << QJsonDocument(jsonObj)
                                        .toJson(QJsonDocument::Compact)
                                        .toStdString()
                                 << "\n";
                     }
                     if (wantsStdout) {
                       const QImage img = captureEngine.lastCapturedImage();
                       QByteArray bytes;
                       QBuffer buffer(&bytes);
                       buffer.open(QIODevice::WriteOnly);
                       img.save(&buffer, "PNG");
                       std::cout.write(bytes.constData(), bytes.size());
                       std::cout.flush();
                     }
                   });

  QObject::connect(&captureEngine, &CaptureEngine::colorCopied, &app,
                   [wantsStdout, wantsJson, &captureEngine, &captureExitCode,
                    &jsonEmittedForCapture, &colorPickerOnly,
                    &colorPickedSuccessfully](const QString &colorString) {
                     if (!colorPickerOnly) {
                       return;
                     }
                     colorPickedSuccessfully = true;
                     captureExitCode = StructuredExitCode::Success;
                     if (wantsJson && !jsonEmittedForCapture) {
                       jsonEmittedForCapture = true;
                       QJsonObject jsonObj;
                       jsonObj["success"] = true;
                       jsonObj["color"] = colorString;
                       jsonObj["copiedToClipboard"] = true;
                       jsonObj["timestamp"] =
                           QDateTime::currentDateTime().toString(Qt::ISODate);
                       std::cout << QJsonDocument(jsonObj)
                                        .toJson(QJsonDocument::Compact)
                                        .toStdString()
                                 << "\n";
                     }
                     if (wantsStdout) {
                       std::cout << colorString.toStdString() << "\n";
                       std::cout.flush();
                     }
                     colorPickerOnly = false;
                     captureEngine.cancelCapture();
                   });

  QObject::connect(&captureEngine, &CaptureEngine::captureCancelled, &app,
                   [&captureExitCode, &colorPickedSuccessfully,
                    &progressDelayTimer, &isLongDelayedCapture]() {
                     progressDelayTimer.stop();
                     isLongDelayedCapture = false;
                     if (!colorPickedSuccessfully) {
                       captureExitCode = StructuredExitCode::CaptureCancelled;
                     }
                   });

  QObject::connect(
      &captureEngine, &CaptureEngine::captureErrorCode, &app,
      [wantsJson, &captureExitCode, &jsonEmittedForCapture, &progressDelayTimer,
       &isLongDelayedCapture](const QString &msg, CaptureErrorCode code) {
        progressDelayTimer.stop();
        isLongDelayedCapture = false;
        if (code == CaptureErrorCode::Cancelled) {
          captureExitCode = StructuredExitCode::CaptureCancelled;
        } else if (code == CaptureErrorCode::DiskFull ||
                   code == CaptureErrorCode::PermissionDenied) {
          captureExitCode = StructuredExitCode::IoError;
        } else {
          captureExitCode = StructuredExitCode::CaptureFailed;
        }
        if (wantsJson && !jsonEmittedForCapture) {
          jsonEmittedForCapture = true;
          QJsonObject jsonObj;
          jsonObj["success"] = false;
          jsonObj["errorCode"] = static_cast<int>(code);
          jsonObj["errorMessage"] = msg;
          std::cout << QJsonDocument(jsonObj)
                           .toJson(QJsonDocument::Compact)
                           .toStdString()
                    << "\n";
        }
      });

  QObject::connect(
      &captureEngine, &CaptureEngine::captureUiMayRestore, &app,
      [mainWindow, captureOnlyLaunch, &app, &captureExitCode, &colorPickerOnly,
       &colorPickedSuccessfully, &progressDelayTimer, &isLongDelayedCapture]() {
        progressDelayTimer.stop();
        isLongDelayedCapture = false;
        colorPickerOnly = false;
        colorPickedSuccessfully = false;
        if (captureOnlyLaunch) {
          const int exitCode = static_cast<int>(captureExitCode);
          QTimer::singleShot(0, &app,
                             [&app, exitCode]() { app.exit(exitCode); });
          return;
        }
        if (mainWindow && !captureOnlyLaunch) {
          mainWindow->show();
          mainWindow->raise();
          mainWindow->requestActivate();
        }
      });

  // Sniper Overlay Window Component
  QQmlComponent sniperComponent(&engine, "ro_screenshot", "SniperOverlay");
  QPointer<QObject> sniperWindowObject;

  QObject::connect(
      &captureEngine, &CaptureEngine::openSniperOverlay, &app,
      [&sniperComponent, &sniperWindowObject, &colorPickerOnly](
          const QString & /*framePath*/, int frameWidth, int frameHeight) {
        if (!sniperWindowObject) {
          sniperWindowObject = sniperComponent.create();
        }
        if (sniperWindowObject) {
          QMetaObject::invokeMethod(sniperWindowObject, "prepareForNewFrame");
          QQuickWindow *win =
              qobject_cast<QQuickWindow *>(sniperWindowObject.data());
          if (win) {
            win->setProperty("sourceFrameWidth", frameWidth);
            win->setProperty("sourceFrameHeight", frameHeight);
            win->setProperty("colorPickerOnly", colorPickerOnly);
            win->showFullScreen();
            win->raise();
            win->requestActivate();
          }
        }
      });

  QObject::connect(
      &captureEngine, &CaptureEngine::closeSniperOverlay, &app,
      [&sniperWindowObject]() {
        if (sniperWindowObject) {
          sniperWindowObject->setProperty("colorPickerOnly", false);
          QQuickWindow *win =
              qobject_cast<QQuickWindow *>(sniperWindowObject.data());
          if (win) {
            win->hide();
          }
        }
      });

  // One notification per capture: the desktop (Plasma) notification, which
  // already shows a preview of the file. It is sent only after the image has
  // been taken, so it can never appear in the capture itself.
  QObject::connect(
      &captureEngine, &CaptureEngine::captureSuccess, &app,
      [&settingsManager, &desktopFeedback](
          const QString &path, const QString &name, bool saved, bool copied) {
        if (settingsManager.showNotification()) {
          desktopFeedback.showCaptureSuccess(path, name, saved, copied);
        }
        if (settingsManager.playShutterSound()) {
          desktopFeedback.playShutter();
        }
      });

  // Floating Recording HUD Component
  QQmlComponent hudComponent(&engine, "ro_screenshot", "FloatingRecordingHUD");
  QPointer<QObject> hudWindowObject;

  QObject::connect(
      &screenRecorderEngine, &ScreenRecorderEngine::stateChanged, &app,
      [&hudComponent, &hudWindowObject, &screenRecorderEngine]() {
        if (screenRecorderEngine.isRecording()) {
          if (!hudWindowObject) {
            hudWindowObject = hudComponent.create();
          }
          if (hudWindowObject) {
            QQuickWindow *win =
                qobject_cast<QQuickWindow *>(hudWindowObject.data());
            if (win)
              win->show();
          }
        } else {
          if (hudWindowObject) {
            QQuickWindow *win =
                qobject_cast<QQuickWindow *>(hudWindowObject.data());
            if (win)
              win->hide();
          }
        }
      });

  QObject::connect(
      &screenRecorderEngine, &ScreenRecorderEngine::recordingFinished, &app,
      [mainWindow, captureOnlyLaunch, &app](const QString & /*outputPath*/,
                                            bool /*isGif*/) {
        if (captureOnlyLaunch) {
          QTimer::singleShot(0, &app, [&app]() {
            app.exit(static_cast<int>(StructuredExitCode::Success));
          });
          return;
        }
        if (mainWindow) {
          mainWindow->show();
          mainWindow->raise();
          mainWindow->requestActivate();
        }
      });

  QObject::connect(
      &screenRecorderEngine, &ScreenRecorderEngine::recordingFailed, &app,
      [mainWindow, captureOnlyLaunch, &app, &settingsManager,
       &desktopFeedback](const QString &errorMessage) {
        if (settingsManager.showNotification()) {
          desktopFeedback.showError(errorMessage);
        }
        qWarning().noquote() << "[recorder]" << errorMessage;
        if (captureOnlyLaunch) {
          QTimer::singleShot(0, &app, [&app]() {
            app.exit(static_cast<int>(StructuredExitCode::CaptureFailed));
          });
          return;
        }
        if (mainWindow) {
          mainWindow->show();
          mainWindow->raise();
          mainWindow->requestActivate();
        }
      });

  QObject::connect(&app, &QCoreApplication::aboutToQuit, &app,
                   [&sniperWindowObject, &hudWindowObject]() {
                     if (sniperWindowObject) {
                       delete sniperWindowObject;
                     }
                     if (hudWindowObject) {
                       delete hudWindowObject;
                     }
                   });

  QObject::connect(
      &captureEngine, &CaptureEngine::captureError, &app,
      [&settingsManager, &desktopFeedback](const QString &message) {
        if (settingsManager.showNotification()) {
          desktopFeedback.showError(message);
        }
        qWarning().noquote() << "[capture]" << message;
      });

  // Connect D-Bus signals to Main Window tabs
  QObject::connect(&dbusService, &DBusService::openLibraryRequested, &app,
                   [mainWindow, rootObject]() {
                     if (mainWindow) {
                       mainWindow->show();
                       mainWindow->raise();
                       mainWindow->requestActivate();
                     }
                     if (rootObject) {
                       rootObject->setProperty("currentTab", 1); // Library tab
                     }
                   });

  QObject::connect(&dbusService, &DBusService::openSettingsRequested, &app,
                   [mainWindow, rootObject]() {
                     if (mainWindow) {
                       mainWindow->show();
                       mainWindow->raise();
                       mainWindow->requestActivate();
                     }
                     if (rootObject) {
                       rootObject->setProperty("currentTab", 2); // Settings tab
                     }
                   });

  const auto toggleRecording = [&screenRecorderEngine, &settingsManager]() {
    if (screenRecorderEngine.isRecording()) {
      screenRecorderEngine.stopRecording();
    } else {
      ScreenRecorderEngine::RecordingOptions opt;
      opt.recordMic = screenRecorderEngine.micEnabled();
      opt.recordSystemAudio = screenRecorderEngine.systemAudioEnabled();
      opt.outputPath = settingsManager.saveDirectory() +
                       QStringLiteral("/recording_%1.mp4")
                           .arg(QDateTime::currentDateTime().toString(
                               QStringLiteral("yyyyMMdd_HHmmss")));
      screenRecorderEngine.startRecording(opt);
    }
  };

  QObject::connect(&dbusService, &DBusService::toggleRecordingRequested, &app,
                   toggleRecording);

  QObject::connect(&dbusService, &DBusService::startColorPickerRequested, &app,
                   [&captureEngine, &colorPickerOnly]() {
                     if (captureEngine.isCapturing()) {
                       captureEngine.cancelCapture();
                     }
                     colorPickerOnly = true;
                     captureEngine.requestRegionCapture(0);
                   });

  QObject::connect(&dbusService, &DBusService::quitRequested, &app,
                   &QGuiApplication::quit);

  // Connect System Tray signals
  QObject::connect(&systemTrayManager,
                   &SystemTrayManager::toggleMainWindowRequested, &app,
                   [mainWindow]() {
                     if (!mainWindow) {
                       return;
                     }
                     if (mainWindow->isVisible()) {
                       mainWindow->hide();
                     } else {
                       mainWindow->show();
                       mainWindow->raise();
                       mainWindow->requestActivate();
                     }
                   });
  QObject::connect(
      &systemTrayManager, &SystemTrayManager::captureRegionRequested,
      &captureEngine,
      [&captureEngine]() { captureEngine.requestRegionCapture(0); });
  QObject::connect(
      &systemTrayManager, &SystemTrayManager::captureFullscreenRequested,
      &captureEngine,
      [&captureEngine]() { captureEngine.requestFullscreenCapture(0); });
  QObject::connect(
      &systemTrayManager, &SystemTrayManager::captureWindowRequested,
      &captureEngine,
      [&captureEngine]() { captureEngine.requestWindowCapture(0); });
  QObject::connect(&systemTrayManager, &SystemTrayManager::openLibraryRequested,
                   &app, [mainWindow, rootObject]() {
                     if (mainWindow) {
                       mainWindow->show();
                       mainWindow->raise();
                       mainWindow->requestActivate();
                     }
                     if (rootObject) {
                       rootObject->setProperty("currentTab", 1);
                     }
                   });
  QObject::connect(&systemTrayManager,
                   &SystemTrayManager::openSettingsRequested, &app,
                   [mainWindow, rootObject]() {
                     if (mainWindow) {
                       mainWindow->show();
                       mainWindow->raise();
                       mainWindow->requestActivate();
                     }
                     if (rootObject) {
                       rootObject->setProperty("currentTab", 2);
                     }
                   });
  QObject::connect(&systemTrayManager, &SystemTrayManager::quitRequested, &app,
                   &QGuiApplication::quit);

  // Handle immediate CLI trigger if requested on launch
  if (parser.isSet(lastRegionOption)) {
    if (mainWindow) {
      mainWindow->hide();
    }
    QTimer::singleShot(100, [&captureEngine, delaySec, captureAction]() {
      captureEngine.requestLastRegionCaptureWithAction(delaySec, captureAction);
    });
  } else if (parser.isSet(fullscreenOption)) {
    if (mainWindow) {
      mainWindow->hide();
    }
    QTimer::singleShot(100, [&captureEngine, delaySec, captureAction]() {
      captureEngine.requestFullscreenCaptureWithAction(delaySec, captureAction);
    });
  } else if (parser.isSet(windowOption)) {
    if (mainWindow) {
      mainWindow->hide();
    }
    QTimer::singleShot(100, [&captureEngine, delaySec, captureAction]() {
      captureEngine.requestWindowCaptureWithAction(delaySec, captureAction);
    });
  } else if (parser.isSet(colorPickerOption)) {
    colorPickerOnly = true;
    if (mainWindow) {
      mainWindow->hide();
    }
    QTimer::singleShot(100, [&captureEngine, delaySec]() {
      captureEngine.requestRegionCapture(delaySec);
    });
  } else if (parser.isSet(regionOption) || parser.isSet(delayOption)) {
    if (mainWindow) {
      mainWindow->hide();
    }
    QTimer::singleShot(100, [&captureEngine, delaySec, captureAction]() {
      captureEngine.requestRegionCaptureWithAction(delaySec, captureAction);
    });
  } else if (parser.isSet(recordOption)) {
    QTimer::singleShot(100, &screenRecorderEngine, toggleRecording);
  } else if (parser.isSet(libraryOption)) {
    if (rootObject) {
      rootObject->setProperty("currentTab", 1);
    }
  } else if (parser.isSet(settingsOption)) {
    if (rootObject) {
      rootObject->setProperty("currentTab", 2);
    }
  }

  if (parser.isSet(renderOption)) {
    const QString renderPath = parser.value(renderOption);
    QTimer::singleShot(2000, [mainWindow, &app, renderPath]() {
      if (!mainWindow) {
        app.exit(static_cast<int>(StructuredExitCode::GeneralError));
        return;
      }
      const QImage image = mainWindow->grabWindow();
      const bool saved = image.save(renderPath);
      app.exit(saved ? static_cast<int>(StructuredExitCode::Success)
                     : static_cast<int>(StructuredExitCode::IoError));
    });
    return app.exec();
  }

  return app.exec();
}
