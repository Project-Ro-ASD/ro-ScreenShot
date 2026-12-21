#include "core/platform/XdgPortalProvider.hpp"
#include <QDBusConnection>
#include <QDBusContext>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QFile>
#include <QImage>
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

  QString path;
  QByteArray contents; // Written on request; empty leaves the file untouched.

public slots:
  QDBusObjectPath Screenshot(const QString & /*parentWindow*/,
                             const QVariantMap &options) {
    if (!contents.isEmpty()) {
      QFile file(path);
      if (file.open(QIODevice::WriteOnly)) {
        file.write(contents);
      }
    }
    QString sender = message().service().mid(1);
    sender.replace(QLatin1Char('.'), QLatin1Char('_'));
    const QString request =
        QStringLiteral("/org/freedesktop/portal/desktop/request/%1/%2")
            .arg(sender,
                 options.value(QStringLiteral("handle_token")).toString());
    const QDBusConnection bus = connection();
    const QString uri = QUrl::fromLocalFile(path).toString();
    QTimer::singleShot(20, this, [bus, request, uri]() {
      QDBusMessage response = QDBusMessage::createSignal(
          request, QStringLiteral("org.freedesktop.portal.Request"),
          QStringLiteral("Response"));
      response << 0U << QVariantMap{{QStringLiteral("uri"), uri}};
      bus.send(response);
    });
    return QDBusObjectPath(request);
  }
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
    if (!bus.registerService(
            QStringLiteral("org.freedesktop.portal.Desktop"))) {
      QSKIP("A real desktop portal owns the bus name");
    }
    m_portal.moveToThread(&m_thread);
    m_thread.start();
    QVERIFY(bus.registerObject(
        QStringLiteral("/org/freedesktop/portal/desktop"), &m_portal,
        QDBusConnection::ExportAllSlots |
            QDBusConnection::ExportAllProperties));

    const QString samplePath = m_dir.filePath(QStringLiteral("sample.png"));
    QImage image(16, 8, QImage::Format_RGB32);
    image.fill(Qt::red);
    QVERIFY(image.save(samplePath));
    QFile sample(samplePath);
    QVERIFY(sample.open(QIODevice::ReadOnly));
    m_png = sample.readAll();
  }

  void cleanupTestCase() {
    m_thread.quit();
    m_thread.wait();
  }

  void removesPortalFileAfterReading() {
    m_portal.path = m_dir.filePath(QStringLiteral("portal.png"));
    m_portal.contents = m_png;
    XdgPortalProvider provider;
    QSignalSpy readySpy(&provider, &IScreenshotProvider::captureReady);

    provider.capture(CaptureMode::Fullscreen);

    QTRY_COMPARE(readySpy.count(), 1);
    QCOMPARE(readySpy.first().first().value<QImage>().size(), QSize(16, 8));
    QVERIFY(!QFile::exists(m_portal.path));
    // Nothing else in the folder is touched.
    QVERIFY(QFile::exists(m_dir.filePath(QStringLiteral("sample.png"))));
  }

  void keepsUnreadablePortalFile() {
    m_portal.path = m_dir.filePath(QStringLiteral("broken.png"));
    m_portal.contents = QByteArrayLiteral("not an image");
    XdgPortalProvider provider;
    QSignalSpy failedSpy(&provider, &IScreenshotProvider::captureFailed);

    provider.capture(CaptureMode::Fullscreen);

    QTRY_COMPARE(failedSpy.count(), 1);
    QVERIFY(QFile::exists(m_portal.path));
  }

  void keepsFileOlderThanTheRequest() {
    m_portal.path = m_dir.filePath(QStringLiteral("old.png"));
    m_portal.contents.clear();
    QFile old(m_portal.path);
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
    QVERIFY(QFile::exists(m_portal.path));
  }

private:
  QTemporaryDir m_dir;
  QByteArray m_png;
  QThread m_thread;
  FakePortal m_portal;
};

QTEST_MAIN(TestPortalFile)
#include "test_portal_file.moc"
