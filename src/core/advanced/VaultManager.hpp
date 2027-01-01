#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QImage>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVariantList>
#include <QVector>

namespace ro_screenshot {

struct VaultItem {
  Q_GADGET
  Q_PROPERTY(QString id MEMBER id)
  Q_PROPERTY(QString originalFileName MEMBER originalFileName)
  Q_PROPERTY(QString vaultFilePath MEMBER vaultFilePath)
  Q_PROPERTY(qint64 fileSize MEMBER fileSize)
  Q_PROPERTY(QDateTime encryptedAt MEMBER encryptedAt)
  Q_PROPERTY(QString previewDataUrl MEMBER previewDataUrl)

public:
  QString id;
  QString originalFileName;
  QString vaultFilePath;
  qint64 fileSize{0};
  QDateTime encryptedAt;
  QString previewDataUrl;
};

class VaultManager : public QObject {
  Q_OBJECT

  Q_PROPERTY(bool isUnlocked READ isUnlocked NOTIFY unlockStateChanged)
  Q_PROPERTY(bool passwordSet READ isPasswordSet NOTIFY passwordSetChanged)
  Q_PROPERTY(int vaultItemCount READ vaultItemCount NOTIFY vaultChanged)
  Q_PROPERTY(QString vaultDirectory READ vaultDirectory WRITE setVaultDirectory
                 NOTIFY vaultDirectoryChanged)
  Q_PROPERTY(int autoLockSeconds READ autoLockSeconds WRITE setAutoLockSeconds
                 NOTIFY autoLockSecondsChanged)

public:
  explicit VaultManager(QObject *parent = nullptr);
  ~VaultManager() override;

  bool isUnlocked() const;
  int vaultItemCount() const;
  QString vaultDirectory() const;
  void setVaultDirectory(const QString &dir);
  int autoLockSeconds() const;
  Q_INVOKABLE void setAutoLockSeconds(int seconds);
  Q_INVOKABLE void touchActivity();

  Q_INVOKABLE bool unlock(const QString &password);
  Q_INVOKABLE void lock();
  Q_INVOKABLE bool isPasswordSet() const;
  Q_INVOKABLE bool setInitialPassword(const QString &password);
  Q_INVOKABLE bool changePassword(const QString &oldPassword,
                                  const QString &newPassword);

  Q_INVOKABLE bool encryptAndStoreImage(const QString &sourceImagePath,
                                        const QString &password = QString());
  Q_INVOKABLE QImage decryptImage(const QString &vaultFilePath,
                                  const QString &password = QString());
  Q_INVOKABLE QString itemPreviewDataUrl(const QString &vaultFilePath,
                                         int maxDimension = 256);
  Q_INVOKABLE bool exportDecryptedImage(const QString &vaultFilePath,
                                        const QString &destinationPath);
  Q_INVOKABLE bool deleteVaultItem(const QString &vaultFilePath);
  Q_INVOKABLE QVector<VaultItem> listVaultItems();
  Q_INVOKABLE QVariantList listVaultItemsVariant();

signals:
  void unlockStateChanged(bool unlocked);
  void passwordSetChanged();
  void vaultChanged();
  void vaultDirectoryChanged();
  void autoLockSecondsChanged();
  void vaultError(const QString &message);

private:
  enum class MasterKind { Missing, Invalid, Current, Legacy };

  bool ensureVaultDirectory() const;
  QString masterKeyPath() const;
  // Unwraps the random data-encryption key (DEK) with a password-derived
  // key. For a legacy (pre-AES-GCM) master file only the password is verified.
  MasterKind unwrapDek(const QString &password, QByteArray *dek);
  bool writeMasterKey(const QString &password, const QByteArray &dek);
  bool storeBytes(const QByteArray &plain, const QString &originalName,
                  const QDateTime &modified, const QByteArray &dek,
                  QString *outPath = nullptr);
  bool migrateLegacyVault(const QString &password);
  void setSession(const QByteArray &dek);

  QString m_vaultDir;
  QByteArray m_dek; // 256-bit data-encryption key, only while unlocked
  bool m_unlocked{false};
  QTimer m_autoLockTimer;
  int m_autoLockSeconds{300};
};

} // namespace ro_screenshot
