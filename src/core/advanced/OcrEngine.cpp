#include "OcrEngine.hpp"
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>

namespace ro_screenshot {

namespace {

bool isValidLanguageCode(const QString &lang) {
  static const QRegularExpression langRegex(
      QStringLiteral(R"(^[a-zA-Z0-9_+]+$)"));
  return langRegex.match(lang).hasMatch();
}

bool isMissingLanguagePackError(const QString &stderrText) {
  return stderrText.contains(QStringLiteral("Failed loading language"),
                             Qt::CaseInsensitive) ||
         stderrText.contains(QStringLiteral("couldn't load any languages"),
                             Qt::CaseInsensitive) ||
         stderrText.contains(QStringLiteral("Error opening data file"),
                             Qt::CaseInsensitive) ||
         stderrText.contains(QStringLiteral(".traineddata"),
                             Qt::CaseInsensitive);
}

struct TesseractRunResult {
  bool timedOut{false};
  bool failedToStart{false};
  int exitCode{-1};
  QProcess::ExitStatus exitStatus{QProcess::CrashExit};
  QString stdoutText;
  QString stderrText;
};

TesseractRunResult runTesseractTsv(const QString &tesseractPath,
                                   const QString &imagePath,
                                   const QString &lang) {
  TesseractRunResult run;
  QProcess process;
  process.start(tesseractPath,
                QStringList{imagePath, QStringLiteral("stdout"),
                            QStringLiteral("-l"), lang, QStringLiteral("tsv")});

  if (!process.waitForFinished(10000)) {
    if (process.state() != QProcess::NotRunning) {
      process.kill();
      process.waitForFinished(1000);
    }
    run.timedOut = (process.error() == QProcess::Timedout);
    run.failedToStart = (process.error() == QProcess::FailedToStart);
    run.stderrText =
        QString::fromUtf8(process.readAllStandardError()).trimmed();
    if (run.stderrText.isEmpty()) {
      run.stderrText = process.errorString().trimmed();
    }
    return run;
  }

  run.exitCode = process.exitCode();
  run.exitStatus = process.exitStatus();
  run.stdoutText = QString::fromUtf8(process.readAllStandardOutput());
  run.stderrText = QString::fromUtf8(process.readAllStandardError()).trimmed();
  return run;
}

struct TsvLineKey {
  int pageNum{0};
  int blockNum{0};
  int parNum{0};
  int lineNum{0};

  bool operator<(const TsvLineKey &other) const {
    return std::tie(pageNum, blockNum, parNum, lineNum) <
           std::tie(other.pageNum, other.blockNum, other.parNum, other.lineNum);
  }
};

} // namespace

OcrEngine::OcrEngine(QObject *parent) : QObject(parent) {}

bool OcrEngine::isAvailable() const {
  return !QStandardPaths::findExecutable(QStringLiteral("tesseract")).isEmpty();
}

QString OcrEngine::defaultLanguage() const { return m_language; }

void OcrEngine::setDefaultLanguage(const QString &lang) {
  if (isValidLanguageCode(lang)) {
    m_language = lang;
  }
}

QStringList OcrEngine::availableLanguages() const {
  QStringList langs;
  const QString tesseract =
      QStandardPaths::findExecutable(QStringLiteral("tesseract"));
  if (tesseract.isEmpty()) {
    return {QStringLiteral("eng"), QStringLiteral("tur"), QStringLiteral("deu"),
            QStringLiteral("spa")};
  }

  QProcess process;
  process.start(tesseract, QStringList{QStringLiteral("--list-langs")});
  if (!process.waitForFinished(3000)) {
    process.kill();
    process.waitForFinished(1000);
  } else if (process.exitStatus() == QProcess::NormalExit &&
             process.exitCode() == 0) {
    const QString output = QString::fromUtf8(process.readAllStandardOutput());
    const QStringList lines =
        output.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString &line : lines) {
      const QString trimmed = line.trimmed();
      if (trimmed.isEmpty() ||
          trimmed.startsWith(QStringLiteral("List of available languages"),
                             Qt::CaseInsensitive)) {
        continue;
      }
      langs.append(trimmed);
    }
  }

  if (langs.isEmpty()) {
    langs = {QStringLiteral("eng"), QStringLiteral("tur")};
  }
  return langs;
}

OcrResult OcrEngine::parseTsv(const QString &tsvOutput,
                              const QString &language) {
  OcrResult result;
  result.language = language;

  std::map<TsvLineKey, QStringList> linesByKey;
  const QStringList rawLines = tsvOutput.split(QLatin1Char('\n'));

  for (const QString &rawLine : rawLines) {
    QString line = rawLine;
    if (line.endsWith(QLatin1Char('\r'))) {
      line.chop(1);
    }
    if (line.isEmpty()) {
      continue;
    }

    const QStringList cols = line.split(QLatin1Char('\t'));
    if (cols.size() < 12) {
      continue;
    }

    bool levelOk = false;
    const int level = cols.at(0).toInt(&levelOk);
    if (!levelOk || level != 5) {
      continue;
    }

    const QString text =
        ((cols.size() == 12) ? cols.at(11)
                             : cols.mid(11).join(QLatin1Char('\t')))
            .trimmed();
    if (text.isEmpty()) {
      continue;
    }

    bool pageOk = false;
    bool blockOk = false;
    bool parOk = false;
    bool lineOk = false;
    const int pageNum = cols.at(1).toInt(&pageOk);
    const int blockNum = cols.at(2).toInt(&blockOk);
    const int parNum = cols.at(3).toInt(&parOk);
    const int lineNum = cols.at(4).toInt(&lineOk);
    if (!pageOk || !blockOk || !parOk || !lineOk) {
      continue;
    }

    bool leftOk = false;
    bool topOk = false;
    bool widthOk = false;
    bool heightOk = false;
    const int left = cols.at(6).toInt(&leftOk);
    const int top = cols.at(7).toInt(&topOk);
    const int width = cols.at(8).toInt(&widthOk);
    const int height = cols.at(9).toInt(&heightOk);
    if (!leftOk || !topOk || !widthOk || !heightOk) {
      continue;
    }

    bool confOk = false;
    const double rawConf = cols.at(10).toDouble(&confOk);
    const double confidence = (confOk && std::isfinite(rawConf))
                                  ? std::clamp(rawConf / 100.0, 0.0, 1.0)
                                  : 0.0;

    OcrTextBlock block;
    block.text = text;
    block.boundingBox =
        QRect(left, top, std::max(0, width), std::max(0, height));
    block.confidence = confidence;
    result.blocks.append(block);

    linesByKey[TsvLineKey{pageNum, blockNum, parNum, lineNum}].append(text);
  }

  QString assembled;
  bool hasPrev = false;
  TsvLineKey prevKey{};
  for (const auto &[key, words] : linesByKey) {
    if (words.isEmpty()) {
      continue;
    }
    if (hasPrev) {
      if (key.pageNum != prevKey.pageNum || key.blockNum != prevKey.blockNum ||
          key.parNum != prevKey.parNum) {
        assembled.append(QStringLiteral("\n\n"));
      } else {
        assembled.append(QLatin1Char('\n'));
      }
    }
    assembled.append(words.join(QLatin1Char(' ')));
    prevKey = key;
    hasPrev = true;
  }

  result.fullText = assembled.trimmed();
  result.success = true;
  return result;
}

OcrResult OcrEngine::recognize(const QImage &image, const QString &language) {
  OcrResult result;
  if (image.isNull()) {
    result.errorMessage = tr("Tanınacak görsel bulunamadı.");
    return result;
  }

  const QString requestedLang = language.isEmpty() ? m_language : language;
  if (!isValidLanguageCode(requestedLang)) {
    result.errorMessage = tr("Geçersiz OCR dil kodu.");
    return result;
  }
  result.language = requestedLang;

  const QString tesseract =
      QStandardPaths::findExecutable(QStringLiteral("tesseract"));
  if (tesseract.isEmpty()) {
    result.errorMessage = tr("Tesseract OCR sistemi sistemde kurulu değil.");
    return result;
  }

  QTemporaryFile tempImg;
  tempImg.setFileTemplate(QDir::tempPath() +
                          QStringLiteral("/ro_ocr_XXXXXX.png"));
  if (!tempImg.open()) {
    result.errorMessage = tr("Geçici dosya oluşturulamadı.");
    return result;
  }
  const QString tempPath = tempImg.fileName();
  tempImg.close();

  if (!image.save(tempPath, "PNG")) {
    QFile::remove(tempPath);
    result.errorMessage = tr("Görsel geçici dosyaya yazılamadı.");
    return result;
  }

  QString effectiveLang = requestedLang;
  TesseractRunResult run = runTesseractTsv(tesseract, tempPath, effectiveLang);

  const QString fallbackLang = QStringLiteral("eng");
  const bool runFailed = run.timedOut || run.failedToStart ||
                         run.exitStatus != QProcess::NormalExit ||
                         run.exitCode != 0;
  const bool canFallbackToEng =
      effectiveLang != fallbackLang && !run.timedOut && !run.failedToStart &&
      isMissingLanguagePackError(run.stderrText) &&
      (runFailed || run.stdoutText.trimmed().isEmpty());

  if (canFallbackToEng) {
    effectiveLang = fallbackLang;
    result.language = effectiveLang;
    run = runTesseractTsv(tesseract, tempPath, effectiveLang);
  }

  QFile::remove(tempPath);

  if (run.timedOut) {
    result.errorMessage = tr("OCR işlemi zaman aşımına uğradı.");
    return result;
  }

  if (run.failedToStart) {
    result.errorMessage = run.stderrText.isEmpty()
                              ? tr("Tesseract OCR başlatılamadı.")
                              : run.stderrText;
    return result;
  }

  if (run.exitStatus != QProcess::NormalExit || run.exitCode != 0) {
    result.errorMessage = run.stderrText.isEmpty()
                              ? tr("OCR işlemi başarısız oldu.")
                              : run.stderrText;
    return result;
  }

  return parseTsv(run.stdoutText, effectiveLang);
}

OcrResult OcrEngine::recognizeRegion(const QImage &image, const QRect &region,
                                     const QString &language) {
  OcrResult result;
  if (image.isNull()) {
    result.errorMessage = tr("Tanınacak görsel bulunamadı.");
    return result;
  }
  if (!region.isValid() || region.isEmpty()) {
    result.errorMessage = tr("Geçersiz OCR bölgesi.");
    return result;
  }
  const QRect clipped = region.intersected(image.rect());
  if (!clipped.isValid() || clipped.isEmpty()) {
    result.errorMessage = tr("OCR bölgesi görsel sınırları dışında.");
    return result;
  }
  result = recognize(image.copy(clipped), language);
  if (result.success && !clipped.topLeft().isNull()) {
    for (OcrTextBlock &block : result.blocks) {
      block.boundingBox.translate(clipped.topLeft());
    }
  }
  return result;
}

} // namespace ro_screenshot
