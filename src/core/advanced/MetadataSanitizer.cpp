#include "MetadataSanitizer.hpp"
#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QImageWriter>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>
#include <algorithm>

namespace ro_screenshot {

namespace {
bool commitTempFileAtomically(const QString &tmpPath, const QString &destPath) {
  QFile in(tmpPath);
  if (!in.open(QIODevice::ReadOnly) || in.size() <= 0) {
    return false;
  }

  QSaveFile out(destPath);
  if (!out.open(QIODevice::WriteOnly)) {
    return false;
  }

  const QFileDevice::Permissions existingPerms =
      QFileInfo(destPath).permissions();
  if (existingPerms != QFileDevice::Permissions()) {
    out.setPermissions(existingPerms);
  }

  constexpr qint64 kChunkSize = 65536;
  QByteArray buf;
  buf.resize(static_cast<qsizetype>(kChunkSize));
  while (!in.atEnd()) {
    const qint64 n = in.read(buf.data(), kChunkSize);
    if (n < 0) {
      out.cancelWriting();
      return false;
    }
    if (n == 0) {
      break;
    }
    if (out.write(buf.constData(), n) != n) {
      out.cancelWriting();
      return false;
    }
  }
  in.close();
  return out.commit();
}
} // namespace

MetadataSanitizer::MetadataSanitizer(QObject *parent) : QObject(parent) {}

bool MetadataSanitizer::sanitizeFile(const QString &sourcePath,
                                     const QString &destPath) {
  QImage img;
  QImageReader reader(sourcePath);
  reader.setAutoTransform(true);
  if (!reader.read(&img) || img.isNull()) {
    return false;
  }

  for (const QString &key : img.textKeys()) {
    img.setText(key, QString());
  }

  const QString target = destPath.isEmpty() ? sourcePath : destPath;
  if (target.trimmed().isEmpty()) {
    return false;
  }
  QString fmt = QFileInfo(target).suffix().toUpper();
  if (fmt.isEmpty())
    fmt = QFileInfo(sourcePath).suffix().toUpper();
  if (fmt.isEmpty())
    fmt = QStringLiteral("PNG");

  QDir().mkpath(QFileInfo(target).absolutePath());
  QSaveFile out(target);
  if (!out.open(QIODevice::WriteOnly)) {
    return false;
  }
  QImageWriter writer(&out, fmt.toLatin1());
  writer.setQuality(95);
  if (!writer.write(img)) {
    out.cancelWriting();
    return false;
  }
  return out.commit();
}

QByteArray MetadataSanitizer::sanitizeBytes(const QByteArray &rawImageData,
                                            const QString &format) {
  QBuffer inBuf;
  inBuf.setData(rawImageData);
  if (!inBuf.open(QIODevice::ReadOnly)) {
    return {};
  }

  QImage img;
  QImageReader reader(&inBuf, format.toLatin1());
  reader.setAutoTransform(true);
  if (!reader.read(&img) || img.isNull()) {
    return {};
  }

  for (const QString &key : img.textKeys()) {
    img.setText(key, QString());
  }

  QByteArray outData;
  QBuffer buffer(&outData);
  if (!buffer.open(QIODevice::WriteOnly)) {
    return {};
  }
  QImageWriter writer(&buffer, format.toLatin1().constData());
  writer.setQuality(95);
  if (writer.write(img)) {
    return outData;
  }
  return {};
}

CompressionStats MetadataSanitizer::optimizeLossless(const QString &filePath,
                                                     int compressionLevel) {
  CompressionStats stats;
  QFileInfo fi(filePath);
  if (!fi.exists() || fi.isSymLink() || !fi.isFile()) {
    stats.errorMessage = QStringLiteral("File does not exist.");
    return stats;
  }

  stats.originalBytes = fi.size();

  const int clampedLevel = std::clamp(compressionLevel, 0, 9);
  const QString suffix = fi.suffix().toLower();
  const QString absPath = fi.absoluteFilePath();
  const QString uniqueId = QUuid::createUuid().toString(QUuid::Id128);
  const QString tmpPath =
      fi.absolutePath() +
      QStringLiteral("/.ro_opt_%1.%2")
          .arg(uniqueId, suffix.isEmpty() ? QStringLiteral("tmp") : suffix);
  bool ok = false;
  bool usedTemp = false;

  auto runTool = [](const QString &exe, const QStringList &args) -> bool {
    QProcess proc;
    proc.start(exe, args);
    if (!proc.waitForFinished(10000)) {
      proc.kill();
      proc.waitForFinished(1000);
      return false;
    }
    return proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0;
  };

  auto rewriteLosslessFallback = [&](const QString &targetPath,
                                     const QByteArray &fmt) -> bool {
    QImage img;
    QImageReader reader(targetPath);
    reader.setAutoTransform(true);
    if (!reader.read(&img) || img.isNull()) {
      return false;
    }
    for (const QString &key : img.textKeys()) {
      img.setText(key, QString());
    }

    QSaveFile out(targetPath);
    if (!out.open(QIODevice::WriteOnly)) {
      return false;
    }
    QImageWriter writer(&out, fmt);
    if (fmt == "PNG") {
      writer.setCompression(clampedLevel * 100 / 9);
    } else if (fmt == "WEBP") {
      // Quality 100 selects lossless mode in Qt's WebP writer plugin
      writer.setQuality(100);
    }
    if (!writer.write(img)) {
      out.cancelWriting();
      return false;
    }
    return out.commit();
  };

  if (suffix == QStringLiteral("png")) {
    QString oxipng = QStandardPaths::findExecutable(QStringLiteral("oxipng"));
    QString optipng = QStandardPaths::findExecutable(QStringLiteral("optipng"));
    if (!oxipng.isEmpty()) {
      ok = runTool(oxipng, {"-o", "4", "--strip", "all", "--out", tmpPath, "--",
                            absPath});
      usedTemp = true;
    } else if (!optipng.isEmpty()) {
      ok = runTool(optipng, {"-o7", "-strip", "all", "-out", tmpPath,
                             "-clobber", "--", absPath});
      usedTemp = true;
    } else {
      ok = rewriteLosslessFallback(absPath, QByteArrayLiteral("PNG"));
    }
  } else if (suffix == QStringLiteral("webp")) {
    QString cwebp = QStandardPaths::findExecutable(QStringLiteral("cwebp"));
    if (!cwebp.isEmpty()) {
      ok = runTool(cwebp,
                   {"-lossless", "-q", "100", "--", absPath, "-o", tmpPath});
      usedTemp = true;
    } else {
      ok = rewriteLosslessFallback(absPath, QByteArrayLiteral("WEBP"));
    }
  } else {
    ok = sanitizeFile(absPath, absPath);
  }

  if (usedTemp) {
    if (ok && QFileInfo::exists(tmpPath)) {
      ok = commitTempFileAtomically(tmpPath, absPath);
    } else {
      ok = false;
    }
    if (QFileInfo::exists(tmpPath)) {
      QFile::remove(tmpPath);
    }
  }

  if (!ok) {
    stats.success = false;
    stats.errorMessage = QStringLiteral("Lossless optimization failed.");
    return stats;
  }

  QFileInfo newFi(absPath);
  stats.optimizedBytes = newFi.size();
  stats.success = true;
  if (stats.originalBytes > 0) {
    stats.reductionPercent =
        (static_cast<double>(stats.originalBytes - stats.optimizedBytes) /
         static_cast<double>(stats.originalBytes)) *
        100.0;
  }
  return stats;
}

} // namespace ro_screenshot
