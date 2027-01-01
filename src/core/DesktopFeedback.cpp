#include "DesktopFeedback.hpp"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QProcess>
#include <QStandardPaths>
#include <QUrl>
#include <algorithm>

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
  const QStringList wavCandidates = {
      QStringLiteral("/usr/share/sounds/freedesktop/stereo/camera-shutter.wav"),
      QStringLiteral("/usr/share/sounds/freedesktop/stereo/screen-capture.wav"),
      QStringLiteral(
          "/usr/share/sounds/gnome/default/alerts/camera-shutter.wav"),
      QStringLiteral("/usr/share/sounds/oxygen/stereo/camera-shutter.wav")};

  for (const QString &path : wavCandidates) {
    if (QFile::exists(path)) {
      m_shutterSound.setSource(QUrl::fromLocalFile(path));
      m_shutterSound.setVolume(0.45F);
      m_shutterSoundPath = path;
      return;
    }
  }

  // Modern Linux sound themes (freedesktop / oxygen / ocean) typically ship
  // Ogg Vorbis (.oga / .ogg) assets.
  const QStringList oggCandidates = {
      QStringLiteral("/usr/share/sounds/freedesktop/stereo/camera-shutter.oga"),
      QStringLiteral("/usr/share/sounds/freedesktop/stereo/screen-capture.oga"),
      QStringLiteral("/usr/share/sounds/freedesktop/stereo/camera-shutter.ogg"),
      QStringLiteral("/usr/share/sounds/freedesktop/stereo/screen-capture.ogg"),
      QStringLiteral(
          "/usr/share/sounds/gnome/default/alerts/camera-shutter.ogg"),
      QStringLiteral("/usr/share/sounds/oxygen/stereo/camera-shutter.ogg"),
      QStringLiteral("/usr/share/sounds/ocean/stereo/camera-shutter.oga")};

  for (const QString &path : oggCandidates) {
    if (QFile::exists(path)) {
      m_shutterSoundPath = path;
      return;
    }
  }
}

bool DesktopFeedback::isDoNotDisturbActive() const {
  QDBusConnection bus = QDBusConnection::sessionBus();
  if (!bus.isConnected()) {
    return false;
  }
  QDBusMessage msg = QDBusMessage::createMethodCall(
      QString::fromLatin1(notificationsService),
      QString::fromLatin1(notificationsPath),
      QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Get"));
  msg << QString::fromLatin1(notificationsInterface)
      << QStringLiteral("Inhibited");
  const QDBusMessage reply = bus.call(msg, QDBus::Block, 250);
  if (reply.type() == QDBusMessage::ReplyMessage &&
      !reply.arguments().isEmpty()) {
    const QVariant arg = reply.arguments().first();
    if (arg.canConvert<QDBusVariant>()) {
      return arg.value<QDBusVariant>().variant().toBool();
    }
    return arg.toBool();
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
  notify(tr("Ekran görüntüsü alınamadı"), message, {}, {}, urgencyNormal, 0,
         false);
}

void DesktopFeedback::showProgress(int percent, const QString &statusText) {
  // Aynı bildirim güncellenir (replaces_id); her adımda yenisi açılmaz.
  notify(tr("İşleniyor (%1%)").arg(percent), statusText, {}, {}, urgencyLow, -1,
         false);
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
  if (!m_shutterSoundPath.isEmpty() && QFile::exists(m_shutterSoundPath)) {
    if (!QStandardPaths::findExecutable(QStringLiteral("pw-play")).isEmpty()) {
      QProcess::startDetached(QStringLiteral("pw-play"), {m_shutterSoundPath});
      return;
    }
    if (!QStandardPaths::findExecutable(QStringLiteral("paplay")).isEmpty()) {
      QProcess::startDetached(QStringLiteral("paplay"), {m_shutterSoundPath});
      return;
    }
    if (!QStandardPaths::findExecutable(QStringLiteral("canberra-gtk-play"))
             .isEmpty()) {
      QProcess::startDetached(QStringLiteral("canberra-gtk-play"),
                              {QStringLiteral("-f"), m_shutterSoundPath,
                               QStringLiteral("-d"),
                               QStringLiteral("ro-ScreenShot")});
      return;
    }
  }
  // Native freedesktop sound event fallback for modern Linux desktops
  if (!QStandardPaths::findExecutable(QStringLiteral("canberra-gtk-play"))
           .isEmpty()) {
    QProcess::startDetached(
        QStringLiteral("canberra-gtk-play"),
        {QStringLiteral("-i"), QStringLiteral("screen-capture"),
         QStringLiteral("-d"), QStringLiteral("ro-ScreenShot")});
  }
}

void DesktopFeedback::closeLastNotification() {
  m_closedGeneration = m_notificationGeneration;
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
                             int timeoutMs, bool updateLastFilePath) {
  QDBusConnection bus = QDBusConnection::sessionBus();
  if (!bus.isConnected()) {
    return;
  }

  if (updateLastFilePath) {
    m_lastNotificationFilePath = targetFilePath;
  }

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
  QDBusMessage msg = QDBusMessage::createMethodCall(
      QString::fromLatin1(notificationsService),
      QString::fromLatin1(notificationsPath),
      QString::fromLatin1(notificationsInterface), QStringLiteral("Notify"));
  msg << QGuiApplication::applicationDisplayName() << m_lastNotificationId
      << QString::fromLatin1(desktopEntry) << summary << body << actions
      << hints << timeoutMs;

  const quint64 generation = ++m_notificationGeneration;
  const QDBusPendingCall call = bus.asyncCall(msg);
  auto *watcher = new QDBusPendingCallWatcher(call, this);
  connect(watcher, &QDBusPendingCallWatcher::finished, this,
          [this, generation](QDBusPendingCallWatcher *w) {
            const QDBusPendingReply<uint> reply = *w;
            if (reply.isValid()) {
              const uint id = reply.value();
              if (generation <= m_closedGeneration) {
                if (id != 0) {
                  QDBusMessage closeMsg = QDBusMessage::createMethodCall(
                      QString::fromLatin1(notificationsService),
                      QString::fromLatin1(notificationsPath),
                      QString::fromLatin1(notificationsInterface),
                      QStringLiteral("CloseNotification"));
                  closeMsg << id;
                  QDBusConnection::sessionBus().asyncCall(closeMsg);
                }
              } else {
                m_lastNotificationId = id;
              }
            }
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
      emit openFolderRequested(m_lastNotificationFilePath);
    }
  } else if (actionKey == QStringLiteral("default") ||
             actionKey == QStringLiteral("open_file")) {
    if (!m_lastNotificationFilePath.isEmpty()) {
      emit openFileRequested(m_lastNotificationFilePath);
    }
  } else if (actionKey == QStringLiteral("copy")) {
    if (!m_lastNotificationFilePath.isEmpty()) {
      emit copyImageRequested(m_lastNotificationFilePath);
    }
  }
}

ColorSample DesktopFeedback::sampleColor(const QColor &color) {
  const QColor safeColor = color.isValid() ? color : QColor(0, 0, 0);
  const int hue = std::max(0, safeColor.hslHue());
  const int sat =
      std::clamp(qRound(safeColor.hslSaturationF() * 100.0), 0, 100);
  const int light = std::clamp(qRound(safeColor.lightnessF() * 100.0), 0, 100);

  ColorSample sample;
  sample.hex = safeColor.name(QColor::HexRgb).toUpper();
  sample.rgb = QStringLiteral("rgb(%1, %2, %3)")
                   .arg(safeColor.red())
                   .arg(safeColor.green())
                   .arg(safeColor.blue());
  sample.hsl = QStringLiteral("hsl(%1, %2%, %3%)").arg(hue).arg(sat).arg(light);
  sample.red = safeColor.red();
  sample.green = safeColor.green();
  sample.blue = safeColor.blue();
  sample.alpha = safeColor.alpha();
  return sample;
}

QString DesktopFeedback::formatColor(const QColor &color, ColorFormat format) {
  const QColor safeColor = color.isValid() ? color : QColor(0, 0, 0);
  switch (format) {
  case ColorFormat::Hex:
    return safeColor.name(QColor::HexRgb).toUpper();
  case ColorFormat::Rgb:
    return QStringLiteral("rgb(%1, %2, %3)")
        .arg(safeColor.red())
        .arg(safeColor.green())
        .arg(safeColor.blue());
  case ColorFormat::Hsl: {
    const int hue = std::max(0, safeColor.hslHue());
    const int sat =
        std::clamp(qRound(safeColor.hslSaturationF() * 100.0), 0, 100);
    const int light =
        std::clamp(qRound(safeColor.lightnessF() * 100.0), 0, 100);
    return QStringLiteral("hsl(%1, %2%, %3%)").arg(hue).arg(sat).arg(light);
  }
  }
  return safeColor.name(QColor::HexRgb).toUpper();
}

} // namespace ro_screenshot
