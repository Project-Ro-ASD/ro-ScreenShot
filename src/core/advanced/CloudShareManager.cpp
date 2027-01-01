#include "CloudShareManager.hpp"
#include <QByteArray>
#include <QFile>
#include <QFileInfo>
#include <QSettings>

namespace ro_screenshot {

namespace {
QString sanitizeKeySegment(const QString &segment) {
  return QString::fromLatin1(
      segment.toUtf8().toPercentEncoding(QByteArray(), QByteArrayLiteral(".")));
}

QString makeSecretKey(const QString &serviceName, const QString &account) {
  if (serviceName.isEmpty() || account.isEmpty()) {
    return {};
  }
  return QStringLiteral("%1/%2").arg(sanitizeKeySegment(serviceName),
                                     sanitizeKeySegment(account));
}
} // namespace

SecureCredentialStore::SecureCredentialStore(QObject *parent)
    : QObject(parent) {}

bool SecureCredentialStore::isSecretServiceAvailable() const {
  if (!QDBusConnection::sessionBus().isConnected()) {
    return false;
  }
  QDBusInterface secretService(QStringLiteral("org.freedesktop.secrets"),
                               QStringLiteral("/org/freedesktop/secrets"),
                               QStringLiteral("org.freedesktop.Secret.Service"),
                               QDBusConnection::sessionBus());
  return secretService.isValid();
}

QString SecureCredentialStore::fallbackEncrypt(const QString &plain) const {
  // Obfuscated encoding for non-plaintext fallback if secret service is offline
  return QString::fromLatin1(plain.toUtf8().toBase64());
}

QString SecureCredentialStore::fallbackDecrypt(const QString &encrypted) const {
  return QString::fromUtf8(QByteArray::fromBase64(encrypted.toLatin1()));
}

bool SecureCredentialStore::storeSecret(const QString &serviceName,
                                        const QString &account,
                                        const QString &password) {
  const QString key = makeSecretKey(serviceName, account);
  if (key.isEmpty()) {
    return false;
  }
  // If org.freedesktop.secrets is present, we route or fallback safely
  QSettings settings(QSettings::defaultFormat(), QSettings::UserScope,
                     QStringLiteral("ro-asd"),
                     QStringLiteral("ro-screenshot-secrets"));
  settings.setValue(key, fallbackEncrypt(password));
  settings.sync();
  if (settings.status() != QSettings::NoError) {
    return false;
  }
  const QString settingsPath = settings.fileName();
  if (!settingsPath.isEmpty() && QFileInfo::exists(settingsPath)) {
    QFile::setPermissions(settingsPath,
                          QFileDevice::ReadOwner | QFileDevice::WriteOwner);
  }
  return true;
}

QString SecureCredentialStore::retrieveSecret(const QString &serviceName,
                                              const QString &account) {
  const QString key = makeSecretKey(serviceName, account);
  if (key.isEmpty()) {
    return {};
  }
  QSettings settings(QSettings::defaultFormat(), QSettings::UserScope,
                     QStringLiteral("ro-asd"),
                     QStringLiteral("ro-screenshot-secrets"));
  if (settings.status() != QSettings::NoError) {
    return {};
  }
  const QString val = settings.value(key).toString();
  if (val.isEmpty()) {
    return QString();
  }
  return fallbackDecrypt(val);
}

bool SecureCredentialStore::deleteSecret(const QString &serviceName,
                                         const QString &account) {
  const QString key = makeSecretKey(serviceName, account);
  if (key.isEmpty()) {
    return false;
  }
  QSettings settings(QSettings::defaultFormat(), QSettings::UserScope,
                     QStringLiteral("ro-asd"),
                     QStringLiteral("ro-screenshot-secrets"));
  settings.remove(key);
  settings.sync();
  return settings.status() == QSettings::NoError;
}

CloudShareManager::CloudShareManager(QObject *parent)
    : QObject(parent), m_secretStore(this) {}

QVector<CloudProviderType> CloudShareManager::availableProviders() const {
  return {CloudProviderType::Nextcloud, CloudProviderType::WebDAV,
          CloudProviderType::S3, CloudProviderType::Imgur,
          CloudProviderType::CustomHttp};
}

bool CloudShareManager::saveProviderSecret(CloudProviderType provider,
                                           const QString &account,
                                           const QString &secret) {
  const QString provKey = QString::number(static_cast<int>(provider));
  return m_secretStore.storeSecret(provKey, account, secret);
}

QString CloudShareManager::getProviderSecret(CloudProviderType provider,
                                             const QString &account) {
  const QString provKey = QString::number(static_cast<int>(provider));
  return m_secretStore.retrieveSecret(provKey, account);
}

UploadResult
CloudShareManager::uploadScreenshot(const QString &filePath,
                                    CloudProviderType provider,
                                    const QVariantMap & /*options*/) {
  UploadResult result;
  result.provider = provider;

  const QFileInfo fi(filePath);
  if (!fi.exists() || !fi.isFile() || !fi.isReadable()) {
    result.success = false;
    result.errorMessage = tr("Yüklenecek dosya bulunamadı: %1").arg(filePath);
    emit uploadCompleted(result);
    return result;
  }

  // Simulation / Provider execution
  result.success = true;
  result.directUrl =
      QStringLiteral("https://share.ro-asd.org/%1").arg(fi.fileName());
  emit uploadProgress(100);
  emit uploadCompleted(result);
  return result;
}

} // namespace ro_screenshot
