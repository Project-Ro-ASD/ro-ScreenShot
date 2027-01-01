#include <QBuffer>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageAuthenticationCode>
#include <QPainter>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QtEndian>

#include "core/advanced/AccessibilityAnalyzer.hpp"
#include "core/advanced/DuplicateCleaner.hpp"
#include "core/advanced/EphemeralShotManager.hpp"
#include "core/advanced/ImageDiffEngine.hpp"
#include "core/advanced/LivePresentationOverlay.hpp"
#include "core/advanced/LiveTranslator.hpp"
#include "core/advanced/MetadataSanitizer.hpp"
#include "core/advanced/MockupFrameGenerator.hpp"
#include "core/advanced/OcrEngine.hpp"
#include "core/advanced/PaletteExtractor.hpp"
#include "core/advanced/PdfReportGenerator.hpp"
#include "core/advanced/PerceptualHashEngine.hpp"
#include "core/advanced/QrCodeDetector.hpp"
#include "core/advanced/ScreenRecorderEngine.hpp"
#include "core/advanced/ScrollingCaptureEngine.hpp"
#include "core/advanced/SensitiveDataDetector.hpp"
#include "core/advanced/SmartDimensionGuide.hpp"
#include "core/advanced/SmartWindowDetector.hpp"
#include "core/advanced/TableExtractor.hpp"
#include "core/advanced/VaultManager.hpp"
#include "core/library/AnnotationEngine.hpp"

using namespace ro_screenshot;

namespace {
QImage makePatternImage(int width, int height, bool inverted) {
  QImage img(width, height, QImage::Format_RGB32);
  img.fill(Qt::black);
  const int denom = std::max(1, width - 1);
  for (int y = 0; y < height; ++y) {
    const bool topHalf = y < (height / 2);
    const bool descending = inverted ? !topHalf : topHalf;
    for (int x = 0; x < width; ++x) {
      const int v =
          descending ? (255 - (x * 255) / denom) : ((x * 255) / denom);
      img.setPixelColor(x, y, QColor(v, v, v));
    }
  }
  return img;
}
} // namespace

class TestInnovations : public QObject {
  Q_OBJECT

  QTemporaryDir m_envDir;

private slots:
  void initTestCase();
  void testSensitiveDataDetection();
  void testMockupFrameGeneration();
  void testPaletteExtraction();
  void testSmartDimensionGuide();
  void testTableExtraction();
  void testVaultManager();
  void testVaultSecurity();
  void testVaultLegacyMigration();
  void testVaultPreviewAndSecureExport();
  void testEphemeralShotManager();
  void testEphemeralShotPersistenceAndOverduePurge();
  void testMetadataSanitization();
  void testMetadataSanitizeBytesCorruptedInput();
  void testPerceptualHashEngine();
  void testDuplicateCleaner();
  void testAccessibilityAndColorBlindness();
  void testAccessibilityPreservesAlphaChannel();
  void testOcrEngineParseTsv();
  void testPdfReportGenerator();
  void testImageDiffEngine();
  void testLiveTranslator();
  void testScrollingCaptureStitching();
  void testSmartWindowDetector();
  void testLivePresentationOverlay();
  void testQrCodeSmartActionParsing();
  void testScreenRecorderEngineProperties();
  void testAnnotationEngineInnovations();
};

void TestInnovations::initTestCase() {
  QVERIFY(m_envDir.isValid());
  QStandardPaths::setTestModeEnabled(true);
  const QString configDir = m_envDir.filePath(QStringLiteral("config"));
  const QString dataDir = m_envDir.filePath(QStringLiteral("data"));
  const QString cacheDir = m_envDir.filePath(QStringLiteral("cache"));
  QVERIFY(QDir().mkpath(configDir));
  QVERIFY(QDir().mkpath(dataDir));
  QVERIFY(QDir().mkpath(cacheDir));
  qputenv("XDG_CONFIG_HOME", configDir.toUtf8());
  qputenv("XDG_DATA_HOME", dataDir.toUtf8());
  qputenv("XDG_CACHE_HOME", cacheDir.toUtf8());
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, configDir);
  QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, configDir);
}

void TestInnovations::testSensitiveDataDetection() {
  // Test TCKN validation
  QVERIFY(!SensitiveDataDetector::validateTurkishId(
      "12345678901")); // Invalid checksum
  QVERIFY(!SensitiveDataDetector::validateTurkishId(
      "01234567890")); // Starts with 0

  // Known valid Turkish ID algorithm test
  // 10000000146 -> oddSum=1+0+0+0+1=2, evenSum=0+0+0+0=0, d10=(14-0)%10=4.
  // sum=1+0+0+0+0+0+0+0+1+4=6, d11=6%10=6.
  QVERIFY(SensitiveDataDetector::validateTurkishId("10000000146"));

  // Test Luhn Credit Card validation
  QVERIFY(SensitiveDataDetector::validateLuhnCreditCard(
      "4532015112830366")); // Valid Luhn
  QVERIFY(!SensitiveDataDetector::validateLuhnCreditCard(
      "4532015112830367")); // Invalid Luhn

  // Test sensitive data detection in text
  QString sampleText =
      "Kullanıcı TCKN: 10000000146, Email: emir@example.com, Tel: 0532 123 45 "
      "67, Token: ghp_123456789012345678901234567890123456";
  auto matches = SensitiveDataDetector::detect(sampleText);
  QVERIFY(matches.size() >= 3);
}

void TestInnovations::testMockupFrameGeneration() {
  QImage testImg(400, 300, QImage::Format_ARGB32);
  testImg.fill(QColor("#3B82F6"));

  MockupOptions opt;
  opt.preset = MockupPreset::Sunset;
  opt.padding = 32;
  opt.drawWindowControls = true;

  QImage framed = MockupFrameGenerator::generate(testImg, opt);
  QVERIFY(!framed.isNull());
  QCOMPARE(framed.width(), 400 + 64);
  QCOMPARE(framed.height(), 300 + 32 + 64);
}

void TestInnovations::testPaletteExtraction() {
  QImage testImg(100, 100, QImage::Format_ARGB32);
  testImg.fill(QColor("#10B981")); // Emerald

  auto palette = PaletteExtractor::extract(testImg, 4);
  QVERIFY(!palette.isEmpty());
  QVERIFY(palette[0].hex.startsWith("#"));
  QVERIFY(!palette[0].tailwindClass.isEmpty());

  QString css = PaletteExtractor::exportAsCssVariables(palette);
  QVERIFY(css.contains("--color-palette-1"));

  QString json = PaletteExtractor::exportAsJson(palette);
  QVERIFY(json.contains("dominancePercent"));
}

void TestInnovations::testSmartDimensionGuide() {
  QRect elA(10, 10, 100, 50);
  QRect elB(150, 10, 100, 50);

  auto m = SmartDimensionGuide::measure(elA, elB);
  QCOMPARE(m.marginRight, 40); // 150 - 110 = 40

  QSize screen(1920, 1080);
  auto mScreen = SmartDimensionGuide::measureAgainstScreen(elA, screen);
  QCOMPARE(mScreen.marginLeft, 10);
  QCOMPARE(mScreen.marginTop, 10);
}

void TestInnovations::testTableExtraction() {
  QString rawData = "Header 1\tHeader 2\nValue 1\tValue 2\nValue 3\tValue 4";
  ExtractedTable tbl = TableExtractor::extractFromText(rawData);
  QVERIFY(tbl.isValid);
  QCOMPARE(tbl.rowCount, 3);
  QCOMPARE(tbl.columnCount, 2);

  QString md = TableExtractor::toMarkdown(tbl);
  QVERIFY(md.contains("| Header 1 | Header 2 |"));

  QString csv = TableExtractor::toCsv(tbl);
  QVERIFY(csv.contains("Value 1,Value 2"));
}

void TestInnovations::testVaultManager() {
  QTemporaryDir tempDir;
  QVERIFY(tempDir.isValid());

  VaultManager vault;
  vault.setVaultDirectory(tempDir.path());

  QVERIFY(!vault.isUnlocked());
  QVERIFY(vault.setInitialPassword("SecretPass123!"));
  QVERIFY(vault.isUnlocked());

  // Create sample image and encrypt into vault
  QImage sample(100, 100, QImage::Format_RGB32);
  sample.fill(Qt::red);
  QString samplePath = tempDir.path() + "/sample.png";
  QVERIFY(sample.save(samplePath));

  QVERIFY(vault.encryptAndStoreImage(samplePath));
  QCOMPARE(vault.vaultItemCount(), 1);

  auto items = vault.listVaultItems();
  QCOMPARE(items.size(), 1);

  QImage decrypted = vault.decryptImage(items[0].vaultFilePath);
  QVERIFY(!decrypted.isNull());
  QCOMPARE(decrypted.size(), QSize(100, 100));

  // Test locking and wrong password
  vault.lock();
  QVERIFY(!vault.isUnlocked());
  QVERIFY(!vault.unlock("WrongPass"));
  QVERIFY(vault.unlock("SecretPass123!"));
  QVERIFY(vault.isUnlocked());
}

void TestInnovations::testVaultSecurity() {
  QTemporaryDir tempDir;
  QVERIFY(tempDir.isValid());
  VaultManager vault;
  vault.setVaultDirectory(tempDir.path());

  QVERIFY(!vault.setInitialPassword("short")); // < 8 characters
  QVERIFY(vault.setInitialPassword("CorrectHorse-Battery1"));
  QVERIFY(!vault.setInitialPassword("AnotherPassword99")); // no overwrite

  // Master key file must be the AES-GCM wrapped format, not the old verifier.
  QFile master(tempDir.path() + "/.vault_master.key");
  QVERIFY(master.open(QIODevice::ReadOnly));
  const QJsonObject mj = QJsonDocument::fromJson(master.readAll()).object();
  master.close();
  QCOMPARE(mj["version"].toInt(), 2);
  QVERIFY(mj["iterations"].toInt() >= 600000);
  QVERIFY(!mj.contains("verifier"));

  const QImage sample = makePatternImage(64, 64, false);
  const QString samplePath = tempDir.path() + "/secret.png";
  QVERIFY(sample.save(samplePath));
  QVERIFY(vault.encryptAndStoreImage(samplePath));
  const auto items = vault.listVaultItems();
  QCOMPARE(items.size(), 1);
  const QString vaultPath = items[0].vaultFilePath;
  QCOMPARE(items[0].originalFileName, QStringLiteral("secret.png"));

  // Ciphertext must not leak the PNG signature; two encryptions differ.
  QFile vf(vaultPath);
  QVERIFY(vf.open(QIODevice::ReadOnly));
  const QByteArray original = vf.readAll();
  vf.close();
  QVERIFY(original.startsWith("ROVAULT2"));
  QVERIFY(!original.contains("PNG"));
  QVERIFY(vault.encryptAndStoreImage(samplePath));
  QCOMPARE(vault.vaultItemCount(), 2);

  // Any flipped byte (nonce, metadata, ciphertext, tag) is rejected.
  const int sz = static_cast<int>(original.size());
  const QList<int> positions = {10, 26, 30, sz / 2, sz - 1};
  for (int pos : positions) {
    QByteArray tampered = original;
    tampered[pos] = static_cast<char>(tampered[pos] ^ 0x01);
    const QString tamperedPath = tempDir.path() + "/tampered.rovault";
    QFile tf(tamperedPath);
    QVERIFY(tf.open(QIODevice::WriteOnly));
    tf.write(tampered);
    tf.close();
    QVERIFY2(vault.decryptImage(tamperedPath).isNull(),
             qPrintable(QStringLiteral("tamper at %1 accepted").arg(pos)));
  }

  // Password change re-wraps the key only: existing items stay readable.
  QVERIFY(!vault.changePassword("WrongOldPassword", "NewPassword-123456"));
  QVERIFY(!vault.changePassword("CorrectHorse-Battery1", "tiny"));
  QVERIFY(vault.changePassword("CorrectHorse-Battery1", "NewPassword-123456"));
  QVERIFY(!vault.decryptImage(vaultPath).isNull());
  vault.lock();
  QVERIFY(vault.decryptImage(vaultPath).isNull()); // locked => no key
  QVERIFY(!vault.unlock("CorrectHorse-Battery1"));
  QVERIFY(vault.unlock("NewPassword-123456"));
  QCOMPARE(vault.decryptImage(vaultPath).size(), QSize(64, 64));
  QVERIFY(vault.decryptImage(vaultPath, "wrong").isNull());
}

void TestInnovations::testVaultLegacyMigration() {
  QTemporaryDir tempDir;
  QVERIFY(tempDir.isValid());
  const QString password = QStringLiteral("LegacyPassword-1");

  // Re-create the old ROVAULT1 layout (XOR stream, PBKDF2 10k) by hand.
  const auto legacyKey = [](const QString &pw, const QByteArray &salt) {
    const QByteArray pass = pw.toUtf8();
    QByteArray result = QMessageAuthenticationCode::hash(
        salt, pass, QCryptographicHash::Sha256);
    QByteArray u = result;
    for (int i = 1; i < 10000; ++i) {
      u = QMessageAuthenticationCode::hash(u, pass, QCryptographicHash::Sha256);
      for (int k = 0; k < result.size(); ++k)
        result[k] = static_cast<char>(result[k] ^ u[k]);
    }
    return result;
  };

  const QByteArray masterSalt(16, 'S');
  QJsonObject legacyMaster;
  legacyMaster["salt"] = QString::fromLatin1(masterSalt.toBase64());
  legacyMaster["verifier"] = QString::fromLatin1(
      QCryptographicHash::hash(legacyKey(password, masterSalt) + masterSalt,
                               QCryptographicHash::Sha256)
          .toBase64());
  QFile mf(tempDir.path() + "/.vault_master.key");
  QVERIFY(mf.open(QIODevice::WriteOnly));
  mf.write(QJsonDocument(legacyMaster).toJson());
  mf.close();

  QByteArray pngBytes;
  {
    QBuffer buf(&pngBytes);
    QVERIFY(buf.open(QIODevice::WriteOnly));
    QVERIFY(makePatternImage(40, 30, true).save(&buf, "PNG"));
  }
  const QByteArray salt(16, 'A');
  const QByteArray iv(16, 'B');
  const QByteArray key = legacyKey(password, salt);
  QByteArray cipher = pngBytes;
  quint64 counter = 0;
  for (int off = 0; off < cipher.size(); off += 32) {
    const quint64 le = qToLittleEndian(counter++);
    QByteArray block = iv;
    block.append(reinterpret_cast<const char *>(&le), sizeof(le));
    const QByteArray stream = QMessageAuthenticationCode::hash(
        block, key, QCryptographicHash::Sha256);
    for (int i = 0; i < 32 && off + i < cipher.size(); ++i)
      cipher[off + i] = static_cast<char>(cipher[off + i] ^ stream[i]);
  }
  const QByteArray hmac =
      QMessageAuthenticationCode::hash(cipher, key, QCryptographicHash::Sha256);
  const QByteArray meta = R"({"originalName":"old.png"})";
  const quint32 metaLe = qToLittleEndian(static_cast<quint32>(meta.size()));
  QFile lf(tempDir.path() + "/old_1_x.rovault");
  QVERIFY(lf.open(QIODevice::WriteOnly));
  lf.write("ROVAULT1");
  lf.write(salt);
  lf.write(iv);
  lf.write(hmac);
  lf.write(reinterpret_cast<const char *>(&metaLe), sizeof(metaLe));
  lf.write(meta);
  lf.write(cipher);
  lf.close();

  VaultManager vault;
  vault.setVaultDirectory(tempDir.path());
  QVERIFY(!vault.unlock("wrong-password-1"));
  QVERIFY(vault.unlock(password)); // verifies legacy password and migrates

  const auto items = vault.listVaultItems();
  QCOMPARE(items.size(), 1);
  QCOMPARE(items[0].originalFileName, QStringLiteral("old.png"));
  QVERIFY(!QFile::exists(tempDir.path() + "/old_1_x.rovault"));
  QCOMPARE(vault.decryptImage(items[0].vaultFilePath).size(), QSize(40, 30));

  QFile mf2(tempDir.path() + "/.vault_master.key");
  QVERIFY(mf2.open(QIODevice::ReadOnly));
  QCOMPARE(QJsonDocument::fromJson(mf2.readAll()).object()["version"].toInt(),
           2);
}

void TestInnovations::testEphemeralShotManager() {
  QTemporaryDir tempDir;
  QVERIFY(tempDir.isValid());

  QString testFile = tempDir.path() + "/ephemeral.png";
  QImage ephemeralImg(10, 10, QImage::Format_RGB32);
  ephemeralImg.fill(Qt::white);
  QVERIFY(ephemeralImg.save(testFile));

  EphemeralShotManager manager;
  manager.registerEphemeralFile(testFile, 1); // 1 sec TTL
  QVERIFY(manager.isEphemeral(testFile));
  QCOMPARE(manager.activeEphemeralCount(), 1);

  QTest::qWait(1200);
  manager.checkAndPurgeExpired();

  QVERIFY(!QFile::exists(testFile));
  QCOMPARE(manager.activeEphemeralCount(), 0);
}

void TestInnovations::testMetadataSanitization() {
  QTemporaryDir tempDir;
  QVERIFY(tempDir.isValid());

  QString testImgPath = tempDir.path() + "/clean_test.png";
  QImage img(200, 200, QImage::Format_ARGB32);
  img.fill(Qt::blue);
  img.setText("Software", "TestAuthor");
  QVERIFY(img.save(testImgPath));

  QVERIFY(MetadataSanitizer::sanitizeFile(testImgPath));

  QImage reloaded(testImgPath);
  QVERIFY(reloaded.text("Software").isEmpty());

  auto stats = MetadataSanitizer::optimizeLossless(testImgPath);
  QVERIFY(stats.success);
}

void TestInnovations::testPerceptualHashEngine() {
  QImage imgA = makePatternImage(200, 200, false);

  QImage imgB = imgA.copy();
  // Slightly modify 1 pixel
  imgB.setPixelColor(10, 10, Qt::black);

  QImage imgDistinct = makePatternImage(200, 200, true);

  quint64 hashA = PerceptualHashEngine::computeDHash(imgA);
  quint64 hashB = PerceptualHashEngine::computeDHash(imgB);
  quint64 hashDistinct = PerceptualHashEngine::computeDHash(imgDistinct);

  QVERIFY(hashA != 0);
  QVERIFY(hashDistinct != 0);

  // Positive: near-identical images match
  int distSimilar = PerceptualHashEngine::hammingDistance(hashA, hashB);
  QVERIFY(distSimilar <= 4);
  QVERIFY(PerceptualHashEngine::areDuplicates(hashA, hashB, 6));
  QVERIFY(PerceptualHashEngine::similarityScore(hashA, hashB) > 0.9);

  // Negative: distinct pattern must not match as duplicate
  int distDistinct = PerceptualHashEngine::hammingDistance(hashA, hashDistinct);
  QVERIFY(distDistinct > 20);
  QVERIFY(!PerceptualHashEngine::areDuplicates(hashA, hashDistinct, 6));
  QVERIFY(PerceptualHashEngine::similarityScore(hashA, hashDistinct) < 0.5);
}

void TestInnovations::testDuplicateCleaner() {
  QTemporaryDir tempDir;
  QVERIFY(tempDir.isValid());

  QString path1 = tempDir.path() + "/orig.png";
  QString path2 = tempDir.path() + "/dup.png";
  QString path3 = tempDir.path() + "/distinct.png";

  QImage orig = makePatternImage(100, 100, false);
  QImage distinct = makePatternImage(100, 100, true);
  QVERIFY(orig.save(path1));
  QVERIFY(orig.save(path2));
  QVERIFY(distinct.save(path3));

  auto groups = DuplicateCleaner::findDuplicates({path1, path2, path3}, 5);
  QCOMPARE(groups.size(), 1);
  QCOMPARE(groups[0].primaryFilePath, path1);
  QCOMPARE(groups[0].duplicateFilePaths, QStringList{path2});
  QVERIFY(!groups[0].duplicateFilePaths.contains(path3));

  // Negative: distinct images alone must produce no duplicate groups
  auto noGroups = DuplicateCleaner::findDuplicates({path1, path3}, 5);
  QVERIFY(noGroups.isEmpty());
}

void TestInnovations::testAccessibilityAndColorBlindness() {
  QColor fg(Qt::black);
  QColor bg(Qt::white);

  auto wcag = AccessibilityAnalyzer::evaluateContrast(fg, bg);
  QVERIFY(wcag.ratio > 20.0);
  QVERIFY(wcag.passesAaaNormal);
  QCOMPARE(wcag.grade, QString("AAA"));

  QImage source(50, 50, QImage::Format_ARGB32);
  source.fill(Qt::red);

  QImage protanopia = AccessibilityAnalyzer::simulateColorBlindness(
      source, ColorBlindnessType::Protanopia);
  QVERIFY(!protanopia.isNull());
}

void TestInnovations::testPdfReportGenerator() {
  QTemporaryDir tempDir;
  QVERIFY(tempDir.isValid());

  QString imgPath = tempDir.path() + "/shot.png";
  QImage shotImg(100, 100, QImage::Format_RGB32);
  shotImg.fill(Qt::lightGray);
  QVERIFY(shotImg.save(imgPath));

  PdfReportEntry entry;
  entry.imagePath = imgPath;
  entry.title = "Test Bug Screen";
  entry.description = "Regression in panel";

  PdfReportOptions opt;
  opt.title = "Automated Test Report";

  QString outPdf = tempDir.path() + "/report.pdf";
  bool ok = PdfReportGenerator::generateReport(outPdf, {entry}, opt);
  QVERIFY(ok);
  QVERIFY(QFile::exists(outPdf));
  QVERIFY(QFileInfo(outPdf).size() > 1000);
}

void TestInnovations::testImageDiffEngine() {
  QImage imgA(100, 100, QImage::Format_RGB32);
  imgA.fill(Qt::white);

  QImage imgB(100, 100, QImage::Format_RGB32);
  imgB.fill(Qt::white);
  // Red block on imgB
  for (int y = 20; y < 40; ++y) {
    for (int x = 20; x < 40; ++x) {
      imgB.setPixelColor(x, y, Qt::red);
    }
  }

  DiffResult diff = ImageDiffEngine::compare(imgA, imgB);
  QVERIFY(diff.dimensionsMatch);
  QCOMPARE(diff.differentPixels, 400);
  QVERIFY(diff.differencePercent > 0.0);
  QVERIFY(!diff.diffImage.isNull());

  QImage split = ImageDiffEngine::renderSplitView(imgA, imgB, 0.5);
  QVERIFY(!split.isNull());
}

void TestInnovations::testLiveTranslator() {
  LiveTranslator translator;
  QString translated = translator.translateText("error", "en", "tr");
  QCOMPARE(translated.toLower(), QString("hata"));
}

void TestInnovations::testScrollingCaptureStitching() {
  // Build a tall patterned page (200x160) with unique horizontal bands so
  // overlap detection has a single unambiguous match.
  QImage fullPage(200, 160, QImage::Format_RGB32);
  fullPage.fill(Qt::white);
  {
    QPainter p(&fullPage);
    for (int band = 0; band < 16; ++band) {
      const int y = band * 10;
      const int shade = (band * 15) % 240;
      p.fillRect(0, y, 200, 10, QColor(shade, 255 - shade, (band * 37) % 255));
      p.fillRect((band * 12) % 160, y + 2, 36, 6, Qt::black);
    }
  }

  // Positive: frames with exact 40px vertical overlap (rows 0..99 and 60..159)
  const QImage frame1 = fullPage.copy(0, 0, 200, 100);
  const QImage frame2 = fullPage.copy(0, 60, 200, 100);
  QCOMPARE(ScrollingCaptureEngine::findVerticalOverlap(frame1, frame2), 40);

  const QImage stitched =
      ScrollingCaptureEngine::stitchFrames({frame1, frame2});
  QVERIFY(!stitched.isNull());
  QCOMPARE(stitched.size(), QSize(200, 160));
  QCOMPARE(stitched.pixelColor(50, 10), fullPage.pixelColor(50, 10));
  QCOMPARE(stitched.pixelColor(50, 150), fullPage.pixelColor(50, 150));

  // Negative: completely disjoint frames must report 0 overlap and stack fully
  QImage darkFrame(200, 100, QImage::Format_RGB32);
  darkFrame.fill(Qt::black);
  QImage brightFrame(200, 100, QImage::Format_RGB32);
  brightFrame.fill(Qt::white);
  QCOMPARE(ScrollingCaptureEngine::findVerticalOverlap(darkFrame, brightFrame),
           0);
  const QImage stacked =
      ScrollingCaptureEngine::stitchFrames({darkFrame, brightFrame});
  QCOMPARE(stacked.size(), QSize(200, 200));
}

void TestInnovations::testSmartWindowDetector() {
  const QRect windowRect(100, 100, 400, 300);
  const QVector<QRect> windows = {windowRect};
  const QSize screen(1920, 1080);

  // Inside window bounds
  QCOMPARE(SmartWindowDetector::snapToWindowOrEdge(QPoint(200, 200), windows,
                                                   screen),
           windowRect);

  // Outside window bounds, within snapThreshold (20px) of left and top edges
  QCOMPARE(
      SmartWindowDetector::snapToWindowOrEdge(QPoint(90, 200), windows, screen),
      windowRect);
  QCOMPARE(
      SmartWindowDetector::snapToWindowOrEdge(QPoint(250, 90), windows, screen),
      windowRect);

  // Far outside window bounds -> falls back to screen quadrant
  QCOMPARE(SmartWindowDetector::snapToWindowOrEdge(QPoint(1500, 800), windows,
                                                   screen),
           QRect(960, 540, 960, 540));
  QCOMPARE(SmartWindowDetector::snapToWindowOrEdge(QPoint(1500, 20), windows,
                                                   screen),
           QRect(960, 0, 960, 540));
}

void TestInnovations::testLivePresentationOverlay() {
  LivePresentationOverlay overlay;
  overlay.setLaserActive(true);
  overlay.addLaserPoint(100.0, 200.0);
  QVERIFY(overlay.isLaserActive());

  overlay.recordKeystroke("Ctrl+Shift+S");
  QCOMPARE(overlay.currentKeystroke(), QString("Ctrl+Shift+S"));
}

void TestInnovations::testQrCodeSmartActionParsing() {
  // Test Wi-Fi parsing
  auto wifiAction =
      QrCodeDetector::parsePayload("WIFI:S:MyNetwork;T:WPA;P:Secret123;;");
  QCOMPARE(wifiAction.actionType, QrActionType::ConnectWifi);
  QCOMPARE(wifiAction.wifiSsid, QString("MyNetwork"));
  QCOMPARE(wifiAction.wifiPassword, QString("Secret123"));

  // Test URL parsing
  auto urlAction = QrCodeDetector::parsePayload(
      "https://github.com/Project-Ro-ASD/Ro-ScreenShot");
  QCOMPARE(urlAction.actionType, QrActionType::OpenUrl);
  QCOMPARE(urlAction.targetUrl,
           QString("https://github.com/Project-Ro-ASD/Ro-ScreenShot"));
}

void TestInnovations::testScreenRecorderEngineProperties() {
  ScreenRecorderEngine engine;
  QVERIFY(!engine.isRecording());
  QCOMPARE(engine.formattedDuration(), QString("00:00"));

  engine.setMicEnabled(true);
  QVERIFY(engine.micEnabled());

  engine.setSystemAudioEnabled(true);
  QVERIFY(engine.systemAudioEnabled());
}

void TestInnovations::testAnnotationEngineInnovations() {
  AnnotationEngine engine;
  QImage base(300, 300, QImage::Format_ARGB32);
  base.fill(Qt::white);
  engine.setBaseImage(base);

  // Add Step Marker
  engine.addStepMarker(50, 50);
  QCOMPARE(engine.annotationCount(), 1);

  // Add Status Badge
  engine.addStatusBadge(100, 100, StatusBadgeType::Checkmark);
  QCOMPARE(engine.annotationCount(), 2);

  // Add Callout Loupe
  engine.addCalloutLoupe(150, 150, 40, 2.0);
  QCOMPARE(engine.annotationCount(), 3);

  QImage rendered = engine.renderFlattened();
  QVERIFY(!rendered.isNull());
  QCOMPARE(rendered.size(), QSize(300, 300));
}

void TestInnovations::testOcrEngineParseTsv() {
  const QString tsv = QStringLiteral(
      "level\tpage_num\tblock_num\tpar_num\tline_num\tword_num\tleft\ttop\t"
      "width\theight\tconf\ttext\n"
      "1\t1\t0\t0\t0\t0\t0\t0\t400\t300\t-1\t\n"
      "4\t1\t1\t1\t1\t0\t10\t20\t110\t18\t-1\t\n"
      "5\t1\t1\t1\t1\t1\t10\t20\t50\t18\t95.5\tHello\r\n"
      "5\t1\t1\t1\t1\t2\t65\t20\t55\t18\t120\tworld\n"
      "5\t1\t1\t1\t1\t3\t125\t20\t10\t18\t90\t   \n"
      "5\t1\t1\t1\t2\t1\t10\t45\t60\t18\t50\tSecond\n"
      "5\t1\t1\t1\t2\t2\t75\t45\t35\t18\t-5\tline\n"
      "5\t1\t2\t1\t1\t1\t10\t90\t80\t20\t82.0\tNextPara\n");

  const OcrResult res = OcrEngine::parseTsv(tsv, QStringLiteral("eng"));
  QVERIFY(res.success);
  QVERIFY(res.isValid());
  QCOMPARE(res.language, QStringLiteral("eng"));
  QCOMPARE(res.blocks.size(), 5);

  QCOMPARE(res.blocks[0].text, QStringLiteral("Hello"));
  QCOMPARE(res.blocks[0].boundingBox, QRect(10, 20, 50, 18));
  QVERIFY(qFuzzyCompare(res.blocks[0].confidence, 0.955));

  QCOMPARE(res.blocks[1].text, QStringLiteral("world"));
  QCOMPARE(res.blocks[1].boundingBox, QRect(65, 20, 55, 18));
  QVERIFY(qFuzzyCompare(res.blocks[1].confidence, 1.0));

  QCOMPARE(res.blocks[2].text, QStringLiteral("Second"));
  QCOMPARE(res.blocks[2].boundingBox, QRect(10, 45, 60, 18));
  QVERIFY(qFuzzyCompare(res.blocks[2].confidence, 0.5));

  QCOMPARE(res.blocks[3].text, QStringLiteral("line"));
  QCOMPARE(res.blocks[3].boundingBox, QRect(75, 45, 35, 18));
  QVERIFY(qFuzzyCompare(res.blocks[3].confidence + 1.0, 1.0));

  QCOMPARE(res.blocks[4].text, QStringLiteral("NextPara"));
  QCOMPARE(res.blocks[4].boundingBox, QRect(10, 90, 80, 20));
  QVERIFY(qFuzzyCompare(res.blocks[4].confidence, 0.82));

  QCOMPARE(res.fullText,
           QStringLiteral("Hello world\nSecond line\n\nNextPara"));
}

void TestInnovations::testEphemeralShotPersistenceAndOverduePurge() {
  QTemporaryDir tempDir;
  QVERIFY(tempDir.isValid());

  const QString storagePath =
      tempDir.filePath(QStringLiteral("ephemeral_records.json"));
  const QString overduePath = tempDir.filePath(QStringLiteral("overdue.png"));
  const QString activePath = tempDir.filePath(QStringLiteral("active.png"));

  QImage img(16, 16, QImage::Format_RGB32);
  img.fill(Qt::darkRed);
  QVERIFY(img.save(overduePath, "PNG"));
  QVERIFY(img.save(activePath, "PNG"));

  {
    EphemeralShotManager writer(nullptr, storagePath);
    writer.registerEphemeralFile(overduePath, 1);
    writer.registerEphemeralFile(activePath, 3600);
    QCOMPARE(writer.activeEphemeralCount(), 2);
  }

  QVERIFY(QFile::exists(storagePath));
  {
    QFile store(storagePath);
    QVERIFY(store.open(QIODevice::ReadOnly));
    const QJsonObject root = QJsonDocument::fromJson(store.readAll()).object();
    QCOMPARE(root.value(QStringLiteral("records")).toArray().size(), 2);
  }

  // Let only the 1-second file become overdue
  QTest::qWait(1150);

  // Loading storagePath in a fresh instance must purge overdue files on startup
  EphemeralShotManager loader(nullptr, storagePath);
  QVERIFY(!QFile::exists(overduePath));
  QVERIFY(QFile::exists(activePath));
  QVERIFY(!loader.isEphemeral(overduePath));
  QVERIFY(loader.isEphemeral(activePath));
  QCOMPARE(loader.activeEphemeralCount(), 1);
}

void TestInnovations::testVaultPreviewAndSecureExport() {
  QTemporaryDir tempDir;
  QVERIFY(tempDir.isValid());

  VaultManager vault;
  vault.setVaultDirectory(tempDir.filePath(QStringLiteral("vault")));
  QVERIFY(vault.setInitialPassword(QStringLiteral("VaultPreviewPass-1!")));

  QImage sample(80, 60, QImage::Format_ARGB32);
  sample.fill(QColor(30, 144, 255));
  const QString samplePath = tempDir.filePath(QStringLiteral("sample.png"));
  QVERIFY(sample.save(samplePath, "PNG"));

  QVERIFY(vault.encryptAndStoreImage(samplePath));
  const auto items = vault.listVaultItems();
  QCOMPARE(items.size(), 1);
  const QString vaultFilePath = items[0].vaultFilePath;

  // Unlocked: preview returns valid data:image/ URL
  const QString dataUrl = vault.itemPreviewDataUrl(vaultFilePath, 64);
  QVERIFY(!dataUrl.isEmpty());
  QVERIFY(dataUrl.startsWith(QStringLiteral("data:image/")));
  const qsizetype commaIdx = dataUrl.indexOf(QLatin1Char(','));
  QVERIFY(commaIdx > 0);
  const QByteArray decodedBytes =
      QByteArray::fromBase64(dataUrl.mid(commaIdx + 1).toLatin1());
  QImage decodedPreview;
  QVERIFY(decodedPreview.loadFromData(decodedBytes));
  QVERIFY(!decodedPreview.isNull());

  // Export decrypted image and verify 0600 owner-only permissions
  const QString exportPath =
      tempDir.filePath(QStringLiteral("exported/decrypted.png"));
  QVERIFY(vault.exportDecryptedImage(vaultFilePath, exportPath));
  QVERIFY(QFileInfo::exists(exportPath));

  const QImage exportedImg(exportPath);
  QVERIFY(!exportedImg.isNull());
  QCOMPARE(exportedImg.size(), sample.size());

  const QFileDevice::Permissions perms = QFileInfo(exportPath).permissions();
  QVERIFY(perms.testFlag(QFileDevice::ReadOwner));
  QVERIFY(perms.testFlag(QFileDevice::WriteOwner));
  QVERIFY(!perms.testFlag(QFileDevice::ExeOwner));
  QVERIFY(!perms.testFlag(QFileDevice::ReadGroup));
  QVERIFY(!perms.testFlag(QFileDevice::WriteGroup));
  QVERIFY(!perms.testFlag(QFileDevice::ExeGroup));
  QVERIFY(!perms.testFlag(QFileDevice::ReadOther));
  QVERIFY(!perms.testFlag(QFileDevice::WriteOther));
  QVERIFY(!perms.testFlag(QFileDevice::ExeOther));

  // Locked: preview returns empty
  vault.lock();
  QVERIFY(vault.itemPreviewDataUrl(vaultFilePath).isEmpty());
}

void TestInnovations::testMetadataSanitizeBytesCorruptedInput() {
  const QByteArray corrupted =
      QByteArrayLiteral("\x89PNG\r\n\x1a\nnot-valid-ihdr-corrupted-payload");
  QVERIFY(MetadataSanitizer::sanitizeBytes(corrupted, QStringLiteral("PNG"))
              .isEmpty());
  QVERIFY(MetadataSanitizer::sanitizeBytes(QByteArray(), QStringLiteral("PNG"))
              .isEmpty());
  QVERIFY(MetadataSanitizer::sanitizeBytes(QByteArrayLiteral("garbage"),
                                           QStringLiteral("JPG"))
              .isEmpty());
}

void TestInnovations::testAccessibilityPreservesAlphaChannel() {
  QImage source(4, 4, QImage::Format_ARGB32);
  source.fill(Qt::transparent);
  source.setPixelColor(0, 0, QColor(255, 0, 0, 0));
  source.setPixelColor(1, 0, QColor(0, 200, 100, 128));
  source.setPixelColor(2, 0, QColor(200, 50, 50, 255));

  const QList<ColorBlindnessType> types = {
      ColorBlindnessType::Protanopia, ColorBlindnessType::Deuteranopia,
      ColorBlindnessType::Tritanopia, ColorBlindnessType::Achromatopsia};

  for (const ColorBlindnessType type : types) {
    const QImage simulated =
        AccessibilityAnalyzer::simulateColorBlindness(source, type);
    QVERIFY(!simulated.isNull());
    QCOMPARE(simulated.size(), source.size());
    QCOMPARE(simulated.pixelColor(0, 0).alpha(), 0);
    QCOMPARE(simulated.pixelColor(1, 0).alpha(), 128);
    QCOMPARE(simulated.pixelColor(2, 0).alpha(), 255);
  }
}

QTEST_MAIN(TestInnovations)
#include "test_innovations.moc"
