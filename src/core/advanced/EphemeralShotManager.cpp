#include "EphemeralShotManager.hpp"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <algorithm>
#include <limits>

namespace ro_screenshot {

EphemeralShotManager::EphemeralShotManager(QObject *parent,
                                           const QString &storagePath)
    : QObject(parent), m_customStoragePath(storagePath) {
  loadRecords();
  checkAndPurgeExpired();

  m_purgeTimer = new QTimer(this);
  connect(m_purgeTimer, &QTimer::timeout, this,
          &EphemeralShotManager::handlePurgeTick);
  m_purgeTimer->start(10000); // Check every 10 seconds
}

QString EphemeralShotManager::canonicalKey(const QString &filePath) {
  if (filePath.isEmpty()) {
    return {};
  }
  const QFileInfo fi(filePath);
  const QString canonical = fi.canonicalFilePath();
  if (!canonical.isEmpty()) {
    return canonical;
  }
  const QString parentCanonical =
      QFileInfo(fi.absolutePath()).canonicalFilePath();
  if (!parentCanonical.isEmpty()) {
    return QDir::cleanPath(parentCanonical + QLatin1Char('/') + fi.fileName());
  }
  return QDir::cleanPath(fi.absoluteFilePath());
}

QString EphemeralShotManager::storageFilePath() const {
  if (!m_customStoragePath.isEmpty()) {
    return m_customStoragePath;
  }
  QString base =
      QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
  if (base.isEmpty()) {
    base = QDir::homePath() + QStringLiteral("/.local/share/ro-screenshot");
  }
  return base + QStringLiteral("/ephemeral.json");
}

void EphemeralShotManager::loadRecords() {
  const QString path = storageFilePath();
  if (path.isEmpty()) {
    return;
  }
  QFile file(path);
  if (!file.exists() || !file.open(QIODevice::ReadOnly)) {
    return;
  }

  const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
  file.close();
  if (!doc.isObject()) {
    return;
  }

  const QJsonArray arr =
      doc.object().value(QStringLiteral("records")).toArray();
  bool dirty = false;
  for (const QJsonValue &val : arr) {
    if (!val.isObject()) {
      dirty = true;
      continue;
    }
    const QJsonObject obj = val.toObject();
    const QString rawPath = obj.value(QStringLiteral("filePath")).toString();
    const QString expireStr = obj.value(QStringLiteral("expireAt")).toString();
    const int ttl = obj.value(QStringLiteral("ttlSeconds")).toInt(3600);

    QDateTime expireAt = QDateTime::fromString(expireStr, Qt::ISODateWithMs);
    if (!expireAt.isValid()) {
      expireAt = QDateTime::fromString(expireStr, Qt::ISODate);
    }
    if (rawPath.isEmpty() || !expireAt.isValid()) {
      dirty = true;
      continue;
    }

    const QString key = canonicalKey(rawPath);
    if (key.isEmpty()) {
      dirty = true;
      continue;
    }

    const QFileInfo fi(key);
    if (!fi.exists() && !fi.isSymLink()) {
      dirty = true;
      continue;
    }
    if (fi.isSymLink() || !fi.isFile()) {
      dirty = true;
      continue;
    }

    if (key != rawPath) {
      dirty = true;
    }

    EphemeralRecord rec;
    rec.filePath = key;
    rec.expireAt = expireAt.toUTC();
    rec.ttlSeconds = std::max(1, ttl);

    const auto existing = m_records.constFind(key);
    if (existing == m_records.constEnd() ||
        rec.expireAt < existing.value().expireAt) {
      m_records.insert(key, rec);
    }
  }

  if (dirty) {
    saveRecords();
  }
}

void EphemeralShotManager::saveRecords() const {
  const QString path = storageFilePath();
  if (path.isEmpty()) {
    return;
  }
  QDir().mkpath(QFileInfo(path).absolutePath());

  QJsonArray arr;
  for (auto it = m_records.cbegin(); it != m_records.cend(); ++it) {
    QJsonObject obj;
    obj[QStringLiteral("filePath")] = it.value().filePath;
    obj[QStringLiteral("expireAt")] =
        it.value().expireAt.toUTC().toString(Qt::ISODateWithMs);
    obj[QStringLiteral("ttlSeconds")] = it.value().ttlSeconds;
    arr.append(obj);
  }

  QJsonObject root;
  root[QStringLiteral("version")] = 1;
  root[QStringLiteral("records")] = arr;

  QSaveFile file(path);
  if (!file.open(QIODevice::WriteOnly)) {
    return;
  }
  file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
  const QByteArray payload = QJsonDocument(root).toJson(QJsonDocument::Compact);
  if (file.write(payload) != payload.size()) {
    file.cancelWriting();
    return;
  }
  file.commit();
}

int EphemeralShotManager::activeEphemeralCount() const {
  return static_cast<int>(m_records.size());
}

void EphemeralShotManager::registerEphemeralFile(const QString &filePath,
                                                 int ttlSeconds) {
  if (filePath.isEmpty() || ttlSeconds <= 0)
    return;

  const QFileInfo fi(filePath);
  if (!fi.exists() || fi.isSymLink() || !fi.isFile())
    return;

  const QString key = canonicalKey(filePath);
  if (key.isEmpty())
    return;

  EphemeralRecord rec;
  rec.filePath = key;
  rec.ttlSeconds = ttlSeconds;
  rec.expireAt = QDateTime::currentDateTimeUtc().addSecs(ttlSeconds);

  m_records.insert(key, rec);
  saveRecords();
  emit recordsChanged();
}

void EphemeralShotManager::cancelEphemeral(const QString &filePath) {
  const QString key = canonicalKey(filePath);
  bool removed = (!key.isEmpty() && m_records.remove(key) > 0);
  if (!removed && !filePath.isEmpty() && key != filePath) {
    removed = (m_records.remove(filePath) > 0);
  }
  if (removed) {
    saveRecords();
    emit recordsChanged();
  }
}

bool EphemeralShotManager::isEphemeral(const QString &filePath) const {
  const QString key = canonicalKey(filePath);
  return (!key.isEmpty() && m_records.contains(key)) ||
         m_records.contains(filePath);
}

int EphemeralShotManager::remainingSeconds(const QString &filePath) const {
  const QString key = canonicalKey(filePath);
  auto it = !key.isEmpty() ? m_records.constFind(key) : m_records.constEnd();
  if (it == m_records.constEnd()) {
    it = m_records.constFind(filePath);
  }
  if (it == m_records.constEnd())
    return -1;
  const qint64 diff =
      QDateTime::currentDateTimeUtc().secsTo(it.value().expireAt);
  const qint64 clamped =
      std::clamp<qint64>(diff, 0, std::numeric_limits<int>::max());
  return static_cast<int>(clamped);
}

void EphemeralShotManager::handlePurgeTick() { checkAndPurgeExpired(); }

void EphemeralShotManager::checkAndPurgeExpired() {
  const QDateTime now = QDateTime::currentDateTimeUtc();
  QStringList toDelete;

  for (auto it = m_records.cbegin(); it != m_records.cend(); ++it) {
    if (it.value().expireAt <= now) {
      toDelete.append(it.key());
    }
  }

  bool recordsModified = false;
  for (const QString &path : toDelete) {
    const QFileInfo fi(path);
    if (!fi.exists() && !fi.isSymLink()) {
      // File already removed externally; drop stale record cleanly
      m_records.remove(path);
      recordsModified = true;
      continue;
    }
    if (fi.isSymLink() || !fi.isFile()) {
      // Refuse to overwrite/delete symlinks or directories
      m_records.remove(path);
      recordsModified = true;
      continue;
    }

    // Secure overwrite over entire file size in 64KB chunks before deletion
    QFile f(path);
    if (f.open(QIODevice::ReadWrite)) {
      const qint64 size = f.size();
      constexpr qint64 kChunkSize = 65536;
      const qsizetype bufLen =
          static_cast<qsizetype>(std::min<qint64>(size, kChunkSize));
      QByteArray zeros(bufLen, '\0');
      qint64 remaining = size;
      while (remaining > 0) {
        const qint64 toWrite =
            std::min<qint64>(remaining, static_cast<qint64>(zeros.size()));
        const qint64 written = f.write(zeros.constData(), toWrite);
        if (written <= 0) {
          break;
        }
        remaining -= written;
      }
      f.flush();
      f.close();
    }

    if (QFile::remove(path)) {
      m_records.remove(path);
      recordsModified = true;
      emit filePurged(path);
    }
  }

  if (recordsModified) {
    saveRecords();
    emit recordsChanged();
  }
}

} // namespace ro_screenshot
