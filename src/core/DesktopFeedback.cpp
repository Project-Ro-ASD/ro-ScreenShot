#include "DesktopFeedback.hpp"

#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QProcess>
#include <QUrl>

namespace ro_screenshot {

namespace {
constexpr auto notificationsService = "org.freedesktop.Notifications";
constexpr auto notificationsPath = "/org/freedesktop/Notifications";
constexpr auto notificationsInterface = "org.freedesktop.Notifications";
constexpr auto desktopEntry = "org.ro_asd.ro_screenshot";
// freedesktop urgency: 0 düşük, 1 normal, 2 kritik.
constexpr uchar urgencyLow = 0;
constexpr uchar urgencyNormal = 1;
} // namespace

DesktopFeedback::DesktopFeedback(QObject *parent) : QObject(parent) {
  setupShutterSound();

  // Connect to Notification ActionInvoked signal
  QDBusConnection::sessionBus().connect(
      QString::fromLatin1(notificationsService),
      QString::fromLatin1(notificationsPath),
      QString::fromLatin1(notificationsInterface),
      QStringLiteral("ActionInvoked"), this,
      SLOT(handleNotificationAction(uint, QString)));
}

void DesktopFeedback::setupShutterSound() {
  // QSoundEffect in Qt 6 requires uncompressed PCM WAV files
  const QStringList candidatePaths = {
      QStringLiteral("/usr/share/sounds/freedesktop/stereo/camera-shutter.wav"),
      QStringLiteral(
          "/usr/share/sounds/gnome/default/alerts/camera-shutter.wav"),
      QStringLiteral("/usr/share/sounds/oxygen/stereo/camera-shutter.wav")};

  for (const QString &path : candidatePaths) {
    if (QFile::exists(path)) {
      m_shutterSound.setSource(QUrl::fromLocalFile(path));
      m_shutterSound.setVolume(0.45F);
      break;
    }
  }
}

bool DesktopFeedback::isDoNotDisturbActive() const {
  QDBusInterface notificationService(
      QString::fromLatin1(notificationsService),
      QString::fromLatin1(notificationsPath),
      QString::fromLatin1(notificationsInterface),
      QDBusConnection::sessionBus());
  if (notificationService.isValid()) {
    const QVariant inhibited = notificationService.property("Inhibited");
    if (inhibited.isValid() && inhibited.toBool()) {
      return true;
    }
  }
  return false;
}

void DesktopFeedback::showCaptureSuccess(const QString &filePath,
                                         const QString &fileName,
                                         bool savedToDisk,
                                         bool copiedToClipboard) {
  // Rahatsız Etme kipini bildirim sunucusu uygular; burada ayrıca denetlenmez.
  QStringList status;
  if (savedToDisk) {
    status << tr("Diske kaydedildi: %1").arg(fileName);
  }
  if (copiedToClipboard) {
    status << tr("Panoya kopyalandı");
  }

  // Bildirime tıklamak ("default") dosyayı açar; en fazla iki düğme.
  QStringList actions;
  if (savedToDisk && !filePath.isEmpty()) {
    actions << QStringLiteral("default") << tr("Görüntüle");
    actions << QStringLiteral("open_folder") << tr("Klasörü aç");
  }
  if (!copiedToClipboard && !filePath.isEmpty()) {
    actions << QStringLiteral("copy") << tr("Panoya kopyala");
  }

  notify(tr("Ekran görüntüsü alındı"), status.join(QStringLiteral(" • ")),
         actions, savedToDisk ? filePath : QString(), urgencyLow, -1);
}

void DesktopFeedback::showError(const QString &message,
                                CaptureErrorCode /*code*/) {
  // Hata, kullanıcı kapatana kadar ekranda kalır (zaman aşımı 0).
  notify(tr("Ekran görüntüsü alınamadı"), message, {}, {}, urgencyNormal, 0);
}

void DesktopFeedback::showProgress(int percent, const QString &statusText) {
  // Aynı bildirim güncellenir (replaces_id); her adımda yenisi açılmaz.
  notify(tr("İşleniyor (%1%)").arg(percent), statusText, {}, {}, urgencyLow,
         -1);
}

void DesktopFeedback::playShutter() {
  if (isDoNotDisturbActive()) {
    return;
  }
  if (m_shutterSound.source().isLocalFile() &&
      m_shutterSound.status() != QSoundEffect::Error) {
    m_shutterSound.play();
    return;
  }
  // Native freedesktop sound event fallback for modern Linux desktops
  QProcess::startDetached(
      QStringLiteral("canberra-gtk-play"),
      {QStringLiteral("-i"), QStringLiteral("screen-capture"),
       QStringLiteral("-d"), QStringLiteral("ro-ScreenShot")});
}

void DesktopFeedback::closeLastNotification() {
  if (m_lastNotificationId == 0) {
    return;
  }
  QDBusMessage message = QDBusMessage::createMethodCall(
      QString::fromLatin1(notificationsService),
      QString::fromLatin1(notificationsPath),
      QString::fromLatin1(notificationsInterface),
      QStringLiteral("CloseNotification"));
  message << m_lastNotificationId;
  QDBusConnection::sessionBus().asyncCall(message);
  // A closed id is not reused: the next notification gets a fresh one.
  m_lastNotificationId = 0;
}

void DesktopFeedback::notify(const QString &summary, const QString &body,
                             const QStringList &actions,
                             const QString &targetFilePath, uchar urgency,
                             int timeoutMs) {
  QDBusInterface notificationService(
      QString::fromLatin1(notificationsService),
      QString::fromLatin1(notificationsPath),
      QString::fromLatin1(notificationsInterface),
      QDBusConnection::sessionBus());
  if (!notificationService.isValid()) {
    return;
  }

  m_lastNotificationFilePath = targetFilePath;

  QVariantMap hints;
  hints.insert(QStringLiteral("desktop-entry"),
               QString::fromLatin1(desktopEntry));
  hints.insert(QStringLiteral("urgency"), QVariant::fromValue(urgency));
  if (!targetFilePath.isEmpty()) {
    // Plasma dosyanın küçük önizlemesini gösterir ve bildirimden
    // sürüklenebilir.
    hints.insert(QStringLiteral("x-kde-urls"),
                 QStringList{QUrl::fromLocalFile(targetFilePath).toString()});
  }

  // Önceki bildirim hâlâ açıksa onun yerine geçer; kapanmışsa sunucu yeni
  // kimlik verir.
  const QDBusPendingCall call = notificationService.asyncCall(
      QStringLiteral("Notify"), QGuiApplication::applicationDisplayName(),
      m_lastNotificationId, QString::fromLatin1(desktopEntry), summary, body,
      actions, hints, timeoutMs);
  auto *watcher = new QDBusPendingCallWatcher(call, this);
  connect(watcher, &QDBusPendingCallWatcher::finished, this,
          [this](QDBusPendingCallWatcher *w) {
            const QDBusPendingReply<uint> reply = *w;
            if (reply.isValid())
              m_lastNotificationId = reply.value();
            w->deleteLater();
          });
}

void DesktopFeedback::handleNotificationAction(uint id,
                                               const QString &actionKey) {
  // ActionInvoked tüm uygulamaların bildirimleri için yayınlanır; yalnız
  // bizimkine bak.
  if (id == 0 || id != m_lastNotificationId) {
    return;
  }
  emit notificationActionTriggered(actionKey, m_lastNotificationFilePath);

  if (actionKey == QStringLiteral("open_folder")) {
    if (!m_lastNotificationFilePath.isEmpty()) {
      const QFileInfo fi(m_lastNotificationFilePath);
      QDesktopServices::openUrl(QUrl::fromLocalFile(fi.absolutePath()));
    }
  } else if (actionKey == QStringLiteral("default") ||
             actionKey == QStringLiteral("open_file")) {
    if (!m_lastNotificationFilePath.isEmpty()) {
      QDesktopServices::openUrl(
          QUrl::fromLocalFile(m_lastNotificationFilePath));
    }
  } else if (actionKey == QStringLiteral("copy")) {
    emit copyImageRequested(m_lastNotificationFilePath);
  }
}

ColorSample DesktopFeedback::sampleColor(const QColor &color) {
  ColorSample sample;
  sample.hex = color.name(QColor::HexRgb).toUpper();
  sample.rgb = QStringLiteral("rgb(%1, %2, %3)")
                   .arg(color.red())
                   .arg(color.green())
                   .arg(color.blue());
  sample.hsl = QStringLiteral("hsl(%1, %2%, %3%)")
                   .arg(std::max(0, color.hslHue()))
                   .arg(static_cast<int>(color.hslSaturationF() * 100))
                   .arg(static_cast<int>(color.lightnessF() * 100));
  sample.red = color.red();
  sample.green = color.green();
  sample.blue = color.blue();
  sample.alpha = color.alpha();
  return sample;
}

QString DesktopFeedback::formatColor(const QColor &color, ColorFormat format) {
  switch (format) {
  case ColorFormat::Hex:
    return color.name(QColor::HexRgb).toUpper();
  case ColorFormat::Rgb:
    return QStringLiteral("rgb(%1, %2, %3)")
        .arg(color.red())
        .arg(color.green())
        .arg(color.blue());
  case ColorFormat::Hsl:
    return QStringLiteral("hsl(%1, %2%, %3%)")
        .arg(std::max(0, color.hslHue()))
        .arg(static_cast<int>(color.hslSaturationF() * 100))
        .arg(static_cast<int>(color.lightnessF() * 100));
  }
  return color.name(QColor::HexRgb).toUpper();
}

} // namespace ro_screenshot
