#include "core/LibraryManager.hpp"
#include "core/SettingsManager.hpp"
#include "library/TestAnnotationEngine.hpp"
#include "library/TestGalleryBackend.hpp"
#include "library/TestSafeOperations.hpp"
#include <QDir>
#include <QImage>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

using namespace ro_screenshot;

class TestLibrary : public QObject {
  Q_OBJECT

  QTemporaryDir m_configDir;

private slots:
  void initTestCase() {
    QVERIFY(m_configDir.isValid());
    QStandardPaths::setTestModeEnabled(true);
    const QString configDir = m_configDir.filePath(QStringLiteral("config"));
    const QString dataDir = m_configDir.filePath(QStringLiteral("data"));
    const QString cacheDir = m_configDir.filePath(QStringLiteral("cache"));
    const QString shotsDir =
        m_configDir.filePath(QStringLiteral("screenshots"));
    QVERIFY(QDir().mkpath(configDir));
    QVERIFY(QDir().mkpath(dataDir));
    QVERIFY(QDir().mkpath(cacheDir));
    QVERIFY(QDir().mkpath(shotsDir));
    qputenv("XDG_CONFIG_HOME", configDir.toUtf8());
    qputenv("XDG_DATA_HOME", dataDir.toUtf8());
    qputenv("XDG_CACHE_HOME", cacheDir.toUtf8());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, configDir);
    QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope,
                       configDir);
    QSettings seeded(QStringLiteral("ro-asd"), QStringLiteral("ro-screenshot"));
    seeded.setValue(QStringLiteral("General/SaveDirectory"), shotsDir);
    seeded.sync();
  }

  void testScanAndFilter() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    SettingsManager settings;
    settings.setSaveDirectory(tempDir.path());

    // Create 2 test images
    QImage img1(800, 600, QImage::Format_RGB32);
    img1.fill(Qt::red);
    QVERIFY(img1.save(tempDir.path() + "/test_shot_alpha.png", "PNG"));

    QImage img2(1920, 1080, QImage::Format_RGB32);
    img2.fill(Qt::blue);
    QVERIFY(img2.save(tempDir.path() + "/test_shot_beta.png", "PNG"));

    LibraryManager library(&settings);
    library.refresh();
    QVERIFY(library.waitForScan());

    QCOMPARE(library.count(), 2);

    // Search query filter test
    library.setSearchQuery("alpha");
    QCOMPARE(library.count(), 1);
    QCOMPARE(library.data(library.index(0, 0), LibraryManager::FileNameRole)
                 .toString(),
             QString("test_shot_alpha.png"));

    library.setSearchQuery("");
    QCOMPARE(library.count(), 2);

    // Test deletion (moves to trash) and restore so no file leaks into Trash
    QVERIFY2(library.deleteItem(0), qPrintable(library.errorMessage()));
    QVERIFY(library.waitForScan());
    QCOMPARE(library.count(), 1);
    QVERIFY(library.undoLastTrash());
    QVERIFY(library.waitForScan());
    QCOMPARE(library.count(), 2);
  }

  void testGalleryBackendSuite() { TestGalleryBackend::runAllTests(); }

  void testSafeOperationsSuite() { TestSafeOperations::runAllTests(); }

  void testAnnotationEngineSuite() { TestAnnotationEngine::runAllTests(); }

  void testTrashManagerRejectsBrokenSymlinkAndTraversal() {
    QTemporaryDir allowedDir;
    QTemporaryDir outsideDir;
    QVERIFY(allowedDir.isValid());
    QVERIFY(outsideDir.isValid());

    TrashManager trash;

    // Positive control: regular file inside allowed root is safe
    const QString validPath = allowedDir.filePath(QStringLiteral("inside.png"));
    QFile validFile(validPath);
    QVERIFY(validFile.open(QIODevice::WriteOnly));
    validFile.write("ok");
    validFile.close();
    QVERIFY(trash.isPathSafe(validPath, allowedDir.path()));

    // Broken symlink inside allowed root pointing to non-existent file outside
    const QString missingOutside =
        outsideDir.filePath(QStringLiteral("missing_secret.png"));
    const QString brokenLink =
        allowedDir.filePath(QStringLiteral("broken_outside_link.png"));
    QVERIFY(QFile::link(missingOutside, brokenLink));
    const QFileInfo linkInfo(brokenLink);
    QVERIFY(linkInfo.isSymLink());
    QVERIFY(!linkInfo.exists());
    QVERIFY(!trash.isPathSafe(brokenLink, allowedDir.path()));

    // Parent-directory '..' traversal escaping allowed root
    const QString traversalToOutside =
        allowedDir.path() + QStringLiteral("/../") +
        QFileInfo(outsideDir.path()).fileName() + QStringLiteral("/escape.png");
    const QString nestedTraversal =
        allowedDir.path() + QStringLiteral("/sub/../../escape.png");
    QVERIFY(!trash.isPathSafe(traversalToOutside, allowedDir.path()));
    QVERIFY(!trash.isPathSafe(nestedTraversal, allowedDir.path()));
  }

  void testTrashManagerRenameRejectsDotsAndSeparators() {
    QTemporaryDir allowedDir;
    QVERIFY(allowedDir.isValid());

    const QString origPath = allowedDir.filePath(QStringLiteral("shot.png"));
    QImage img(16, 16, QImage::Format_RGB32);
    img.fill(Qt::darkBlue);
    QVERIFY(img.save(origPath, "PNG"));

    TrashManager trash;
    const QStringList invalidNames = {
        QStringLiteral("."),          QStringLiteral(".."),
        QStringLiteral(" . "),        QStringLiteral(" .. "),
        QStringLiteral("dir/shot"),   QStringLiteral("dir\\shot"),
        QStringLiteral("../escape"),  QStringLiteral("/absolute"),
        QStringLiteral("sub/dir/ok"), QStringLiteral(""),
        QStringLiteral("   ")};

    for (const QString &badName : invalidNames) {
      const QVariantMap res =
          trash.renameFile(origPath, badName, allowedDir.path());
      QVERIFY2(!res.value(QStringLiteral("success")).toBool(),
               qPrintable(
                   QStringLiteral("Unexpectedly accepted: '%1'").arg(badName)));
      QVERIFY(!res.value(QStringLiteral("error")).toString().isEmpty());
      QVERIFY(QFile::exists(origPath));
    }

    // Valid rename still succeeds
    const QVariantMap okRes = trash.renameFile(
        origPath, QStringLiteral("clean_name"), allowedDir.path());
    QVERIFY(okRes.value(QStringLiteral("success")).toBool());
    QCOMPARE(okRes.value(QStringLiteral("newFileName")).toString(),
             QStringLiteral("clean_name.png"));
    QVERIFY(
        QFile::exists(allowedDir.filePath(QStringLiteral("clean_name.png"))));
  }

  void testLibraryDiscoversUppercaseExtensions() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    SettingsManager settings;
    settings.setSaveDirectory(tempDir.path());

    QImage pngImg(120, 80, QImage::Format_RGB32);
    pngImg.fill(Qt::green);
    QVERIFY(
        pngImg.save(tempDir.filePath(QStringLiteral("UPPER_SHOT.PNG")), "PNG"));

    QImage jpgImg(200, 150, QImage::Format_RGB32);
    jpgImg.fill(Qt::yellow);
    QVERIFY(jpgImg.save(tempDir.filePath(QStringLiteral("UPPER_PHOTO.JPG")),
                        "JPG"));

    LibraryManager library(&settings);
    library.refresh();
    QVERIFY(library.waitForScan());

    QCOMPARE(library.count(), 2);

    QSet<QString> discovered;
    for (int row = 0; row < library.count(); ++row) {
      const QModelIndex idx = library.index(row, 0);
      const QString name =
          library.data(idx, LibraryManager::FileNameRole).toString();
      discovered.insert(name);
      if (name == QStringLiteral("UPPER_SHOT.PNG")) {
        QCOMPARE(library.data(idx, LibraryManager::WidthRole).toInt(), 120);
        QCOMPARE(library.data(idx, LibraryManager::HeightRole).toInt(), 80);
      } else if (name == QStringLiteral("UPPER_PHOTO.JPG")) {
        QCOMPARE(library.data(idx, LibraryManager::WidthRole).toInt(), 200);
        QCOMPARE(library.data(idx, LibraryManager::HeightRole).toInt(), 150);
      }
    }

    QVERIFY(discovered.contains(QStringLiteral("UPPER_SHOT.PNG")));
    QVERIFY(discovered.contains(QStringLiteral("UPPER_PHOTO.JPG")));
  }
};

QTEST_MAIN(TestLibrary)
#include "test_library.moc"
