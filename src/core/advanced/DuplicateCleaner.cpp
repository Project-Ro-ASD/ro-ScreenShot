#include "DuplicateCleaner.hpp"
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QSet>
#include <algorithm>

namespace ro_screenshot {

DuplicateCleaner::DuplicateCleaner(QObject *parent) : QObject(parent) {}

QVector<DuplicateGroup>
DuplicateCleaner::findDuplicates(const QStringList &filePaths, int tolerance) {
  struct ImageHash {
    QString path;
    quint64 hash;
    qint64 size;
    qint64 pixelCount;
  };
  QVector<ImageHash> hashes;
  QSet<QString> seenCanonical;
  hashes.reserve(filePaths.size());

  for (const QString &p : filePaths) {
    QFileInfo fi(p);
    if (!fi.exists() || fi.isSymLink())
      continue;
    const QString canonical = fi.canonicalFilePath();
    if (canonical.isEmpty() || seenCanonical.contains(canonical))
      continue;
    QImage img(canonical);
    if (img.isNull())
      continue;
    seenCanonical.insert(canonical);
    const quint64 h = PerceptualHashEngine::computeDHash(img);
    const qint64 pixels =
        static_cast<qint64>(img.width()) * static_cast<qint64>(img.height());
    hashes.append({p, h, fi.size(), pixels});
  }

  // Deterministic ordering: prefer highest resolution, then largest file size;
  // stable_sort preserves input order when resolution and file size tie.
  std::stable_sort(hashes.begin(), hashes.end(),
                   [](const ImageHash &a, const ImageHash &b) {
                     if (a.pixelCount != b.pixelCount)
                       return a.pixelCount > b.pixelCount;
                     return a.size > b.size;
                   });

  QVector<DuplicateGroup> groups;
  QSet<QString> processed;

  for (qsizetype i = 0; i < hashes.size(); ++i) {
    if (processed.contains(hashes[i].path))
      continue;

    DuplicateGroup grp;
    grp.primaryFilePath = hashes[i].path;
    grp.hash = hashes[i].hash;

    for (qsizetype j = i + 1; j < hashes.size(); ++j) {
      if (processed.contains(hashes[j].path))
        continue;

      if (PerceptualHashEngine::areDuplicates(hashes[i].hash, hashes[j].hash,
                                              tolerance)) {
        grp.duplicateFilePaths.append(hashes[j].path);
        grp.totalReclaimableBytes += hashes[j].size;
        processed.insert(hashes[j].path);
      }
    }

    if (!grp.duplicateFilePaths.isEmpty()) {
      processed.insert(hashes[i].path);
      groups.append(grp);
    }
  }

  return groups;
}

qint64 DuplicateCleaner::cleanDuplicates(const QVector<DuplicateGroup> &groups,
                                         bool moveToTrash) {
  qint64 freed = 0;
  for (const auto &g : groups) {
    const QString primaryCanonical =
        QFileInfo(g.primaryFilePath).canonicalFilePath();
    for (const QString &dup : g.duplicateFilePaths) {
      QFileInfo fi(dup);
      const QString dupCanonical = fi.canonicalFilePath();
      if (dupCanonical.isEmpty() || dupCanonical == primaryCanonical) {
        continue;
      }
      qint64 sz = fi.size();
      bool ok = false;
      if (moveToTrash) {
        ok = QFile::moveToTrash(dup);
      } else {
        ok = QFile::remove(dup);
      }
      if (ok) {
        freed += sz;
      }
    }
  }
  return freed;
}

} // namespace ro_screenshot
