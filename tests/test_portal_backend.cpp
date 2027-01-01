#include "core/Types.hpp"
#include "core/platform/WlrScreencopyProvider.hpp"
#include "core/platform/XdgPortalProvider.hpp"
#include <QDBusConnection>
#include <QSignalSpy>
#include <QTest>

using namespace ro_screenshot;

class TestPortalBackend : public QObject {
  Q_OBJECT

private slots:
  void testPortalProviderProperties() {
    XdgPortalProvider portal;
    QCOMPARE(portal.name(), QStringLiteral("XdgPortal"));
    QVERIFY(portal.parentWindowHandle().isEmpty());

    portal.setParentWindowHandle(QStringLiteral("wayland:test-handle-123"));
    QCOMPARE(portal.parentWindowHandle(),
             QStringLiteral("wayland:test-handle-123"));

    portal.setParentWindowHandle(QString());
    QVERIFY(portal.parentWindowHandle().isEmpty());

    if (!QDBusConnection::sessionBus().isConnected()) {
      QVERIFY(!portal.isAvailable());
    }
  }

  void testGrimUnsupportedProtocolIsRecoverable() {
    QCOMPARE(WlrScreencopyProvider::classifyGrimError(QStringLiteral(
                 "compositor doesn't support the screen capture protocol")),
             CaptureErrorCode::PortalUnavailable);
    QCOMPARE(WlrScreencopyProvider::classifyGrimError(
                 QStringLiteral("permission denied")),
             CaptureErrorCode::PermissionDenied);
    QCOMPARE(WlrScreencopyProvider::classifyGrimError(
                 QStringLiteral("unexpected failure")),
             CaptureErrorCode::Unknown);
  }

  void testPortalTimeoutHandling() {
    XdgPortalProvider portal;
    portal.setTimeoutDurationMs(100); // 100ms timeout

    QSignalSpy failedSpy(&portal, &IScreenshotProvider::captureFailed);
    portal.capture(CaptureMode::Region);

    // If portal DBus is not available, fails immediately with
    // PortalUnavailable. Otherwise timeout triggers after 100ms.
    if (failedSpy.isEmpty()) {
      QVERIFY(failedSpy.wait(1000));
    }

    QCOMPARE(failedSpy.count(), 1);
    const QList<QVariant> args = failedSpy.takeFirst();
    QVERIFY(!args.at(0).toString().isEmpty());
    const auto errorCode = args.at(1).value<CaptureErrorCode>();
    QVERIFY(errorCode == CaptureErrorCode::PortalUnavailable ||
            errorCode == CaptureErrorCode::Timeout ||
            errorCode == CaptureErrorCode::PermissionDenied);
  }

  void testPortalCancellation() {
    XdgPortalProvider portal;
    portal.setTimeoutDurationMs(500);

    QSignalSpy startedSpy(&portal, &IScreenshotProvider::captureStarted);
    QSignalSpy failedSpy(&portal, &IScreenshotProvider::captureFailed);
    QSignalSpy cancelSpy(&portal, &IScreenshotProvider::captureCancelled);

    // Cancelling while idle must be a no-op.
    portal.cancel();
    QCOMPARE(cancelSpy.count(), 0);
    QCOMPARE(failedSpy.count(), 0);

    portal.capture(CaptureMode::Fullscreen);
    if (startedSpy.count() == 1) {
      // Portal accepted the request; cancel must emit captureCancelled once.
      portal.cancel();
      QCOMPARE(cancelSpy.count(), 1);
      // Cancelling again after already stopped must be a no-op.
      portal.cancel();
      QCOMPARE(cancelSpy.count(), 1);
    } else {
      // No portal service on the bus: capture failed synchronously.
      QCOMPARE(failedSpy.count(), 1);
      QCOMPARE(failedSpy.first().at(1).value<CaptureErrorCode>(),
               CaptureErrorCode::PortalUnavailable);
      portal.cancel();
      QCOMPARE(cancelSpy.count(), 0);
    }
  }
};

QTEST_MAIN(TestPortalBackend)
#include "test_portal_backend.moc"
