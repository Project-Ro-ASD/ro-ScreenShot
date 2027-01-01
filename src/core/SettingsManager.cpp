#include "SettingsManager.hpp"
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <QUrl>
#include <algorithm>

namespace ro_screenshot {

namespace {
constexpr const char *KEY_SAVE_DIR = "General/SaveDirectory";
constexpr const char *KEY_TEMPLATE = "General/FileNameTemplate";
constexpr const char *KEY_FORMAT = "General/ImageFormat";
constexpr const char *KEY_JPEG_QUALITY = "General/JpegQuality";
constexpr const char *KEY_AUTO_COPY = "Workflow/AutoCopyToClipboard";
constexpr const char *KEY_AUTO_SAVE = "Workflow/AutoSaveToDisk";
constexpr const char *KEY_FLOATING_THUMB = "Workflow/ShowFloatingThumbnail";
constexpr const char *KEY_NOTIFICATION = "Workflow/ShowNotification";
constexpr const char *KEY_SHUTTER_SOUND = "Workflow/PlayShutterSound";
constexpr const char *KEY_SUBFOLDERS = "Workflow/CreateSubfoldersByMonth";
constexpr const char *KEY_CLOSE_OVERLAY = "Sniper/CloseOverlayOnCapture";
constexpr const char *KEY_MAGNIFIER = "Sniper/MagnifierEnabled";
constexpr const char *KEY_MAGNIFIER_ZOOM = "Sniper/MagnifierZoom";
constexpr const char *KEY_LAST_REGION = "Sniper/LastRegion";
constexpr const char *KEY_LAST_REGION_FRAME_SIZE = "Sniper/LastRegionFrameSize";

QString defaultPicturesDir() {
  QString pictures =
      QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
  if (pictures.isEmpty()) {
    pictures = QDir::homePath() + "/Pictures";
  }
  return pictures + "/Screenshots";
}
} // namespace

SettingsManager::SettingsManager(QObject *parent)
    : QObject(parent), m_settings("ro-asd", "ro-screenshot") {
  load();
  ensureSaveDirectoryExists();
}

void SettingsManager::load() {
  m_saveDirectory =
      m_settings.value(KEY_SAVE_DIR, defaultPicturesDir()).toString().trimmed();
  if (m_saveDirectory.isEmpty()) {
    m_saveDirectory = defaultPicturesDir();
  }

  QString tmpl = m_settings.value(KEY_TEMPLATE, "Ro-Shot_%Y-%m-%d_%H-%M-%S")
                     .toString()
                     .trimmed();
  tmpl.replace(QLatin1Char('/'), QLatin1Char('_'));
  tmpl.replace(QLatin1Char('\\'), QLatin1Char('_'));
  tmpl.replace(QStringLiteral(".."), QStringLiteral("_"));
  tmpl.remove(QLatin1Char('\0'));
  if (tmpl.isEmpty()) {
    tmpl = QStringLiteral("Ro-Shot_%Y-%m-%d_%H-%M-%S");
  }
  m_fileNameTemplate = tmpl;

  m_imageFormat = m_settings.value(KEY_FORMAT, "png").toString().toLower();
  if (m_imageFormat == "jpeg") {
    m_imageFormat = "jpg";
  }
  if (m_imageFormat != "png" && m_imageFormat != "jpg" &&
      m_imageFormat != "webp") {
    m_imageFormat = "png";
  }

  m_jpegQuality =
      std::clamp(m_settings.value(KEY_JPEG_QUALITY, 90).toInt(), 1, 100);
  m_autoCopyToClipboard = m_settings.value(KEY_AUTO_COPY, true).toBool();
  m_autoSaveToDisk = m_settings.value(KEY_AUTO_SAVE, true).toBool();
  m_showFloatingThumbnail = m_settings.value(KEY_FLOATING_THUMB, true).toBool();
  m_showNotification = m_settings.value(KEY_NOTIFICATION, true).toBool();
  m_playShutterSound = m_settings.value(KEY_SHUTTER_SOUND, false).toBool();
  m_createSubfoldersByMonth = m_settings.value(KEY_SUBFOLDERS, false).toBool();
  m_closeOverlayOnCapture = m_settings.value(KEY_CLOSE_OVERLAY, true).toBool();
  m_magnifierEnabled = m_settings.value(KEY_MAGNIFIER, true).toBool();
  m_magnifierZoom =
      std::clamp(m_settings.value(KEY_MAGNIFIER_ZOOM, 8).toInt(), 2, 16);
  m_lastRegion = m_settings.value(KEY_LAST_REGION).toRect();
  m_lastRegionFrameSize = m_settings.value(KEY_LAST_REGION_FRAME_SIZE).toSize();
}

void SettingsManager::sync() {
  m_settings.setValue(KEY_SAVE_DIR, m_saveDirectory);
  m_settings.setValue(KEY_TEMPLATE, m_fileNameTemplate);
  m_settings.setValue(KEY_FORMAT, m_imageFormat);
  m_settings.setValue(KEY_JPEG_QUALITY, m_jpegQuality);
  m_settings.setValue(KEY_AUTO_COPY, m_autoCopyToClipboard);
  m_settings.setValue(KEY_AUTO_SAVE, m_autoSaveToDisk);
  m_settings.setValue(KEY_FLOATING_THUMB, m_showFloatingThumbnail);
  m_settings.setValue(KEY_NOTIFICATION, m_showNotification);
  m_settings.setValue(KEY_SHUTTER_SOUND, m_playShutterSound);
  m_settings.setValue(KEY_SUBFOLDERS, m_createSubfoldersByMonth);
  m_settings.setValue(KEY_CLOSE_OVERLAY, m_closeOverlayOnCapture);
  m_settings.setValue(KEY_MAGNIFIER, m_magnifierEnabled);
  m_settings.setValue(KEY_MAGNIFIER_ZOOM, m_magnifierZoom);
  m_settings.setValue(KEY_LAST_REGION, m_lastRegion);
  m_settings.setValue(KEY_LAST_REGION_FRAME_SIZE, m_lastRegionFrameSize);
  m_settings.sync();
}

void SettingsManager::resetToDefaults() {
  setSaveDirectory(defaultPicturesDir());
  setFileNameTemplate("Ro-Shot_%Y-%m-%d_%H-%M-%S");
  setImageFormat("png");
  setJpegQuality(90);
  setAutoCopyToClipboard(true);
  setAutoSaveToDisk(true);
  setShowFloatingThumbnail(true);
  setShowNotification(true);
  setPlayShutterSound(false);
  setCreateSubfoldersByMonth(false);
  setCloseOverlayOnCapture(true);
  setMagnifierEnabled(true);
  setMagnifierZoom(8);
  setLastRegion({});
  sync();
}

QString SettingsManager::saveDirectory() const { return m_saveDirectory; }

void SettingsManager::setSaveDirectory(const QString &dir) {
  if (m_saveDirectory != dir && !dir.isEmpty()) {
    m_saveDirectory = dir;
    m_settings.setValue(KEY_SAVE_DIR, m_saveDirectory);
    ensureSaveDirectoryExists();
    emit saveDirectoryChanged();
  }
}

QString SettingsManager::fileNameTemplate() const { return m_fileNameTemplate; }

void SettingsManager::setFileNameTemplate(const QString &tmpl) {
  QString sanitized = tmpl.trimmed();
  sanitized.replace(QLatin1Char('/'), QLatin1Char('_'));
  sanitized.replace(QLatin1Char('\\'), QLatin1Char('_'));
  sanitized.replace(QStringLiteral(".."), QStringLiteral("_"));
  sanitized.remove(QLatin1Char('\0'));
  if (m_fileNameTemplate != sanitized && !sanitized.isEmpty()) {
    m_fileNameTemplate = sanitized;
    m_settings.setValue(KEY_TEMPLATE, m_fileNameTemplate);
    emit fileNameTemplateChanged();
    emit previewFileNameChanged();
  }
}

QString SettingsManager::imageFormat() const { return m_imageFormat; }

void SettingsManager::setImageFormat(const QString &format) {
  QString fmt = format.toLower();
  if (fmt == "jpeg") {
    fmt = "jpg";
  }
  if (fmt != "png" && fmt != "jpg" && fmt != "webp") {
    fmt = "png";
  }
  if (m_imageFormat != fmt) {
    m_imageFormat = fmt;
    m_settings.setValue(KEY_FORMAT, m_imageFormat);
    emit imageFormatChanged();
    emit previewFileNameChanged();
  }
}

int SettingsManager::jpegQuality() const { return m_jpegQuality; }

void SettingsManager::setJpegQuality(int quality) {
  int q = std::clamp(quality, 1, 100);
  if (m_jpegQuality != q) {
    m_jpegQuality = q;
    m_settings.setValue(KEY_JPEG_QUALITY, m_jpegQuality);
    emit jpegQualityChanged();
  }
}

bool SettingsManager::autoCopyToClipboard() const {
  return m_autoCopyToClipboard;
}

void SettingsManager::setAutoCopyToClipboard(bool enable) {
  if (m_autoCopyToClipboard != enable) {
    m_autoCopyToClipboard = enable;
    m_settings.setValue(KEY_AUTO_COPY, m_autoCopyToClipboard);
    emit autoCopyToClipboardChanged();
  }
}

bool SettingsManager::autoSaveToDisk() const { return m_autoSaveToDisk; }

void SettingsManager::setAutoSaveToDisk(bool enable) {
  if (m_autoSaveToDisk != enable) {
    m_autoSaveToDisk = enable;
    m_settings.setValue(KEY_AUTO_SAVE, m_autoSaveToDisk);
    emit autoSaveToDiskChanged();
  }
}

bool SettingsManager::showFloatingThumbnail() const {
  return m_showFloatingThumbnail;
}

void SettingsManager::setShowFloatingThumbnail(bool enable) {
  if (m_showFloatingThumbnail != enable) {
    m_showFloatingThumbnail = enable;
    m_settings.setValue(KEY_FLOATING_THUMB, m_showFloatingThumbnail);
    emit showFloatingThumbnailChanged();
  }
}

bool SettingsManager::showNotification() const { return m_showNotification; }

void SettingsManager::setShowNotification(bool enable) {
  if (m_showNotification != enable) {
    m_showNotification = enable;
    m_settings.setValue(KEY_NOTIFICATION, m_showNotification);
    emit showNotificationChanged();
  }
}

bool SettingsManager::playShutterSound() const { return m_playShutterSound; }

void SettingsManager::setPlayShutterSound(bool enable) {
  if (m_playShutterSound != enable) {
    m_playShutterSound = enable;
    m_settings.setValue(KEY_SHUTTER_SOUND, m_playShutterSound);
    emit playShutterSoundChanged();
  }
}

bool SettingsManager::createSubfoldersByMonth() const {
  return m_createSubfoldersByMonth;
}

void SettingsManager::setCreateSubfoldersByMonth(bool enable) {
  if (m_createSubfoldersByMonth != enable) {
    m_createSubfoldersByMonth = enable;
    m_settings.setValue(KEY_SUBFOLDERS, m_createSubfoldersByMonth);
    emit createSubfoldersByMonthChanged();
  }
}

bool SettingsManager::closeOverlayOnCapture() const {
  return m_closeOverlayOnCapture;
}

void SettingsManager::setCloseOverlayOnCapture(bool enable) {
  if (m_closeOverlayOnCapture != enable) {
    m_closeOverlayOnCapture = enable;
    m_settings.setValue(KEY_CLOSE_OVERLAY, m_closeOverlayOnCapture);
    emit closeOverlayOnCaptureChanged();
  }
}

bool SettingsManager::magnifierEnabled() const { return m_magnifierEnabled; }

void SettingsManager::setMagnifierEnabled(bool enable) {
  if (m_magnifierEnabled != enable) {
    m_magnifierEnabled = enable;
    m_settings.setValue(KEY_MAGNIFIER, m_magnifierEnabled);
    emit magnifierEnabledChanged();
  }
}

int SettingsManager::magnifierZoom() const { return m_magnifierZoom; }

void SettingsManager::setMagnifierZoom(int zoom) {
  int z = std::clamp(zoom, 2, 16);
  if (m_magnifierZoom != z) {
    m_magnifierZoom = z;
    m_settings.setValue(KEY_MAGNIFIER_ZOOM, m_magnifierZoom);
    emit magnifierZoomChanged();
  }
}

QRect SettingsManager::lastRegion() const { return m_lastRegion; }

QSize SettingsManager::lastRegionFrameSize() const {
  return m_lastRegionFrameSize;
}

void SettingsManager::setLastRegion(const QRect &region) {
  QRect normalized = region.normalized();
  if (normalized.width() <= 2 || normalized.height() <= 2) {
    normalized = {};
  }
  if (normalized == m_lastRegion &&
      (normalized.isValid() || !m_lastRegionFrameSize.isValid())) {
    return;
  }
  m_lastRegion = normalized;
  if (!m_lastRegion.isValid()) {
    m_lastRegionFrameSize = {};
  }
  m_settings.setValue(KEY_LAST_REGION, m_lastRegion);
  m_settings.setValue(KEY_LAST_REGION_FRAME_SIZE, m_lastRegionFrameSize);
  emit lastRegionChanged();
}

void SettingsManager::setLastRegionGeometry(const QRect &region,
                                            const QSize &frameSize) {
  QRect normalized = region.normalized();
  const bool valid = normalized.width() > 2 && normalized.height() > 2 &&
                     frameSize.isValid() && frameSize.width() > 2 &&
                     frameSize.height() > 2;
  if (!valid) {
    setLastRegion({});
    return;
  }
  if (m_lastRegion == normalized && m_lastRegionFrameSize == frameSize) {
    return;
  }
  m_lastRegion = normalized;
  m_lastRegionFrameSize = frameSize;
  m_settings.setValue(KEY_LAST_REGION, m_lastRegion);
  m_settings.setValue(KEY_LAST_REGION_FRAME_SIZE, m_lastRegionFrameSize);
  emit lastRegionChanged();
}

QString SettingsManager::formatFileName(const QDateTime &dt) const {
  return formatFileNameWithOverrides({}, dt);
}

QString
SettingsManager::formatFileNameWithOverrides(const CaptureOverrides &overrides,
                                             const QDateTime &dt) const {
  QString result = overrides.fileNameTemplate.trimmed();
  result.replace(QLatin1Char('/'), QLatin1Char('_'));
  result.replace(QLatin1Char('\\'), QLatin1Char('_'));
  result.replace(QStringLiteral(".."), QStringLiteral("_"));
  result.remove(QLatin1Char('\0'));
  if (result.isEmpty()) {
    result = m_fileNameTemplate;
  }

  result.replace("%ms", dt.toString("zzz"));
  result.replace("%Y", dt.toString("yyyy"));
  result.replace("%y", dt.toString("yy"));
  result.replace("%m", dt.toString("MM"));
  result.replace("%d", dt.toString("dd"));
  result.replace("%H", dt.toString("hh"));
  result.replace("%M", dt.toString("mm"));
  result.replace("%S", dt.toString("ss"));
  result.replace(QLatin1Char('/'), QLatin1Char('_'));
  result.replace(QLatin1Char('\\'), QLatin1Char('_'));
  result.replace(QStringLiteral(".."), QStringLiteral("_"));
  result.remove(QLatin1Char('\0'));

  QString ext = overrides.imageFormat.trimmed().toLower();
  if (ext == QStringLiteral("jpeg")) {
    ext = QStringLiteral("jpg");
  }
  if (ext != QStringLiteral("png") && ext != QStringLiteral("jpg") &&
      ext != QStringLiteral("webp")) {
    ext = m_imageFormat;
  }
  if (ext == QStringLiteral("jpeg")) {
    ext = QStringLiteral("jpg");
  }
  return result + QLatin1Char('.') + ext;
}

QString SettingsManager::generateFullPath(const QDateTime &dt) const {
  return generateFullPathWithOverrides({}, dt);
}

QString SettingsManager::generateFullPathWithOverrides(
    const CaptureOverrides &overrides, const QDateTime &dt) const {
  const QString dirOverride = overrides.saveDirectory.trimmed();
  const bool hasDirOverride = !dirOverride.isEmpty();
  QString dir = hasDirOverride ? dirOverride : m_saveDirectory;
  if (!hasDirOverride && m_createSubfoldersByMonth) {
    dir += QLatin1Char('/') + dt.toString(QStringLiteral("yyyy-MM"));
  }
  QDir().mkpath(dir);
  const QString requestedPath =
      dir + QLatin1Char('/') + formatFileNameWithOverrides(overrides, dt);
  if (!QFileInfo::exists(requestedPath)) {
    return requestedPath;
  }

  const QFileInfo requestedInfo(requestedPath);
  const QString baseName = requestedInfo.completeBaseName();
  const QString suffix = requestedInfo.suffix();
  for (int copyIndex = 1; copyIndex < 10000; ++copyIndex) {
    const QString candidate =
        dir + QLatin1Char('/') + baseName +
        QStringLiteral("_%1").arg(copyIndex) +
        (suffix.isEmpty() ? QString() : QStringLiteral(".") + suffix);
    if (!QFileInfo::exists(candidate)) {
      return candidate;
    }
  }

  return dir + QLatin1Char('/') + baseName + QLatin1Char('_') +
         QString::number(QDateTime::currentMSecsSinceEpoch()) +
         (suffix.isEmpty() ? QString() : QStringLiteral(".") + suffix);
}

QString SettingsManager::previewFileName() const {
  return formatFileName(QDateTime::currentDateTime());
}

void SettingsManager::openSaveDirectory() const {
  ensureSaveDirectoryExists();
  QDesktopServices::openUrl(QUrl::fromLocalFile(m_saveDirectory));
}

void SettingsManager::ensureSaveDirectoryExists() const {
  if (!m_saveDirectory.isEmpty()) {
    QDir().mkpath(m_saveDirectory);
  }
}

} // namespace ro_screenshot
