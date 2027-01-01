#include "core/CaptureEngine.hpp"
#include "core/LibraryManager.hpp"
#include "core/SettingsManager.hpp"
#include <QDir>
#include <QGuiApplication>
#include <QScreen>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

using namespace ro_screenshot;

class TestCapture : public QObject {
  Q_OBJECT

  QTemporaryDir m_configDir;

private slots:
  void initTestCase() {
    QVERIFY(m_configDir.isValid());
    QStandardPaths::setTestModeEnabled(true);
    const QString configDir = m_configDir.filePath(QStringLiteral("config"));
    const QString dataDir = m_configDir.filePath(QStringLiteral("data"));
    const QString cacheDir = m_configDir.filePath(QStringLiteral("cache"));
    const QString shotsDir =
        m_configDir.filePath(QStringLiteral("screenshots"));
    QVERIFY(QDir().mkpath(configDir));
    QVERIFY(QDir().mkpath(dataDir));
    QVERIFY(QDir().mkpath(cacheDir));
    QVERIFY(QDir().mkpath(shotsDir));
    qputenv("XDG_CONFIG_HOME", configDir.toUtf8());
    qputenv("XDG_DATA_HOME", dataDir.toUtf8());
    qputenv("XDG_CACHE_HOME", cacheDir.toUtf8());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, configDir);
    QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope,
                       configDir);
    QSettings seeded(QStringLiteral("ro-asd"), QStringLiteral("ro-screenshot"));
    seeded.setValue(QStringLiteral("General/SaveDirectory"), shotsDir);
    seeded.sync();
  }

  void testEngineInitialization() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    SettingsManager settings;
    settings.setSaveDirectory(tempDir.path());
    settings.setAutoSaveToDisk(true);
    settings.setAutoCopyToClipboard(false);
    settings.setLastRegion({});

    LibraryManager library(&settings);
    CaptureEngine engine(&settings, &library);

    QCOMPARE(engine.isCapturing(), false);
    QVERIFY(!engine.frozenFramePath().isEmpty());
    QVERIFY(!engine.hasLastRegion());

    QScreen *screen = QGuiApplication::primaryScreen();
    QVERIFY(screen != nullptr);
    settings.setLastRegionGeometry(
        QRect(10, 10, 320, 180), engine.geometryManager()->totalVirtualSize());
    QVERIFY(engine.hasLastRegion());
  }

  void testSaveImageAsWritesValidImage() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    SettingsManager settings;
    LibraryManager library(&settings);
    CaptureEngine engine(&settings, &library);

    const QString sourcePath = tempDir.path() + "/source.png";
    QImage source(48, 32, QImage::Format_ARGB32_Premultiplied);
    source.fill(Qt::cyan);
    QVERIFY(source.save(sourcePath));

    const QString destinationPath = tempDir.path() + "/nested/export.webp";
    QVERIFY(engine.saveImageAs(sourcePath, destinationPath));

    const QImage exported(destinationPath);
    QVERIFY(!exported.isNull());
    QCOMPARE(exported.size(), source.size());
  }

  void testRegionPreviewUsesFreshFrameForEachSession() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    SettingsManager settings;
    settings.setSaveDirectory(tempDir.path());
    LibraryManager library(&settings);
    CaptureEngine engine(&settings, &library);
    QSignalSpy overlaySpy(&engine, &CaptureEngine::openSniperOverlay);

    QImage firstFrame(24, 16, QImage::Format_ARGB32_Premultiplied);
    firstFrame.fill(Qt::red);
    QVERIFY(QMetaObject::invokeMethod(
        &engine, "handleProviderCaptureReady", Qt::DirectConnection,
        Q_ARG(QImage, firstFrame), Q_ARG(QRect, QRect())));
    QCOMPARE(overlaySpy.count(), 1);
    const QString firstPath = engine.frozenFramePath();
    QCOMPARE(QImage(firstPath).pixelColor(0, 0), QColor(Qt::red));

    QImage secondFrame(24, 16, QImage::Format_ARGB32_Premultiplied);
    secondFrame.fill(Qt::blue);
    QVERIFY(QMetaObject::invokeMethod(
        &engine, "handleProviderCaptureReady", Qt::DirectConnection,
        Q_ARG(QImage, secondFrame), Q_ARG(QRect, QRect())));
    QCOMPARE(overlaySpy.count(), 2);
    QVERIFY(engine.frozenFramePath() != firstPath);
    QCOMPARE(QImage(engine.frozenFramePath()).pixelColor(0, 0),
             QColor(Qt::blue));
  }

  void testTinyRegionSelectionCancelsAndClosesOverlay() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    SettingsManager settings;
    settings.setSaveDirectory(tempDir.path());
    settings.setAutoSaveToDisk(true);
    settings.setAutoCopyToClipboard(false);

    LibraryManager library(&settings);
    CaptureEngine engine(&settings, &library);

    QImage frame(64, 48, QImage::Format_ARGB32_Premultiplied);
    frame.fill(Qt::darkGreen);
    QVERIFY(QMetaObject::invokeMethod(
        &engine, "handleProviderCaptureReady", Qt::DirectConnection,
        Q_ARG(QImage, frame), Q_ARG(QRect, QRect())));

    QSignalSpy cancelledSpy(&engine, &CaptureEngine::captureCancelled);
    QSignalSpy closeSpy(&engine, &CaptureEngine::closeSniperOverlay);
    QSignalSpy successSpy(&engine, &CaptureEngine::captureSuccess);

    engine.processRegionSelected(10, 10, 2, 2);
    QCOMPARE(cancelledSpy.count(), 1);
    QCOMPARE(closeSpy.count(), 1);
    QCOMPARE(successSpy.count(), 0);
    QCOMPARE(engine.isCapturing(), false);

    // Width <= 2 or height <= 2 alone must also cancel
    engine.processRegionSelected(10, 10, 2, 24);
    QCOMPARE(cancelledSpy.count(), 2);
    QCOMPARE(closeSpy.count(), 2);
    QCOMPARE(successSpy.count(), 0);

    engine.processRegionSelected(10, 10, 24, 1);
    QCOMPARE(cancelledSpy.count(), 3);
    QCOMPARE(closeSpy.count(), 3);
    QCOMPARE(successSpy.count(), 0);

    QVERIFY(QDir(tempDir.path()).entryList(QDir::Files).isEmpty());
  }

  void testCaptureOverridesDoNotMutatePersistentSettings() {
    QTemporaryDir defaultDir;
    QTemporaryDir overrideDir;
    QVERIFY(defaultDir.isValid());
    QVERIFY(overrideDir.isValid());

    SettingsManager settings;
    settings.setSaveDirectory(defaultDir.path());
    settings.setFileNameTemplate(QStringLiteral("persisted_shot"));
    settings.setImageFormat(QStringLiteral("png"));
    settings.setJpegQuality(91);
    settings.setAutoSaveToDisk(true);
    settings.setAutoCopyToClipboard(false);
    settings.sync();

    LibraryManager library(&settings);
    CaptureEngine engine(&settings, &library);

    engine.setCaptureOverrides(overrideDir.path(),
                               QStringLiteral("cli_override"),
                               QStringLiteral("webp"), 72);
    QCOMPARE(engine.captureOverrides().saveDirectory, overrideDir.path());
    QCOMPARE(engine.captureOverrides().fileNameTemplate,
             QStringLiteral("cli_override"));
    QCOMPARE(engine.captureOverrides().imageFormat, QStringLiteral("webp"));
    QCOMPARE(engine.captureOverrides().jpegQuality, 72);

    QImage frame(40, 30, QImage::Format_ARGB32_Premultiplied);
    frame.fill(Qt::magenta);
    QVERIFY(QMetaObject::invokeMethod(
        &engine, "handleProviderCaptureReady", Qt::DirectConnection,
        Q_ARG(QImage, frame), Q_ARG(QRect, QRect())));

    QSignalSpy successSpy(&engine, &CaptureEngine::captureSuccess);
    engine.processRegionSelected(4, 4, 24, 18, QStringLiteral("save"));
    QCOMPARE(successSpy.count(), 1);

    const QString savedPath = engine.lastCapturedFilePath();
    QVERIFY2(savedPath.startsWith(overrideDir.path() + QLatin1Char('/')),
             qPrintable(savedPath));
    QCOMPARE(QFileInfo(savedPath).fileName(),
             QStringLiteral("cli_override.webp"));
    QVERIFY(QFileInfo::exists(savedPath));
    const QImage savedImg(savedPath);
    QVERIFY(!savedImg.isNull());
    QCOMPARE(savedImg.size(), QSize(24, 18));

    // Default save directory must stay untouched
    QVERIFY(QDir(defaultDir.path()).entryList(QDir::Files).isEmpty());

    // Persistent SettingsManager properties and backing store must be unchanged
    QCOMPARE(settings.saveDirectory(), defaultDir.path());
    QCOMPARE(settings.fileNameTemplate(), QStringLiteral("persisted_shot"));
    QCOMPARE(settings.imageFormat(), QStringLiteral("png"));
    QCOMPARE(settings.jpegQuality(), 91);

    SettingsManager reloaded;
    QCOMPARE(reloaded.saveDirectory(), defaultDir.path());
    QCOMPARE(reloaded.fileNameTemplate(), QStringLiteral("persisted_shot"));
    QCOMPARE(reloaded.imageFormat(), QStringLiteral("png"));
    QCOMPARE(reloaded.jpegQuality(), 91);

    engine.clearCaptureOverrides();
    QVERIFY(!engine.captureOverrides().hasAny());
  }

  void testColorAtFormatReturnsExpectedStrings() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    SettingsManager settings;
    settings.setSaveDirectory(tempDir.path());
    LibraryManager library(&settings);
    CaptureEngine engine(&settings, &library);

    // No cached frame yet
    QVERIFY(engine.colorAtFormat(0, 0, QStringLiteral("HEX")).isEmpty());

    QImage frame(16, 16, QImage::Format_ARGB32);
    frame.fill(Qt::black);
    frame.setPixelColor(2, 3, QColor(255, 0, 0));
    frame.setPixelColor(5, 6, QColor(0, 255, 255));
    frame.setPixelColor(8, 9, QColor(0, 128, 255));
    QVERIFY(QMetaObject::invokeMethod(
        &engine, "handleProviderCaptureReady", Qt::DirectConnection,
        Q_ARG(QImage, frame), Q_ARG(QRect, QRect())));

    QCOMPARE(engine.colorAt(2, 3), QStringLiteral("#FF0000"));
    QCOMPARE(engine.colorAtFormat(2, 3, QStringLiteral("HEX")),
             QStringLiteral("#FF0000"));
    QCOMPARE(engine.colorAtFormat(2, 3, QStringLiteral("hex")),
             QStringLiteral("#FF0000"));
    QCOMPARE(engine.colorAtFormat(2, 3, QStringLiteral("RGB")),
             QStringLiteral("rgb(255, 0, 0)"));
    QCOMPARE(engine.colorAtFormat(2, 3, QStringLiteral("HSL")),
             QStringLiteral("hsl(0, 100%, 50%)"));

    QCOMPARE(engine.colorAtFormat(5, 6, QStringLiteral("HEX")),
             QStringLiteral("#00FFFF"));
    QCOMPARE(engine.colorAtFormat(5, 6, QStringLiteral("RGB")),
             QStringLiteral("rgb(0, 255, 255)"));
    QCOMPARE(engine.colorAtFormat(5, 6, QStringLiteral("HSL")),
             QStringLiteral("hsl(180, 100%, 50%)"));

    QCOMPARE(engine.colorAtFormat(8, 9, QStringLiteral("HEX")),
             QStringLiteral("#0080FF"));
    QCOMPARE(engine.colorAtFormat(8, 9, QStringLiteral("RGB")),
             QStringLiteral("rgb(0, 128, 255)"));
    QCOMPARE(engine.colorAtFormat(8, 9, QStringLiteral("HSL")),
             QStringLiteral("hsl(209, 100%, 50%)"));

    // Out-of-bounds coordinates return empty string
    QVERIFY(engine.colorAtFormat(-1, 0, QStringLiteral("HEX")).isEmpty());
    QVERIFY(engine.colorAtFormat(16, 16, QStringLiteral("RGB")).isEmpty());
  }
};

QTEST_MAIN(TestCapture)
#include "test_capture.moc"
