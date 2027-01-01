#include "XdgPortalProvider.hpp"
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusError>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusPendingReply>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QUrl>
#include <QUuid>

namespace ro_screenshot {

namespace {
constexpr auto portalService = "org.freedesktop.portal.Desktop";
constexpr auto portalPath = "/org/freedesktop/portal/desktop";
constexpr auto portalInterface = "org.freedesktop.portal.Screenshot";
constexpr auto requestInterface = "org.freedesktop.portal.Request";
} // namespace

XdgPortalProvider::XdgPortalProvider(QObject *parent)
    : IScreenshotProvider(parent), m_timeoutTimer(new QTimer(this)) {
  m_timeoutTimer->setSingleShot(true);
  connect(m_timeoutTimer, &QTimer::timeout, this,
          &XdgPortalProvider::handleTimeout);
}

XdgPortalProvider::~XdgPortalProvider() { stopCapture(false); }

bool XdgPortalProvider::isAvailable() const {
  const QDBusConnection bus = QDBusConnection::sessionBus();
  if (!bus.isConnected() || !bus.interface()) {
    return false;
  }

  const QDBusReply<bool> registered =
      bus.interface()->isServiceRegistered(QString::fromLatin1(portalService));
  if (registered.isValid() && registered.value()) {
    return true;
  }

  // The portal is typically D-Bus-activated on first use, so also accept an
  // installed activation file without trying to start it just to probe.
  const QString serviceFile =
      QStringLiteral("dbus-1/services/org.freedesktop.portal.Desktop.service");
  QStringList dataDirs;
  const QString dataHome = qEnvironmentVariable("XDG_DATA_HOME");
  dataDirs << (dataHome.isEmpty()
                   ? QDir::homePath() + QStringLiteral("/.local/share")
                   : dataHome);
  const QString systemDataDirs = qEnvironmentVariable("XDG_DATA_DIRS");
  if (systemDataDirs.isEmpty()) {
    dataDirs << QStringLiteral("/usr/local/share")
             << QStringLiteral("/usr/share");
  } else {
    dataDirs << systemDataDirs.split(QLatin1Char(':'), Qt::SkipEmptyParts);
  }
  for (const QString &dir : dataDirs) {
    if (QFileInfo::exists(QDir(dir).filePath(serviceFile))) {
      return true;
    }
  }
  return false;
}

void XdgPortalProvider::setParentWindowHandle(const QString &handle) {
  m_parentWindowHandle = handle;
}

QString XdgPortalProvider::parentWindowHandle() const {
  return m_parentWindowHandle;
}

void XdgPortalProvider::setTimeoutDurationMs(int ms) {
  m_timeoutDurationMs = ms;
}

void XdgPortalProvider::capture(CaptureMode mode,
                                const QVariantMap &userOptions) {
  if (m_isCapturing) {
    stopCapture(false);
  }

  const QDBusConnection bus = QDBusConnection::sessionBus();
  if (!bus.isConnected()) {
    emit captureFailed(
        tr("XDG Desktop Portal ekran görüntüsü servisi mevcut değil."),
        CaptureErrorCode::PortalUnavailable);
    return;
  }

  m_isCapturing = true;
  m_currentMode = mode;
  m_captureStartedAt = QDateTime::currentDateTimeUtc();
  emit captureStarted(mode);

  const QString token = QStringLiteral("ro_screenshot_%1")
                            .arg(QUuid::createUuid().toString(QUuid::Id128));
  m_pendingPortalRequestPath = expectedPortalRequestPath(token);
  if (!connectPortalResponse(m_pendingPortalRequestPath)) {
    m_isCapturing = false;
    emit captureFailed(tr("Portal istek yanıt sinyaline bağlanılamadı."),
                       CaptureErrorCode::PortalUnavailable);
    return;
  }

  if (m_timeoutDurationMs > 0) {
    m_timeoutTimer->start(m_timeoutDurationMs);
  }

  const int callTimeout = m_timeoutDurationMs > 0 ? m_timeoutDurationMs : -1;
  QDBusMessage propertiesMessage = QDBusMessage::createMethodCall(
      QString::fromLatin1(portalService), QString::fromLatin1(portalPath),
      QStringLiteral("org.freedesktop.DBus.Properties"),
      QStringLiteral("GetAll"));
  propertiesMessage << QString::fromLatin1(portalInterface);

  auto *propertiesWatcher = new QDBusPendingCallWatcher(
      bus.asyncCall(propertiesMessage, callTimeout), this);
  m_propertiesWatcher = propertiesWatcher;
  connect(
      propertiesWatcher, &QDBusPendingCallWatcher::finished, this,
      [this, token, mode, userOptions,
       callTimeout](QDBusPendingCallWatcher *watcher) {
        if (watcher != m_propertiesWatcher) {
          watcher->deleteLater();
          return;
        }
        m_propertiesWatcher = nullptr;
        QDBusPendingReply<QVariantMap> reply = *watcher;
        watcher->deleteLater();
        if (!m_isCapturing) {
          return;
        }

        if (reply.isError()) {
          disconnectPortalResponse();
          m_timeoutTimer->stop();
          m_isCapturing = false;
          emit captureFailed(tr("Portal isteği başarısız oldu: %1")
                                 .arg(reply.error().message()),
                             CaptureErrorCode::PortalUnavailable);
          return;
        }

        const QVariantMap properties = reply.value();
        const uint version =
            properties.value(QStringLiteral("version")).toUInt();
        const uint availableTargets =
            properties.value(QStringLiteral("AvailableTargets")).toUInt();

        QVariantMap options = userOptions;
        options.insert(QStringLiteral("handle_token"), token);
        if (version >= 3U && availableTargets != 0U) {
          constexpr uint screenTarget = 1U;
          constexpr uint windowTarget = 2U;
          constexpr uint activeWindowTarget = 8U;
          uint target = screenTarget;
          if (mode == CaptureMode::Window) {
            target = (availableTargets & activeWindowTarget) != 0U
                         ? activeWindowTarget
                         : windowTarget;
          }
          if ((availableTargets & target) != 0U) {
            options.insert(QStringLiteral("target"), target);
            options.insert(QStringLiteral("interactive"), false);
          } else {
            options.insert(QStringLiteral("interactive"),
                           mode == CaptureMode::Window);
          }
        } else {
          options.insert(QStringLiteral("interactive"),
                         mode == CaptureMode::Window);
        }

        QDBusMessage screenshotMessage = QDBusMessage::createMethodCall(
            QString::fromLatin1(portalService), QString::fromLatin1(portalPath),
            QString::fromLatin1(portalInterface), QStringLiteral("Screenshot"));
        screenshotMessage << m_parentWindowHandle << options;
        m_requestDispatched = true;

        m_activeWatcher =
            new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(
                                            screenshotMessage, callTimeout),
                                        this);
        connect(m_activeWatcher, &QDBusPendingCallWatcher::finished, this,
                [this](QDBusPendingCallWatcher *activeWatcher) {
                  if (activeWatcher != m_activeWatcher) {
                    activeWatcher->deleteLater();
                    return;
                  }
                  QDBusPendingReply<QDBusObjectPath> reply = *activeWatcher;
                  cleanupPendingCall();

                  if (reply.isError()) {
                    disconnectPortalResponse();
                    m_timeoutTimer->stop();
                    m_isCapturing = false;
                    const QDBusError error = reply.error();
                    const bool permissionDenied =
                        error.type() == QDBusError::AccessDenied ||
                        error.name().contains(QStringLiteral("AccessDenied"),
                                              Qt::CaseInsensitive) ||
                        error.name().contains(QStringLiteral("NotAllowed"),
                                              Qt::CaseInsensitive);
                    emit captureFailed(
                        permissionDenied
                            ? tr("Ekran yakalama izni reddedildi: %1")
                                  .arg(error.message())
                            : tr("Portal isteği başarısız oldu: %1")
                                  .arg(error.message()),
                        permissionDenied ? CaptureErrorCode::PermissionDenied
                                         : CaptureErrorCode::PortalUnavailable);
                    return;
                  }

                  // Race guard: If fast portal already completed and emitted
                  // Response, m_isCapturing is already false.
                  if (!m_isCapturing) {
                    return;
                  }

                  const QString returnedPath = reply.value().path();
                  if (!returnedPath.isEmpty() &&
                      returnedPath != m_pendingPortalRequestPath) {
                    disconnectPortalResponse();
                    m_pendingPortalRequestPath = returnedPath;
                    if (!connectPortalResponse(m_pendingPortalRequestPath)) {
                      m_timeoutTimer->stop();
                      m_isCapturing = false;
                      emit captureFailed(
                          tr("Güncellenmiş portal istek yoluna bağlanılamadı."),
                          CaptureErrorCode::PortalUnavailable);
                    }
                  }
                });
      });
}
void XdgPortalProvider::cancel() { stopCapture(true); }

void XdgPortalProvider::stopCapture(bool emitCancelled) {
  if (!m_isCapturing) {
    return;
  }

  m_timeoutTimer->stop();
  const QString requestPath =
      m_requestDispatched ? m_pendingPortalRequestPath : QString();
  cleanupPendingCall();

  if (!requestPath.isEmpty()) {
    // Send Close request to portal if supported
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QString::fromLatin1(portalService), requestPath,
        QString::fromLatin1(requestInterface), QStringLiteral("Close"));
    QDBusConnection::sessionBus().send(msg);
  }

  disconnectPortalResponse();
  m_isCapturing = false;
  if (emitCancelled) {
    emit captureCancelled();
  }
}

void XdgPortalProvider::handleTimeout() {
  if (!m_isCapturing) {
    return;
  }
  const QString requestPath =
      m_requestDispatched ? m_pendingPortalRequestPath : QString();
  if (!requestPath.isEmpty()) {
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QString::fromLatin1(portalService), requestPath,
        QString::fromLatin1(requestInterface), QStringLiteral("Close"));
    QDBusConnection::sessionBus().send(msg);
  }
  disconnectPortalResponse();
  cleanupPendingCall();
  m_isCapturing = false;
  emit captureFailed(tr("Portal ekran yakalama isteği zaman aşımına uğradı."),
                     CaptureErrorCode::Timeout);
}

void XdgPortalProvider::cleanupPendingCall() {
  if (m_activeWatcher) {
    m_activeWatcher->disconnect(this);
    m_activeWatcher->deleteLater();
    m_activeWatcher = nullptr;
  }
  if (m_propertiesWatcher) {
    m_propertiesWatcher->disconnect(this);
    m_propertiesWatcher->deleteLater();
    m_propertiesWatcher = nullptr;
  }
  m_requestDispatched = false;
}

QString
XdgPortalProvider::expectedPortalRequestPath(const QString &token) const {
  QString sender = QDBusConnection::sessionBus().baseService();
  if (sender.isEmpty()) {
    return {};
  }
  sender.remove(QLatin1Char(':'));
  sender.replace(QLatin1Char('.'), QLatin1Char('_'));
  return QStringLiteral("/org/freedesktop/portal/desktop/request/%1/%2")
      .arg(sender, token);
}

bool XdgPortalProvider::connectPortalResponse(const QString &path) {
  return !path.isEmpty() &&
         QDBusConnection::sessionBus().connect(
             QString::fromLatin1(portalService), path,
             QString::fromLatin1(requestInterface), QStringLiteral("Response"),
             this, SLOT(handlePortalResponse(uint, QVariantMap)));
}

void XdgPortalProvider::disconnectPortalResponse() {
  if (m_pendingPortalRequestPath.isEmpty()) {
    return;
  }
  QDBusConnection::sessionBus().disconnect(
      QString::fromLatin1(portalService), m_pendingPortalRequestPath,
      QString::fromLatin1(requestInterface), QStringLiteral("Response"), this,
      SLOT(handlePortalResponse(uint, QVariantMap)));
  m_pendingPortalRequestPath.clear();
}

void XdgPortalProvider::handlePortalResponse(uint response,
                                             const QVariantMap &results) {
  if (!m_isCapturing) {
    return;
  }

  m_timeoutTimer->stop();
  disconnectPortalResponse();
  cleanupPendingCall();
  m_isCapturing = false;

  if (response != 0U) {
    if (response == 1U) {
      emit captureCancelled();
    } else {
      emit captureFailed(
          tr("Portal isteği reddetti veya bir hata oluştu (Kod: %1).")
              .arg(response),
          CaptureErrorCode::PortalRejected);
    }
    return;
  }

  const QString uri = results.value(QStringLiteral("uri")).toString();
  const QString localPath = QUrl(uri).toLocalFile();
  const QFileInfo localInfo(localPath);
  if (localPath.isEmpty() || !localInfo.exists() || !localInfo.isFile() ||
      localInfo.isSymLink()) {
    emit captureFailed(
        tr("Portal tarafından dönülen görsel dosyası bulunamadı."),
        CaptureErrorCode::InvalidImage);
    return;
  }

  const QImage image(localPath);
  if (image.isNull()) {
    emit captureFailed(
        tr("Portal tarafından geçersiz görsel verisi döndürüldü."),
        CaptureErrorCode::InvalidImage);
    return;
  }

  // The image is in memory now and CaptureEngine saves its own copy.
  removePortalFile(localPath);

  emit captureReady(image, image.rect());
}

void XdgPortalProvider::removePortalFile(const QString &path) const {
  // Only delete the file the portal wrote for this request, never a file that
  // was already there. The margin covers coarse file system timestamps.
  constexpr qint64 timestampMarginSecs = 2;
  const QFileInfo info(path);
  if (!info.isFile() || info.isSymLink() || !m_captureStartedAt.isValid() ||
      info.lastModified() < m_captureStartedAt.addSecs(-timestampMarginSecs)) {
    return;
  }
  if (!QFile::remove(path)) {
    qWarning().noquote() << "[portal] could not remove temporary file" << path;
  }
}

} // namespace ro_screenshot
