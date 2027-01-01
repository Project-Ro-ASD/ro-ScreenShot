#include "VaultManager.hpp"
#include <QBuffer>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageAuthenticationCode>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>
#include <QVariantMap>
#include <QtEndian>
#include <algorithm>
#include <climits>
#include <memory>

#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>

// Vault cryptography
// ------------------
//  * A random 256-bit data-encryption key (DEK) protects every vault file.
//  * The DEK is wrapped (AES-256-GCM) by a key-encryption key derived from the
//    password with PBKDF2-HMAC-SHA256 (600k iterations, per OWASP guidance).
//    Changing the password only re-wraps the DEK; vault files stay untouched.
//  * Each vault file (ROVAULT2) is AES-256-GCM encrypted with a fresh 96-bit
//    random nonce. Header, nonce and metadata are bound as AAD, so any
//    tampering is detected by the authentication tag.
//  * Legacy ROVAULT1 vaults (home-made XOR stream cipher, 10k PBKDF2) are only
//    ever *read*, once, to migrate them to the format above on first unlock.

namespace ro_screenshot {

namespace {

constexpr char kMagicV1[] = "ROVAULT1";
constexpr char kMagicV2[] = "ROVAULT2";
constexpr int kMagicSize = 8;
constexpr int kKeySize = 32;
constexpr int kSaltSize = 16;
constexpr int kNonceSize = 12;
constexpr int kTagSize = 16;
constexpr int kPbkdf2Iterations = 600000;
constexpr int kMinIterations = 100000;
constexpr int kMaxIterations = 20000000;
constexpr int kMinPasswordLength = 8;
constexpr quint32 kMaxMetaLen = 65536;

// ROVAULT1: magic(8) salt(16) iv(16) hmac(32) metaLen(4) meta cipher
constexpr qint64 kV1MetaOffset = kMagicSize + 16 + 16 + 32;
// ROVAULT2: magic(8) nonce(12) metaLen(4) meta cipher tag(16)
constexpr qint64 kV2MetaOffset = kMagicSize + kNonceSize;
constexpr qint64 kV2MinSize = kV2MetaOffset + 4 + kTagSize;

struct CtxDeleter {
  void operator()(EVP_CIPHER_CTX *ctx) const { EVP_CIPHER_CTX_free(ctx); }
};
using CtxPtr = std::unique_ptr<EVP_CIPHER_CTX, CtxDeleter>;

inline const unsigned char *u8(const QByteArray &b) {
  return reinterpret_cast<const unsigned char *>(b.constData());
}
inline unsigned char *u8(QByteArray &b) {
  return reinterpret_cast<unsigned char *>(b.data());
}

void secureZeroBytes(QByteArray &bytes) {
  if (!bytes.isEmpty()) {
    OPENSSL_cleanse(bytes.data(), static_cast<size_t>(bytes.size()));
  }
  bytes.clear();
}

QByteArray randomBytes(int length) {
  QByteArray out(length, '\0');
  if (RAND_bytes(u8(out), length) != 1) {
    return {};
  }
  return out;
}

QByteArray pbkdf2Sha256(const QString &password, const QByteArray &salt,
                        int iterations) {
  QByteArray pass = password.toUtf8();
  QByteArray key(kKeySize, '\0');
  const int ok =
      PKCS5_PBKDF2_HMAC(pass.constData(), static_cast<int>(pass.size()),
                        u8(salt), static_cast<int>(salt.size()), iterations,
                        EVP_sha256(), kKeySize, u8(key));
  secureZeroBytes(pass);
  if (ok != 1) {
    secureZeroBytes(key);
    return {};
  }
  return key;
}

bool gcmEncrypt(const QByteArray &key, const QByteArray &nonce,
                const QByteArray &aad, const QByteArray &plain,
                QByteArray *cipher, QByteArray *tag) {
  if (key.size() != kKeySize || nonce.size() != kNonceSize ||
      plain.size() > INT_MAX - 64 || aad.size() > INT_MAX) {
    return false;
  }
  CtxPtr ctx(EVP_CIPHER_CTX_new());
  if (!ctx ||
      EVP_EncryptInit_ex(ctx.get(), EVP_aes_256_gcm(), nullptr, nullptr,
                         nullptr) != 1 ||
      EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_SET_IVLEN, kNonceSize,
                          nullptr) != 1 ||
      EVP_EncryptInit_ex(ctx.get(), nullptr, nullptr, u8(key), u8(nonce)) !=
          1) {
    return false;
  }
  int len = 0;
  if (!aad.isEmpty() && EVP_EncryptUpdate(ctx.get(), nullptr, &len, u8(aad),
                                          static_cast<int>(aad.size())) != 1) {
    return false;
  }
  cipher->resize(plain.size());
  int total = 0;
  if (!plain.isEmpty()) {
    if (EVP_EncryptUpdate(ctx.get(), u8(*cipher), &len, u8(plain),
                          static_cast<int>(plain.size())) != 1) {
      return false;
    }
    total = len;
  }
  if (EVP_EncryptFinal_ex(ctx.get(), u8(*cipher) + total, &len) != 1) {
    return false;
  }
  tag->resize(kTagSize);
  return EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_GET_TAG, kTagSize,
                             tag->data()) == 1;
}

bool gcmDecrypt(const QByteArray &key, const QByteArray &nonce,
                const QByteArray &aad, const QByteArray &cipher,
                const QByteArray &tag, QByteArray *plain) {
  if (key.size() != kKeySize || nonce.size() != kNonceSize ||
      tag.size() != kTagSize || cipher.size() > INT_MAX - 64 ||
      aad.size() > INT_MAX) {
    return false;
  }
  CtxPtr ctx(EVP_CIPHER_CTX_new());
  if (!ctx ||
      EVP_DecryptInit_ex(ctx.get(), EVP_aes_256_gcm(), nullptr, nullptr,
                         nullptr) != 1 ||
      EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_SET_IVLEN, kNonceSize,
                          nullptr) != 1 ||
      EVP_DecryptInit_ex(ctx.get(), nullptr, nullptr, u8(key), u8(nonce)) !=
          1) {
    return false;
  }
  int len = 0;
  if (!aad.isEmpty() && EVP_DecryptUpdate(ctx.get(), nullptr, &len, u8(aad),
                                          static_cast<int>(aad.size())) != 1) {
    return false;
  }
  QByteArray out(cipher.size(), '\0');
  int total = 0;
  if (!cipher.isEmpty()) {
    if (EVP_DecryptUpdate(ctx.get(), u8(out), &len, u8(cipher),
                          static_cast<int>(cipher.size())) != 1) {
      return false;
    }
    total = len;
  }
  QByteArray tagCopy = tag;
  if (EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_SET_TAG, kTagSize,
                          tagCopy.data()) != 1) {
    return false;
  }
  if (EVP_DecryptFinal_ex(ctx.get(), u8(out) + total, &len) <= 0) {
    secureZeroBytes(out);
    return false;
  }
  *plain = out;
  return true;
}

bool constantTimeEqual(const QByteArray &a, const QByteArray &b) {
  return a.size() == b.size() &&
         CRYPTO_memcmp(a.constData(), b.constData(),
                       static_cast<size_t>(a.size())) == 0;
}

QByteArray masterAad(int iterations, const QByteArray &salt) {
  return QByteArrayLiteral("ROVAULT-MASTER-v2:") +
         QByteArray::number(iterations) + ':' + salt;
}

QByteArray fileAad(const QByteArray &nonce, const QByteArray &metaLenLe,
                   const QByteArray &meta) {
  return QByteArray(kMagicV2, kMagicSize) + nonce + metaLenLe + meta;
}

QByteArray metaLenBytes(quint32 metaLen) {
  const quint32 le = qToLittleEndian(metaLen);
  return QByteArray(reinterpret_cast<const char *>(&le), sizeof(le));
}

bool writeSecretFile(const QString &path, const QByteArray &payload) {
  QSaveFile out(path);
  if (!out.open(QIODevice::WriteOnly)) {
    return false;
  }
  out.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
  if (out.write(payload) != payload.size()) {
    out.cancelWriting();
    return false;
  }
  if (!out.commit()) {
    return false;
  }
  QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
  return true;
}

// ---- Legacy (ROVAULT1) read-only support, used for one-time migration ----

QByteArray legacyDeriveKey(const QString &password, const QByteArray &salt) {
  QByteArray passBytes = password.toUtf8();
  QByteArray result = QMessageAuthenticationCode::hash(
      salt, passBytes, QCryptographicHash::Sha256);
  QByteArray u = result;
  for (int i = 1; i < 10000; ++i) {
    u = QMessageAuthenticationCode::hash(u, passBytes,
                                         QCryptographicHash::Sha256);
    for (qsizetype k = 0; k < result.size(); ++k) {
      result[k] = static_cast<char>(result[k] ^ u[k]);
    }
  }
  secureZeroBytes(passBytes);
  return result;
}

bool legacyVerifyPassword(const QString &password, const QJsonObject &obj) {
  const QByteArray salt =
      QByteArray::fromBase64(obj[QStringLiteral("salt")].toString().toLatin1());
  const QByteArray expected = QByteArray::fromBase64(
      obj[QStringLiteral("verifier")].toString().toLatin1());
  if (salt.size() != kSaltSize || expected.size() != 32) {
    return false;
  }
  QByteArray key = legacyDeriveKey(password, salt);
  const QByteArray actual =
      QCryptographicHash::hash(key + salt, QCryptographicHash::Sha256);
  secureZeroBytes(key);
  return constantTimeEqual(expected, actual);
}

struct LegacyItem {
  QByteArray plain;
  QString originalName;
  QDateTime modified;
};

bool legacyDecryptFile(const QString &path, const QString &password,
                       LegacyItem *item) {
  QFile f(path);
  if (!f.open(QIODevice::ReadOnly)) {
    return false;
  }
  if (f.read(kMagicSize) != QByteArray(kMagicV1, kMagicSize)) {
    return false;
  }
  const QByteArray salt = f.read(16);
  const QByteArray iv = f.read(16);
  const QByteArray hmac = f.read(32);
  const QByteArray metaLenRaw = f.read(4);
  if (salt.size() != 16 || iv.size() != 16 || hmac.size() != 32 ||
      metaLenRaw.size() != 4) {
    return false;
  }
  const quint32 metaLen = qFromLittleEndian<quint32>(metaLenRaw.constData());
  if (metaLen == 0 || metaLen >= kMaxMetaLen) {
    return false;
  }
  const QByteArray metaJson = f.read(static_cast<qint64>(metaLen));
  if (metaJson.size() != static_cast<qsizetype>(metaLen)) {
    return false;
  }
  QByteArray cipher = f.readAll();
  f.close();

  QByteArray key = legacyDeriveKey(password, salt);
  const QByteArray check =
      QMessageAuthenticationCode::hash(cipher, key, QCryptographicHash::Sha256);
  if (!constantTimeEqual(check, hmac)) {
    secureZeroBytes(key);
    return false;
  }

  QByteArray plain = cipher;
  quint64 counter = 0;
  for (qsizetype offset = 0; offset < plain.size(); offset += 32) {
    const quint64 counterLe = qToLittleEndian(counter);
    QByteArray block = iv;
    block.append(reinterpret_cast<const char *>(&counterLe),
                 static_cast<qsizetype>(sizeof(counterLe)));
    const QByteArray stream = QMessageAuthenticationCode::hash(
        block, key, QCryptographicHash::Sha256);
    const qsizetype n = std::min<qsizetype>(32, plain.size() - offset);
    for (qsizetype i = 0; i < n; ++i) {
      plain[offset + i] = static_cast<char>(plain[offset + i] ^ stream[i]);
    }
    ++counter;
  }
  secureZeroBytes(key);

  const QJsonObject meta = QJsonDocument::fromJson(metaJson).object();
  item->plain = plain;
  item->originalName = meta[QStringLiteral("originalName")].toString();
  item->modified = QDateTime::fromString(
      meta[QStringLiteral("createdAt")].toString(), Qt::ISODate);
  return true;
}

} // namespace

VaultManager::VaultManager(QObject *parent) : QObject(parent) {
  const QString base =
      QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
  if (!base.isEmpty()) {
    m_vaultDir = base + QStringLiteral("/vault");
  }
  m_autoLockTimer.setSingleShot(true);
  connect(&m_autoLockTimer, &QTimer::timeout, this, &VaultManager::lock);
}

VaultManager::~VaultManager() {
  m_autoLockTimer.stop();
  secureZeroBytes(m_dek);
}

bool VaultManager::ensureVaultDirectory() const {
  if (m_vaultDir.isEmpty()) {
    return false;
  }
  if (!QDir().mkpath(m_vaultDir)) {
    return false;
  }
  QFile::setPermissions(m_vaultDir, QFileDevice::ReadOwner |
                                        QFileDevice::WriteOwner |
                                        QFileDevice::ExeOwner);
  return true;
}

QString VaultManager::masterKeyPath() const {
  return m_vaultDir + QStringLiteral("/.vault_master.key");
}

bool VaultManager::isUnlocked() const { return m_unlocked; }

int VaultManager::vaultItemCount() const {
  if (m_vaultDir.isEmpty()) {
    return 0;
  }
  QDir dir(m_vaultDir);
  if (!dir.exists()) {
    return 0;
  }
  return static_cast<int>(
      dir.entryList(QStringList() << "*.rovault", QDir::Files).size());
}

QString VaultManager::vaultDirectory() const { return m_vaultDir; }

void VaultManager::setVaultDirectory(const QString &dir) {
  if (m_vaultDir != dir) {
    // A key unwrapped from another vault must never leak into this one.
    if (m_unlocked) {
      lock();
    }
    m_vaultDir = dir;
    if (!m_vaultDir.isEmpty()) {
      ensureVaultDirectory();
    }
    emit vaultDirectoryChanged();
    emit passwordSetChanged();
    emit vaultChanged();
  }
}

int VaultManager::autoLockSeconds() const { return m_autoLockSeconds; }

void VaultManager::setAutoLockSeconds(int seconds) {
  const int clamped = std::clamp(seconds, 0, INT_MAX / 1000);
  if (m_autoLockSeconds != clamped) {
    m_autoLockSeconds = clamped;
    emit autoLockSecondsChanged();
  }
  touchActivity();
}

void VaultManager::touchActivity() {
  if (m_unlocked && m_autoLockSeconds > 0) {
    m_autoLockTimer.start(m_autoLockSeconds * 1000);
  } else {
    m_autoLockTimer.stop();
  }
}

bool VaultManager::isPasswordSet() const {
  if (m_vaultDir.isEmpty()) {
    return false;
  }
  return QFile::exists(masterKeyPath());
}

void VaultManager::setSession(const QByteArray &dek) {
  secureZeroBytes(m_dek);
  m_dek = dek;
  m_dek.detach();
  m_unlocked = true;
  touchActivity();
  emit unlockStateChanged(true);
}

bool VaultManager::writeMasterKey(const QString &password,
                                  const QByteArray &dek) {
  const QByteArray salt = randomBytes(kSaltSize);
  const QByteArray nonce = randomBytes(kNonceSize);
  if (salt.isEmpty() || nonce.isEmpty()) {
    emit vaultError("Secure random generator failed.");
    return false;
  }
  QByteArray kek = pbkdf2Sha256(password, salt, kPbkdf2Iterations);
  if (kek.isEmpty()) {
    emit vaultError("Key derivation failed.");
    return false;
  }
  QByteArray cipher;
  QByteArray tag;
  const bool ok = gcmEncrypt(kek, nonce, masterAad(kPbkdf2Iterations, salt),
                             dek, &cipher, &tag);
  secureZeroBytes(kek);
  if (!ok) {
    emit vaultError("Failed to wrap vault key.");
    return false;
  }

  QJsonObject obj;
  obj[QStringLiteral("version")] = 2;
  obj[QStringLiteral("kdf")] = QStringLiteral("pbkdf2-hmac-sha256");
  obj[QStringLiteral("iterations")] = kPbkdf2Iterations;
  obj[QStringLiteral("salt")] = QString::fromLatin1(salt.toBase64());
  obj[QStringLiteral("nonce")] = QString::fromLatin1(nonce.toBase64());
  obj[QStringLiteral("wrappedKey")] =
      QString::fromLatin1((cipher + tag).toBase64());

  if (!writeSecretFile(masterKeyPath(),
                       QJsonDocument(obj).toJson(QJsonDocument::Indented))) {
    emit vaultError("Failed to write vault master key.");
    return false;
  }
  emit passwordSetChanged();
  return true;
}

VaultManager::MasterKind VaultManager::unwrapDek(const QString &password,
                                                 QByteArray *dek) {
  QFile f(masterKeyPath());
  if (!f.exists()) {
    emit vaultError("Vault password is not set.");
    return MasterKind::Missing;
  }
  if (!f.open(QIODevice::ReadOnly)) {
    emit vaultError("Cannot read vault master key.");
    return MasterKind::Invalid;
  }
  const QJsonObject obj = QJsonDocument::fromJson(f.readAll()).object();
  f.close();

  const int version = obj.value(QStringLiteral("version")).toInt(1);
  if (version < 2) {
    if (legacyVerifyPassword(password, obj)) {
      return MasterKind::Legacy;
    }
    emit vaultError("Invalid password.");
    return MasterKind::Invalid;
  }
  if (version != 2) {
    emit vaultError("Unsupported vault format version.");
    return MasterKind::Invalid;
  }

  const int iterations = obj.value(QStringLiteral("iterations")).toInt();
  const QByteArray salt = QByteArray::fromBase64(
      obj.value(QStringLiteral("salt")).toString().toLatin1());
  const QByteArray nonce = QByteArray::fromBase64(
      obj.value(QStringLiteral("nonce")).toString().toLatin1());
  const QByteArray wrapped = QByteArray::fromBase64(
      obj.value(QStringLiteral("wrappedKey")).toString().toLatin1());
  if (iterations < kMinIterations || iterations > kMaxIterations ||
      salt.size() != kSaltSize || nonce.size() != kNonceSize ||
      wrapped.size() != kKeySize + kTagSize) {
    emit vaultError("Corrupted vault master key.");
    return MasterKind::Invalid;
  }

  QByteArray kek = pbkdf2Sha256(password, salt, iterations);
  if (kek.isEmpty()) {
    emit vaultError("Key derivation failed.");
    return MasterKind::Invalid;
  }
  QByteArray plain;
  const bool ok =
      gcmDecrypt(kek, nonce, masterAad(iterations, salt),
                 wrapped.left(kKeySize), wrapped.mid(kKeySize), &plain);
  secureZeroBytes(kek);
  if (!ok || plain.size() != kKeySize) {
    secureZeroBytes(plain);
    emit vaultError("Invalid password.");
    return MasterKind::Invalid;
  }
  *dek = plain;
  return MasterKind::Current;
}

bool VaultManager::setInitialPassword(const QString &password) {
  if (isPasswordSet()) {
    emit vaultError("Vault password is already set.");
    return false;
  }
  if (password.length() < kMinPasswordLength) {
    emit vaultError(QStringLiteral("Password must be at least %1 characters "
                                   "long.")
                        .arg(kMinPasswordLength));
    return false;
  }
  if (!ensureVaultDirectory()) {
    emit vaultError("Failed to initialize vault directory.");
    return false;
  }
  QByteArray dek = randomBytes(kKeySize);
  if (dek.isEmpty()) {
    emit vaultError("Secure random generator failed.");
    return false;
  }
  if (!writeMasterKey(password, dek)) {
    secureZeroBytes(dek);
    return false;
  }
  setSession(dek);
  secureZeroBytes(dek);
  return true;
}

bool VaultManager::unlock(const QString &password) {
  if (!isPasswordSet()) {
    return setInitialPassword(password);
  }
  QByteArray dek;
  switch (unwrapDek(password, &dek)) {
  case MasterKind::Current:
    setSession(dek);
    secureZeroBytes(dek);
    return true;
  case MasterKind::Legacy:
    return migrateLegacyVault(password);
  default:
    return false;
  }
}

void VaultManager::lock() {
  m_autoLockTimer.stop();
  secureZeroBytes(m_dek);
  if (m_unlocked) {
    m_unlocked = false;
    emit unlockStateChanged(false);
  }
}

bool VaultManager::changePassword(const QString &oldPassword,
                                  const QString &newPassword) {
  if (newPassword.length() < kMinPasswordLength) {
    emit vaultError(QStringLiteral("Password must be at least %1 characters "
                                   "long.")
                        .arg(kMinPasswordLength));
    return false;
  }
  // unlock() verifies the old password (and migrates legacy vaults first).
  if (!unlock(oldPassword)) {
    return false;
  }
  // Only the wrapper changes; vault files are encrypted with the DEK.
  return writeMasterKey(newPassword, m_dek);
}

bool VaultManager::storeBytes(const QByteArray &plain,
                              const QString &originalName,
                              const QDateTime &modified, const QByteArray &dek,
                              QString *outPath) {
  if (!ensureVaultDirectory()) {
    emit vaultError("Failed to initialize vault directory.");
    return false;
  }

  QJsonObject meta;
  meta[QStringLiteral("originalName")] = originalName;
  meta[QStringLiteral("createdAt")] = modified.toString(Qt::ISODate);
  meta[QStringLiteral("fileSize")] = static_cast<qint64>(plain.size());
  const QByteArray metaJson =
      QJsonDocument(meta).toJson(QJsonDocument::Compact);
  if (metaJson.isEmpty() ||
      metaJson.size() >= static_cast<qsizetype>(kMaxMetaLen)) {
    emit vaultError("Vault metadata exceeds allowed size.");
    return false;
  }

  const QByteArray nonce = randomBytes(kNonceSize);
  if (nonce.isEmpty()) {
    emit vaultError("Secure random generator failed.");
    return false;
  }
  const QByteArray lenLe = metaLenBytes(static_cast<quint32>(metaJson.size()));
  QByteArray cipher;
  QByteArray tag;
  if (!gcmEncrypt(dek, nonce, fileAad(nonce, lenLe, metaJson), plain, &cipher,
                  &tag)) {
    emit vaultError("Encryption failed.");
    return false;
  }

  const QString base = QFileInfo(originalName).completeBaseName();
  const QString path =
      QStringLiteral("%1/%2_%3_%4.rovault")
          .arg(m_vaultDir, base.isEmpty() ? QStringLiteral("item") : base,
               QString::number(QDateTime::currentMSecsSinceEpoch()),
               QUuid::createUuid().toString(QUuid::Id128));

  const QByteArray payload = QByteArray(kMagicV2, kMagicSize) + nonce + lenLe +
                             metaJson + cipher + tag;
  if (!writeSecretFile(path, payload)) {
    emit vaultError("Failed to write vault file.");
    return false;
  }
  if (outPath) {
    *outPath = path;
  }
  return true;
}

bool VaultManager::encryptAndStoreImage(const QString &sourceImagePath,
                                        const QString &password) {
  QByteArray tempDek;
  const QByteArray *activeDek = nullptr;
  if (!password.isEmpty()) {
    if (unwrapDek(password, &tempDek) != MasterKind::Current) {
      secureZeroBytes(tempDek);
      return false;
    }
    activeDek = &tempDek;
  } else if (m_unlocked && !m_dek.isEmpty()) {
    activeDek = &m_dek;
    touchActivity();
  } else {
    emit vaultError("Vault is locked. Provide a password to store image.");
    return false;
  }

  QFile srcFile(sourceImagePath);
  if (!srcFile.open(QIODevice::ReadOnly)) {
    secureZeroBytes(tempDek);
    emit vaultError("Failed to open source image.");
    return false;
  }
  QByteArray imgData = srcFile.readAll();
  srcFile.close();

  const QFileInfo fi(sourceImagePath);
  const bool ok =
      storeBytes(imgData, fi.fileName(), fi.lastModified(), *activeDek);
  secureZeroBytes(imgData);
  secureZeroBytes(tempDek);
  if (ok) {
    emit vaultChanged();
  }
  return ok;
}

bool VaultManager::migrateLegacyVault(const QString &password) {
  QDir dir(m_vaultDir);
  const QStringList files =
      dir.entryList(QStringList() << "*.rovault", QDir::Files);

  QByteArray newDek = randomBytes(kKeySize);
  if (newDek.isEmpty()) {
    emit vaultError("Secure random generator failed.");
    return false;
  }

  QStringList legacyPaths;
  QStringList createdPaths;
  const auto rollback = [&]() {
    for (const QString &p : createdPaths) {
      QFile::remove(p);
    }
    secureZeroBytes(newDek);
  };

  for (const QString &name : files) {
    const QString path = dir.absoluteFilePath(name);
    QFile probe(path);
    if (!probe.open(QIODevice::ReadOnly) ||
        probe.read(kMagicSize) != QByteArray(kMagicV1, kMagicSize)) {
      continue; // already ROVAULT2 (or unrelated)
    }
    probe.close();

    LegacyItem item;
    if (!legacyDecryptFile(path, password, &item)) {
      rollback();
      emit vaultError(
          QStringLiteral("Failed to migrate vault item: %1").arg(name));
      return false;
    }
    QString created;
    const bool stored = storeBytes(
        item.plain, item.originalName.isEmpty() ? name : item.originalName,
        item.modified.isValid() ? item.modified : QDateTime::currentDateTime(),
        newDek, &created);
    secureZeroBytes(item.plain);
    if (!stored) {
      rollback();
      return false;
    }
    createdPaths.append(created);
    legacyPaths.append(path);
  }

  if (!writeMasterKey(password, newDek)) {
    rollback();
    return false;
  }
  // Only now that the new master key is durable are the weak files removed.
  for (const QString &p : legacyPaths) {
    QFile::remove(p);
  }
  setSession(newDek);
  secureZeroBytes(newDek);
  emit vaultChanged();
  return true;
}

QImage VaultManager::decryptImage(const QString &vaultFilePath,
                                  const QString &password) {
  QByteArray tempDek;
  const QByteArray *activeDek = nullptr;
  if (!password.isEmpty()) {
    if (unwrapDek(password, &tempDek) != MasterKind::Current) {
      secureZeroBytes(tempDek);
      return {};
    }
    activeDek = &tempDek;
  } else if (m_unlocked && !m_dek.isEmpty()) {
    activeDek = &m_dek;
    touchActivity();
  } else {
    return {};
  }

  QFile f(vaultFilePath);
  if (!f.open(QIODevice::ReadOnly) || f.size() < kV2MinSize) {
    secureZeroBytes(tempDek);
    return {};
  }
  if (f.read(kMagicSize) != QByteArray(kMagicV2, kMagicSize)) {
    secureZeroBytes(tempDek);
    return {};
  }
  const QByteArray nonce = f.read(kNonceSize);
  const QByteArray lenLe = f.read(4);
  if (nonce.size() != kNonceSize || lenLe.size() != 4) {
    secureZeroBytes(tempDek);
    return {};
  }
  const quint32 metaLen = qFromLittleEndian<quint32>(lenLe.constData());
  if (metaLen == 0 || metaLen >= kMaxMetaLen) {
    secureZeroBytes(tempDek);
    return {};
  }
  const QByteArray meta = f.read(static_cast<qint64>(metaLen));
  const QByteArray rest = f.readAll();
  f.close();
  if (meta.size() != static_cast<qsizetype>(metaLen) ||
      rest.size() < kTagSize) {
    secureZeroBytes(tempDek);
    return {};
  }

  QByteArray plain;
  const bool ok = gcmDecrypt(*activeDek, nonce, fileAad(nonce, lenLe, meta),
                             rest.left(rest.size() - kTagSize),
                             rest.right(kTagSize), &plain);
  secureZeroBytes(tempDek);
  if (!ok) {
    return {};
  }
  QImage img;
  img.loadFromData(plain);
  secureZeroBytes(plain);
  return img;
}

QString VaultManager::itemPreviewDataUrl(const QString &vaultFilePath,
                                         int maxDimension) {
  if (!m_unlocked || m_dek.isEmpty() || vaultFilePath.isEmpty()) {
    return {};
  }
  QImage img = decryptImage(vaultFilePath);
  if (img.isNull()) {
    return {};
  }
  if (maxDimension > 0 &&
      (img.width() > maxDimension || img.height() > maxDimension)) {
    img = img.scaled(maxDimension, maxDimension, Qt::KeepAspectRatio,
                     Qt::SmoothTransformation);
  }
  QByteArray pngBytes;
  QBuffer buf(&pngBytes);
  if (!buf.open(QIODevice::WriteOnly) || !img.save(&buf, "PNG")) {
    secureZeroBytes(pngBytes);
    return {};
  }
  const QString dataUrl = QStringLiteral("data:image/png;base64,") +
                          QString::fromLatin1(pngBytes.toBase64());
  secureZeroBytes(pngBytes);
  return dataUrl;
}

bool VaultManager::exportDecryptedImage(const QString &vaultFilePath,
                                        const QString &destinationPath) {
  const QString target = destinationPath.trimmed();
  if (target.isEmpty()) {
    emit vaultError("Export destination path is empty.");
    return false;
  }
  QImage img = decryptImage(vaultFilePath);
  if (img.isNull()) {
    return false;
  }

  QString fmt = QFileInfo(target).suffix().toUpper();
  if (fmt.isEmpty()) {
    fmt = QStringLiteral("PNG");
  }

  QByteArray encoded;
  QBuffer buf(&encoded);
  if (!buf.open(QIODevice::WriteOnly) ||
      !img.save(&buf, fmt.toLatin1().constData())) {
    secureZeroBytes(encoded);
    emit vaultError("Failed to encode decrypted image.");
    return false;
  }

  QDir().mkpath(QFileInfo(target).absolutePath());
  const bool ok = writeSecretFile(target, encoded);
  secureZeroBytes(encoded);
  if (!ok) {
    emit vaultError("Failed to write decrypted image.");
  }
  return ok;
}

bool VaultManager::deleteVaultItem(const QString &vaultFilePath) {
  if (m_unlocked) {
    touchActivity();
  }
  QFileInfo fi(vaultFilePath);
  QFileInfo rootFi(m_vaultDir);
  QString rootCanonical = rootFi.canonicalFilePath();
  QString fileCanonical = fi.canonicalFilePath();
  if (rootCanonical.isEmpty() || fileCanonical.isEmpty())
    return false;
  if (!rootCanonical.endsWith('/')) {
    rootCanonical += '/';
  }
  if (!fileCanonical.startsWith(rootCanonical) ||
      !fileCanonical.endsWith(QStringLiteral(".rovault"),
                              Qt::CaseInsensitive)) {
    return false;
  }
  bool ok = QFile::remove(fileCanonical);
  if (ok)
    emit vaultChanged();
  return ok;
}

QVector<VaultItem> VaultManager::listVaultItems() {
  if (m_unlocked) {
    touchActivity();
  }
  QVector<VaultItem> items;
  if (m_vaultDir.isEmpty()) {
    return items;
  }
  QDir dir(m_vaultDir);
  if (!dir.exists()) {
    return items;
  }
  const QStringList files =
      dir.entryList(QStringList() << "*.rovault", QDir::Files, QDir::Time);

  for (const QString &fname : files) {
    const QString p = dir.absoluteFilePath(fname);
    const QFileInfo fi(p);

    QFile f(p);
    if (!f.open(QIODevice::ReadOnly)) {
      continue;
    }
    const QByteArray magic = f.read(kMagicSize);
    qint64 metaOffset = 0;
    if (magic == QByteArray(kMagicV2, kMagicSize) && fi.size() >= kV2MinSize) {
      metaOffset = kV2MetaOffset;
    } else if (magic == QByteArray(kMagicV1, kMagicSize) &&
               fi.size() >= kV1MetaOffset + 4) {
      metaOffset = kV1MetaOffset; // legacy, shown until migrated on unlock
    } else {
      continue;
    }

    VaultItem it;
    it.id = fi.baseName();
    it.vaultFilePath = p;
    it.fileSize = fi.size();
    it.encryptedAt = fi.lastModified();
    it.originalFileName = fi.fileName();

    if (f.seek(metaOffset)) {
      const QByteArray lenRaw = f.read(4);
      if (lenRaw.size() == 4) {
        const quint32 metaLen = qFromLittleEndian<quint32>(lenRaw.constData());
        if (metaLen > 0 && metaLen < kMaxMetaLen) {
          const QByteArray metaJson = f.read(static_cast<qint64>(metaLen));
          if (metaJson.size() == static_cast<qsizetype>(metaLen)) {
            const QJsonObject obj = QJsonDocument::fromJson(metaJson).object();
            it.originalFileName =
                obj[QStringLiteral("originalName")].toString(fi.fileName());
          }
        }
      }
    }
    f.close();
    items.append(it);
  }
  return items;
}

QVariantList VaultManager::listVaultItemsVariant() {
  const QVector<VaultItem> items = listVaultItems();
  QVariantList result;
  result.reserve(items.size());
  for (const VaultItem &item : items) {
    QVariantMap entry;
    entry.insert(QStringLiteral("id"), item.id);
    entry.insert(QStringLiteral("originalFileName"), item.originalFileName);
    entry.insert(QStringLiteral("vaultFilePath"), item.vaultFilePath);
    entry.insert(QStringLiteral("fileSize"), item.fileSize);
    entry.insert(QStringLiteral("encryptedAt"), item.encryptedAt);
    entry.insert(QStringLiteral("previewDataUrl"), item.previewDataUrl);
    result.append(entry);
  }
  return result;
}

} // namespace ro_screenshot
