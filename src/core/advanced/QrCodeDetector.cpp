#include "QrCodeDetector.hpp"
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <QUrl>
#include <QXmlStreamReader>
#include <algorithm>
#include <limits>

namespace ro_screenshot {

namespace {

QString unescapeWifiValue(QString value) {
  static const QRegularExpression unescapeRegex(
      QStringLiteral(R"(\\([;:,\"\\]))"));
  value.replace(unescapeRegex, QStringLiteral(R"(\1)"));
  return value;
}

QrScanResult buildScanResult(const QString &payload, const QRect &bounds) {
  QrScanResult result;
  result.found = true;
  result.text = payload;
  result.action = QrCodeDetector::parsePayload(payload);

  switch (result.action.actionType) {
  case QrActionType::OpenUrl:
    result.type = QStringLiteral("URL");
    break;
  case QrActionType::ConnectWifi:
    result.type = QStringLiteral("WIFI");
    break;
  case QrActionType::SaveVCard:
    result.type = QStringLiteral("VCARD");
    break;
  case QrActionType::CryptoAddress:
    result.type = QStringLiteral("CRYPTO");
    break;
  default:
    result.type = QStringLiteral("QR-Code");
    break;
  }

  result.boundingBox = bounds;
  return result;
}

QRect parsePolygonBounds(const QString &pointsAttr,
                         const QRect &fallbackBounds) {
  int minX = std::numeric_limits<int>::max();
  int minY = std::numeric_limits<int>::max();
  int maxX = std::numeric_limits<int>::min();
  int maxY = std::numeric_limits<int>::min();
  bool hasPoint = false;

  static const QRegularExpression whitespaceRegex(QStringLiteral(R"(\s+)"));
  const QStringList pairs =
      pointsAttr.split(whitespaceRegex, Qt::SkipEmptyParts);
  for (const QString &pair : pairs) {
    const qsizetype comma = pair.indexOf(QLatin1Char(','));
    if (comma <= 0 || comma >= pair.size() - 1) {
      continue;
    }
    bool okX = false;
    bool okY = false;
    const int x = pair.left(comma).toInt(&okX);
    const int y = pair.mid(comma + 1).toInt(&okY);
    if (!okX || !okY) {
      continue;
    }
    minX = std::min(minX, x);
    minY = std::min(minY, y);
    maxX = std::max(maxX, x);
    maxY = std::max(maxY, y);
    hasPoint = true;
  }

  if (!hasPoint) {
    return fallbackBounds;
  }

  const QRect rawRect(QPoint(minX, minY), QPoint(maxX, maxY));
  const QRect clipped = rawRect.intersected(fallbackBounds);
  return !clipped.isEmpty() ? clipped : rawRect;
}

QVector<QrScanResult> parseZbarXml(const QByteArray &xmlData,
                                   const QRect &fallbackBounds) {
  QVector<QrScanResult> results;
  if (xmlData.trimmed().isEmpty()) {
    return results;
  }

  QXmlStreamReader xml(xmlData);
  bool inSymbol = false;
  QRect currentBounds = fallbackBounds;
  QString currentPayload;
  bool hasData = false;

  while (!xml.atEnd()) {
    const auto token = xml.readNext();
    if (token == QXmlStreamReader::StartElement) {
      const QStringView name = xml.name();
      if (name == u"symbol") {
        inSymbol = true;
        currentBounds = fallbackBounds;
        currentPayload.clear();
        hasData = false;
      } else if (inSymbol && name == u"polygon") {
        const QString points = xml.attributes().value(u"points").toString();
        currentBounds = parsePolygonBounds(points, fallbackBounds);
      } else if (inSymbol && name == u"data") {
        const QString format = xml.attributes().value(u"format").toString();
        const QString text = xml.readElementText();
        if (format.compare(QLatin1String("base64"), Qt::CaseInsensitive) == 0) {
          currentPayload =
              QString::fromUtf8(QByteArray::fromBase64(text.toLatin1()));
        } else {
          currentPayload = text;
        }
        hasData = true;
      }
    } else if (token == QXmlStreamReader::EndElement) {
      if (inSymbol && xml.name() == u"symbol") {
        const QString trimmed = currentPayload.trimmed();
        if (hasData && !trimmed.isEmpty()) {
          results.append(buildScanResult(trimmed, currentBounds));
        }
        inSymbol = false;
      }
    }
  }

  if (xml.hasError()) {
    return {};
  }
  return results;
}

} // namespace

QrCodeDetector::QrCodeDetector(QObject *parent) : QObject(parent) {}

bool QrCodeDetector::isAvailable() const {
  return !QStandardPaths::findExecutable(QStringLiteral("zbarimg")).isEmpty();
}

QrSmartAction QrCodeDetector::parsePayload(const QString &raw) {
  QrSmartAction act;
  const QString trimmed = raw.trimmed();

  // 1. URL (validated with QUrl)
  if (trimmed.startsWith(QLatin1String("http://"), Qt::CaseInsensitive) ||
      trimmed.startsWith(QLatin1String("https://"), Qt::CaseInsensitive)) {
    const QUrl url(trimmed, QUrl::StrictMode);
    if (url.isValid() && !url.host().isEmpty() &&
        (url.scheme().compare(QLatin1String("http"), Qt::CaseInsensitive) ==
             0 ||
         url.scheme().compare(QLatin1String("https"), Qt::CaseInsensitive) ==
             0)) {
      act.actionType = QrActionType::OpenUrl;
      act.label = QStringLiteral("Tarayıcıda Aç");
      act.targetUrl = trimmed;
      return act;
    }
  }

  // 2. Wi-Fi (WIFI:S:MySSID;T:WPA;P:MyPassword;;)
  if (trimmed.startsWith(QLatin1String("WIFI:"), Qt::CaseInsensitive)) {
    act.actionType = QrActionType::ConnectWifi;
    act.label = QStringLiteral("Wi-Fi Ağına Bağlan");

    static const QRegularExpression ssidRegex(
        QStringLiteral(R"((?:^WIFI:|;)S:((?:\\.|[^;\\])+))"),
        QRegularExpression::CaseInsensitiveOption);
    const auto ssidMatch = ssidRegex.match(trimmed);
    if (ssidMatch.hasMatch())
      act.wifiSsid = unescapeWifiValue(ssidMatch.captured(1));

    static const QRegularExpression passRegex(
        QStringLiteral(R"((?:^WIFI:|;)P:((?:\\.|[^;\\])*))"),
        QRegularExpression::CaseInsensitiveOption);
    const auto passMatch = passRegex.match(trimmed);
    if (passMatch.hasMatch())
      act.wifiPassword = unescapeWifiValue(passMatch.captured(1));

    static const QRegularExpression typeRegex(
        QStringLiteral(R"((?:^WIFI:|;)T:((?:\\.|[^;\\])+))"),
        QRegularExpression::CaseInsensitiveOption);
    const auto typeMatch = typeRegex.match(trimmed);
    if (typeMatch.hasMatch())
      act.wifiAuthType = unescapeWifiValue(typeMatch.captured(1));

    return act;
  }

  // 3. vCard
  if (trimmed.contains(QLatin1String("BEGIN:VCARD"), Qt::CaseInsensitive)) {
    act.actionType = QrActionType::SaveVCard;
    act.label = QStringLiteral("Kişi Kartını Kaydet");

    static const QRegularExpression fnRegex(
        QStringLiteral(R"((?:^|\r|\n)FN(?:;[^:]*)?:([^\r\n]+)(?:\r|\n|$))"),
        QRegularExpression::CaseInsensitiveOption);
    const auto fnMatch = fnRegex.match(trimmed);
    if (fnMatch.hasMatch())
      act.vcardName = fnMatch.captured(1).trimmed();

    static const QRegularExpression telRegex(
        QStringLiteral(R"((?:^|\r|\n)TEL(?:;[^:]*)?:([^\r\n]+)(?:\r|\n|$))"),
        QRegularExpression::CaseInsensitiveOption);
    const auto telMatch = telRegex.match(trimmed);
    if (telMatch.hasMatch())
      act.vcardPhone = telMatch.captured(1).trimmed();

    static const QRegularExpression emailRegex(
        QStringLiteral(R"((?:^|\r|\n)EMAIL(?:;[^:]*)?:([^\r\n]+)(?:\r|\n|$))"),
        QRegularExpression::CaseInsensitiveOption);
    const auto emailMatch = emailRegex.match(trimmed);
    if (emailMatch.hasMatch())
      act.vcardEmail = emailMatch.captured(1).trimmed();

    return act;
  }

  // 4. Crypto Address (Bitcoin, Ethereum, Solana)
  static const QRegularExpression btcRegex(QStringLiteral(
      R"(^(?:(?i:bitcoin):)?(?:[13][a-km-zA-HJ-NP-Z1-9]{25,34}|(?i:bc1)[a-zA-Z0-9]{25,62})(?:\?[^\s]+)?$)"));
  static const QRegularExpression ethRegex(QStringLiteral(
      R"(^(?:(?i:ethereum):)?0[xX][0-9a-fA-F]{40}(?:@\d+)?(?:/[^\s]*)?(?:\?[^\s]+)?$)"));
  static const QRegularExpression solRegex(QStringLiteral(
      R"(^(?i:solana):[1-9A-HJ-NP-Za-km-z]{32,44}(?:\?[^\s]+)?$)"));

  if (btcRegex.match(trimmed).hasMatch() ||
      ethRegex.match(trimmed).hasMatch() ||
      solRegex.match(trimmed).hasMatch()) {
    act.actionType = QrActionType::CryptoAddress;
    act.label = QStringLiteral("Kripto Adresini Kopyala");
    act.cryptoAddress = trimmed;
    return act;
  }

  // Default: Plain Text copy
  act.actionType = QrActionType::CopyText;
  act.label = QStringLiteral("Panoya Kopyala");
  return act;
}

QrScanResult QrCodeDetector::scan(const QImage &image) {
  if (image.isNull()) {
    return {};
  }
  return scanWithZbar(image);
}

QrScanResult QrCodeDetector::scanRegion(const QImage &image,
                                        const QRect &region) {
  if (image.isNull() || !region.isValid() || region.isEmpty()) {
    return {};
  }
  const QRect clipped = region.intersected(image.rect());
  if (!clipped.isValid() || clipped.isEmpty()) {
    return {};
  }
  QrScanResult res = scan(image.copy(clipped));
  if (res.found && !clipped.topLeft().isNull()) {
    res.boundingBox.translate(clipped.topLeft());
  }
  return res;
}

QVector<QrScanResult> QrCodeDetector::scanAll(const QImage &image) {
  if (image.isNull()) {
    return {};
  }
  return scanAllWithZbar(image);
}

QrScanResult QrCodeDetector::scanWithZbar(const QImage &image) {
  const QVector<QrScanResult> results = scanAllWithZbar(image);
  if (!results.isEmpty()) {
    return results.first();
  }
  return {};
}

QVector<QrScanResult> QrCodeDetector::scanAllWithZbar(const QImage &image) {
  QVector<QrScanResult> results;
  const QString zbarimg =
      QStandardPaths::findExecutable(QStringLiteral("zbarimg"));
  if (zbarimg.isEmpty()) {
    return results;
  }

  QTemporaryFile tempImg;
  tempImg.setFileTemplate(QDir::tempPath() + "/ro_qr_XXXXXX.png");
  if (!tempImg.open()) {
    return results;
  }
  const QString tempPath = tempImg.fileName();
  tempImg.close();

  if (!image.save(tempPath, "PNG")) {
    QFile::remove(tempPath);
    return results;
  }

  const auto runZbar = [&zbarimg, &tempPath](const QStringList &flags,
                                             QByteArray *stdoutOut) -> bool {
    QProcess process;
    QStringList args = flags;
    args << tempPath;
    process.start(zbarimg, args);
    if (!process.waitForFinished(5000)) {
      process.kill();
      process.waitForFinished(1000);
      return false;
    }
    if (process.exitStatus() != QProcess::NormalExit ||
        process.exitCode() != 0) {
      return false;
    }
    *stdoutOut = process.readAllStandardOutput();
    return true;
  };

  QByteArray xmlOutput;
  if (runZbar({QStringLiteral("--xml"), QStringLiteral("-q")}, &xmlOutput)) {
    results = parseZbarXml(xmlOutput, image.rect());
    if (!results.isEmpty()) {
      QFile::remove(tempPath);
      return results;
    }
  }

  QByteArray rawOutput;
  const bool rawOk =
      runZbar({QStringLiteral("--raw"), QStringLiteral("-q")}, &rawOutput);
  QFile::remove(tempPath);
  if (!rawOk) {
    return results;
  }

  const QString output = QString::fromUtf8(rawOutput);
  const QStringList rawLines =
      output.split(QLatin1Char('\n'), Qt::SkipEmptyParts);

  QString vcardAccum;
  bool inVcard = false;

  for (const QString &rawLine : rawLines) {
    const QString line = rawLine.endsWith(QLatin1Char('\r'))
                             ? rawLine.left(rawLine.size() - 1)
                             : rawLine;
    const QString trimmed = line.trimmed();
    if (trimmed.isEmpty()) {
      continue;
    }

    if (inVcard) {
      vcardAccum += QLatin1Char('\n') + line;
      if (trimmed.compare(QLatin1String("END:VCARD"), Qt::CaseInsensitive) ==
          0) {
        results.append(buildScanResult(vcardAccum, image.rect()));
        vcardAccum.clear();
        inVcard = false;
      }
      continue;
    }

    if (trimmed.compare(QLatin1String("BEGIN:VCARD"), Qt::CaseInsensitive) ==
        0) {
      vcardAccum = line;
      inVcard = true;
      continue;
    }

    results.append(buildScanResult(trimmed, image.rect()));
  }

  if (inVcard && !vcardAccum.isEmpty()) {
    results.append(buildScanResult(vcardAccum, image.rect()));
  }

  return results;
}

} // namespace ro_screenshot
