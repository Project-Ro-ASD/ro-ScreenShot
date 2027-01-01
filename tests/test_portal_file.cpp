#include "core/platform/XdgPortalProvider.hpp"
#include <QDBusConnection>
#include <QDBusContext>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QFile>
#include <QImage>
#include <QMutex>
#include <QMutexLocker>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>
#include <QTimer>
#include <QUrl>

using namespace ro_screenshot;

// Minimal org.freedesktop.portal.Screenshot. It lives in its own thread because
// the provider makes blocking calls to it.
class FakePortal : public QObject, protected QDBusContext {
  Q_OBJECT
  Q_CLASSINFO("D-Bus Interface", "org.freedesktop.portal.Screenshot")
  Q_PROPERTY(uint version READ version CONSTANT)

public:
  uint version() const { return 2; }

  void setResponse(const QString &path, const QByteArray &contents) {
    QMutexLocker locker(&m_mutex);
    m_path = path;
    m_contents = contents;
  }

public slots:
  QDBusObjectPath Screenshot(const QString & /*parentWindow*/,
                             const QVariantMap &options) {
    QString localPath;
    QByteArray localContents;
    {
      QMutexLocker locker(&m_mutex);
      localPath = m_path;
      localContents = m_contents;
    }
    if (!localContents.isEmpty()) {
      QFile file(localPath);
      if (file.open(QIODevice::WriteOnly)) {
        file.write(localContents);
      }
    }
    QString sender = message().service().mid(1);
    sender.replace(QLatin1Char('.'), QLatin1Char('_'));
    const QString request =
        QStringLiteral("/org/freedesktop/portal/desktop/request/%1/%2")
            .arg(sender,
                 options.value(QStringLiteral("handle_token")).toString());
    const QDBusConnection bus = connection();
    const QString uri = QUrl::fromLocalFile(localPath).toString();
    QTimer::singleShot(20, this, [bus, request, uri]() {
      QDBusMessage response = QDBusMessage::createSignal(
          request, QStringLiteral("org.freedesktop.portal.Request"),
          QStringLiteral("Response"));
      response << 0U << QVariantMap{{QStringLiteral("uri"), uri}};
      bus.send(response);
    });
    return QDBusObjectPath(request);
  }

private:
  mutable QMutex m_mutex;
  QString m_path;
  QByteArray m_contents; // Written on request; empty leaves the file untouched.
};

class TestPortalFile : public QObject {
  Q_OBJECT

private slots:
  void initTestCase() {
    if (!QDBusConnection::sessionBus().isConnected()) {
      QSKIP("No session bus");
    }
    QVERIFY(m_dir.isValid());
    QDBusConnection bus = QDBusConnection::connectToBus(
        QDBusConnection::SessionBus, QStringLiteral("fake-portal"));
    m_busConnected = true;
    if (!bus.registerService(
            QStringLiteral("org.freedesktop.portal.Desktop"))) {
      QSKIP("A real desktop portal owns the bus name");
    }
    m_serviceRegistered = true;
    m_portal.moveToThread(&m_thread);
    m_thread.start();
    QVERIFY(bus.registerObject(
        QStringLiteral("/org/freedesktop/portal/desktop"), &m_portal,
        QDBusConnection::ExportAllSlots |
            QDBusConnection::ExportAllProperties));
    m_objectRegistered = true;

    const QString samplePath = m_dir.filePath(QStringLiteral("sample.png"));
    QImage image(16, 8, QImage::Format_RGB32);
    image.fill(Qt::red);
    QVERIFY(image.save(samplePath));
    QFile sample(samplePath);
    QVERIFY(sample.open(QIODevice::ReadOnly));
    m_png = sample.readAll();
  }

  void cleanupTestCase() {
    if (m_busConnected) {
      {
        QDBusConnection bus(QStringLiteral("fake-portal"));
        if (m_objectRegistered) {
          bus.unregisterObject(
              QStringLiteral("/org/freedesktop/portal/desktop"));
          m_objectRegistered = false;
        }
        if (m_serviceRegistered) {
          bus.unregisterService(
              QStringLiteral("org.freedesktop.portal.Desktop"));
          m_serviceRegistered = false;
        }
      }
      QDBusConnection::disconnectFromBus(QStringLiteral("fake-portal"));
      m_busConnected = false;
    }
    if (m_thread.isRunning()) {
      m_thread.quit();
      m_thread.wait();
    }
  }

  void removesPortalFileAfterReading() {
    const QString portalPath = m_dir.filePath(QStringLiteral("portal.png"));
    m_portal.setResponse(portalPath, m_png);
    XdgPortalProvider provider;
    QSignalSpy readySpy(&provider, &IScreenshotProvider::captureReady);

    provider.capture(CaptureMode::Fullscreen);

    QTRY_COMPARE(readySpy.count(), 1);
    QCOMPARE(readySpy.first().first().value<QImage>().size(), QSize(16, 8));
    QVERIFY(!QFile::exists(portalPath));
    // Nothing else in the folder is touched.
    QVERIFY(QFile::exists(m_dir.filePath(QStringLiteral("sample.png"))));
  }

  void keepsUnreadablePortalFile() {
    const QString brokenPath = m_dir.filePath(QStringLiteral("broken.png"));
    m_portal.setResponse(brokenPath, QByteArrayLiteral("not an image"));
    XdgPortalProvider provider;
    QSignalSpy failedSpy(&provider, &IScreenshotProvider::captureFailed);

    provider.capture(CaptureMode::Fullscreen);

    QTRY_COMPARE(failedSpy.count(), 1);
    QVERIFY(QFile::exists(brokenPath));
  }

  void keepsFileOlderThanTheRequest() {
    const QString oldPath = m_dir.filePath(QStringLiteral("old.png"));
    m_portal.setResponse(oldPath, {});
    QFile old(oldPath);
    QVERIFY(old.open(QIODevice::ReadWrite));
    QCOMPARE(old.write(m_png), m_png.size());
    QVERIFY(old.flush());
    QVERIFY(old.setFileTime(QDateTime::currentDateTimeUtc().addSecs(-3600),
                            QFileDevice::FileModificationTime));
    old.close();
    XdgPortalProvider provider;
    QSignalSpy readySpy(&provider, &IScreenshotProvider::captureReady);

    provider.capture(CaptureMode::Fullscreen);

    QTRY_COMPARE(readySpy.count(), 1);
    QVERIFY(QFile::exists(oldPath));
  }

private:
  QTemporaryDir m_dir;
  QByteArray m_png;
  QThread m_thread;
  FakePortal m_portal;
  bool m_busConnected{false};
  bool m_serviceRegistered{false};
  bool m_objectRegistered{false};
};

QTEST_MAIN(TestPortalFile)
#include "test_portal_file.moc"
