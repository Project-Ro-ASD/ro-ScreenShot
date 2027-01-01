#include "core/CaptureEngine.hpp"
#include "core/DBusService.hpp"
#include "core/LibraryManager.hpp"
#include "core/SettingsManager.hpp"
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDir>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

using namespace ro_screenshot;

class TestCliDBus : public QObject {
  Q_OBJECT

  QTemporaryDir m_envDir;

private slots:
  void initTestCase() {
    QVERIFY(m_envDir.isValid());
    QStandardPaths::setTestModeEnabled(true);
    const QString configDir = m_envDir.filePath(QStringLiteral("config"));
    const QString dataDir = m_envDir.filePath(QStringLiteral("data"));
    const QString cacheDir = m_envDir.filePath(QStringLiteral("cache"));
    const QString shotsDir = m_envDir.filePath(QStringLiteral("screenshots"));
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

  void cleanup() {
    QDBusConnection::disconnectFromBus(QStringLiteral("test-client"));
  }

  void testDBusAdaptorAndService() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    SettingsManager settings;
    settings.setSaveDirectory(tempDir.path());
    LibraryManager library(&settings);
    CaptureEngine engine(&settings, &library);

    DBusService service(&engine);
    // Even if headless or dbus bus unavailable, service object should be safe
    QCOMPARE(service.isRegistered(), false);

    // Test DBus adaptor helper queries
    DBusAdaptor adaptor(&engine, &service);
    QCOMPARE(adaptor.IsCapturing(), false);
    QVERIFY(adaptor.GetLastCapturedFilePath().isEmpty());

    QSignalSpy libSpy(&adaptor, &DBusAdaptor::openLibraryRequested);
    adaptor.OpenLibrary();
    QCOMPARE(libSpy.count(), 1);

    QSignalSpy setSpy(&adaptor, &DBusAdaptor::openSettingsRequested);
    adaptor.OpenSettings();
    QCOMPARE(setSpy.count(), 1);
  }

  void testOpenAndQuitRequestsAreForwardedOnce_data() {
    QTest::addColumn<QString>("method");
    QTest::newRow("OpenLibrary") << QStringLiteral("OpenLibrary");
    QTest::newRow("OpenSettings") << QStringLiteral("OpenSettings");
    QTest::newRow("Quit") << QStringLiteral("Quit");
  }

  // Regression: relayed signals used to recurse until the stack overflowed.
  void testOpenAndQuitRequestsAreForwardedOnce() {
    QFETCH(QString, method);
    SettingsManager settings;
    LibraryManager library(&settings);
    CaptureEngine engine(&settings, &library);
    DBusService service(&engine);
    if (!QDBusConnection::sessionBus().isConnected()) {
      QSKIP("No session bus");
    }
    QVERIFY(service.registerService());

    QSignalSpy librarySpy(&service, &DBusService::openLibraryRequested);
    QSignalSpy settingsSpy(&service, &DBusService::openSettingsRequested);
    QSignalSpy quitSpy(&service, &DBusService::quitRequested);

    QDBusConnection client = QDBusConnection::connectToBus(
        QDBusConnection::SessionBus, QStringLiteral("test-client"));
    QVERIFY(client.send(QDBusMessage::createMethodCall(
        QStringLiteral("org.ro_asd.ScreenShot"),
        QStringLiteral("/org/ro_asd/ScreenShot"),
        QStringLiteral("org.ro_asd.ScreenShot"), method)));

    QTRY_COMPARE(librarySpy.count() + settingsSpy.count() + quitSpy.count(), 1);
    QCOMPARE(librarySpy.count(),
             method == QStringLiteral("OpenLibrary") ? 1 : 0);
    QCOMPARE(settingsSpy.count(),
             method == QStringLiteral("OpenSettings") ? 1 : 0);
    QCOMPARE(quitSpy.count(), method == QStringLiteral("Quit") ? 1 : 0);
    service.unregisterService();
  }

  void testCaptureSignalsReachDBus() {
    SettingsManager settings;
    LibraryManager library(&settings);
    CaptureEngine engine(&settings, &library);
    DBusService service(&engine);
    if (!QDBusConnection::sessionBus().isConnected()) {
      QSKIP("No session bus");
    }
    QVERIFY(service.registerService());

    QDBusConnection client = QDBusConnection::connectToBus(
        QDBusConnection::SessionBus, QStringLiteral("test-client"));
    for (const QString &name :
         {QStringLiteral("CaptureCompleted"), QStringLiteral("CaptureFailed"),
          QStringLiteral("CaptureCancelled")}) {
      QVERIFY(client.connect(QStringLiteral("org.ro_asd.ScreenShot"),
                             QStringLiteral("/org/ro_asd/ScreenShot"),
                             QStringLiteral("org.ro_asd.ScreenShot"), name,
                             this, SLOT(recordSignal(QDBusMessage))));
    }
    m_received.clear();

    emit engine.captureSuccess(QStringLiteral("/tmp/a.png"),
                               QStringLiteral("a.png"), true, false);
    emit engine.captureErrorCode(QStringLiteral("failed"),
                                 CaptureErrorCode::Timeout);
    emit engine.captureCancelled();

    QTRY_COMPARE(m_received.size(), 3);
    QCOMPARE(m_received.at(0).member(), QStringLiteral("CaptureCompleted"));
    QCOMPARE(m_received.at(0).arguments(),
             (QVariantList{QStringLiteral("/tmp/a.png"),
                           QStringLiteral("a.png"), true, false}));
    QCOMPARE(m_received.at(1).member(), QStringLiteral("CaptureFailed"));
    QCOMPARE(m_received.at(1).arguments(),
             (QVariantList{QStringLiteral("failed"),
                           static_cast<int>(CaptureErrorCode::Timeout)}));
    QCOMPARE(m_received.at(2).member(), QStringLiteral("CaptureCancelled"));
    service.unregisterService();
  }

  void testCaptureEngineColorExtraction() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    SettingsManager settings;
    settings.setSaveDirectory(tempDir.path());
    LibraryManager library(&settings);
    CaptureEngine engine(&settings, &library);

    // Initial with no desktop frame returns empty
    QVERIFY(engine.colorAt(10, 10).isEmpty());
    QVERIFY(engine.colorAtFormat(10, 10, "RGB").isEmpty());
    QVERIFY(engine.colorAtFormat(10, 10, "HSL").isEmpty());
    QVERIFY(!engine.copyColorAt(10, 10));
  }

public slots:
  void recordSignal(const QDBusMessage &message) { m_received << message; }

private:
  QList<QDBusMessage> m_received;
};

QTEST_MAIN(TestCliDBus)
#include "test_cli_dbus.moc"
