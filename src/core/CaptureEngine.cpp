#include "CaptureEngine.hpp"
#include "DesktopFeedback.hpp"
#include <QClipboard>
#include <QColor>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QScreen>
#include <QStandardPaths>
#include <algorithm>
#include <cmath>

namespace ro_screenshot {

CaptureEngine::CaptureEngine(SettingsManager *settings, LibraryManager *library,
                             QObject *parent)
    : QObject(parent), m_settings(settings), m_library(library),
      m_geometryManager(new ScreenGeometryManager(this)),
      m_imageWriter(new SafeImageWriter(this)),
      m_wlrProvider(new WlrScreencopyProvider(this)),
      m_portalProvider(new XdgPortalProvider(this)),
      m_x11Provider(new X11FallbackProvider(m_geometryManager, this)) {

  m_frozenFramePath = m_imageWriter->createTempFilePath(
      QStringLiteral("frozen_frame"), QStringLiteral(".png"));

  m_delayTimer.setSingleShot(true);
  connect(&m_delayTimer, &QTimer::timeout, this,
          [this]() { executeCapture(m_pendingMode); });

  if (m_settings) {
    connect(m_settings, &SettingsManager::lastRegionChanged, this,
            &CaptureEngine::lastRegionChanged);
  }

  // Connect Wlr Provider signals
  connect(m_wlrProvider, &WlrScreencopyProvider::captureReady, this,
          &CaptureEngine::handleProviderCaptureReady);
  connect(m_wlrProvider, &WlrScreencopyProvider::captureFailed, this,
          &CaptureEngine::handleProviderCaptureFailed);
  connect(m_wlrProvider, &WlrScreencopyProvider::captureCancelled, this,
          &CaptureEngine::handleProviderCaptureCancelled);

  // Connect Portal Provider signals
  connect(m_portalProvider, &IScreenshotProvider::captureReady, this,
          &CaptureEngine::handleProviderCaptureReady);
  connect(m_portalProvider, &IScreenshotProvider::captureFailed, this,
          &CaptureEngine::handleProviderCaptureFailed);
  connect(m_portalProvider, &IScreenshotProvider::captureCancelled, this,
          &CaptureEngine::handleProviderCaptureCancelled);

  // Connect X11 Provider signals
  connect(m_x11Provider, &IScreenshotProvider::captureReady, this,
          &CaptureEngine::handleProviderCaptureReady);
  connect(m_x11Provider, &IScreenshotProvider::captureFailed, this,
          &CaptureEngine::handleProviderCaptureFailed);
  connect(m_x11Provider, &IScreenshotProvider::captureCancelled, this,
          &CaptureEngine::handleProviderCaptureCancelled);

  // Connect Screen Topology changes
  connect(m_geometryManager, &ScreenGeometryManager::screenTopologyChanged,
          this, &CaptureEngine::handleScreenTopologyChanged);
}

CaptureEngine::~CaptureEngine() {
  m_delayTimer.stop();
  if (m_imageWriter) {
    m_imageWriter->cleanupTempFiles();
  }
}

bool CaptureEngine::isCapturing() const { return m_isCapturing; }

QString CaptureEngine::lastCapturedFilePath() const {
  return m_lastCapturedFilePath;
}

QString CaptureEngine::frozenFramePath() const { return m_frozenFramePath; }

QImage CaptureEngine::lastCapturedImage() const {
  return m_imageWriter ? m_imageWriter->cachedImage() : QImage();
}

ScreenGeometryManager *CaptureEngine::geometryManager() const {
  return m_geometryManager;
}

SafeImageWriter *CaptureEngine::imageWriter() const { return m_imageWriter; }

void CaptureEngine::setCaptureOverrides(const CaptureOverrides &overrides) {
  setCaptureOverrides(overrides.saveDirectory, overrides.fileNameTemplate,
                      overrides.imageFormat, overrides.jpegQuality);
}

void CaptureEngine::setCaptureOverrides(const QString &saveDir,
                                        const QString &fileNameTemplate,
                                        const QString &imageFormat,
                                        int quality) {
  CaptureOverrides normalized;
  normalized.saveDirectory = saveDir.trimmed();
  normalized.fileNameTemplate = fileNameTemplate.trimmed();
  QString fmt = imageFormat.trimmed().toLower();
  if (fmt == QStringLiteral("jpeg")) {
    fmt = QStringLiteral("jpg");
  }
  if (fmt == QStringLiteral("png") || fmt == QStringLiteral("jpg") ||
      fmt == QStringLiteral("webp")) {
    normalized.imageFormat = fmt;
  }
  if (quality > 0) {
    normalized.jpegQuality = std::clamp(quality, 1, 100);
  }
  m_captureOverrides = normalized;
}

void CaptureEngine::clearCaptureOverrides() { m_captureOverrides = {}; }

const CaptureOverrides &CaptureEngine::captureOverrides() const {
  return m_captureOverrides;
}

bool CaptureEngine::hasLastRegion() const {
  if (!m_settings || !m_settings->lastRegion().isValid() ||
      !m_settings->lastRegionFrameSize().isValid()) {
    return false;
  }
  return m_geometryManager->isRegionValidInCurrentLayout(
      m_settings->lastRegion(), m_settings->lastRegionFrameSize());
}

void CaptureEngine::handleScreenTopologyChanged() {
  if (m_settings && m_settings->lastRegion().isValid()) {
    if (!m_geometryManager->isRegionValidInCurrentLayout(
            m_settings->lastRegion(), m_settings->lastRegionFrameSize())) {
      m_settings->setLastRegion({});
      emit lastRegionChanged();
    }
  }
}

IScreenshotProvider *CaptureEngine::activeProvider() const {
  const bool isWayland = QGuiApplication::platformName().contains(
      QStringLiteral("wayland"), Qt::CaseInsensitive);

  if (isWayland) {
    if (m_wlrProvider && m_wlrProvider->isAvailable()) {
      return m_wlrProvider;
    }
    if (m_portalProvider && m_portalProvider->isAvailable()) {
      return m_portalProvider;
    }
  }
  return m_x11Provider;
}

void CaptureEngine::requestRegionCapture(int delaySeconds) {
  requestRegionCaptureWithAction(delaySeconds, {});
}

void CaptureEngine::requestRegionCaptureWithAction(int delaySeconds,
                                                   const QString &action) {
  startCaptureWorkflow(CaptureMode::Region, delaySeconds, action, false);
}

void CaptureEngine::requestFullscreenCapture(int delaySeconds) {
  requestFullscreenCaptureWithAction(delaySeconds, {});
}

void CaptureEngine::requestFullscreenCaptureWithAction(int delaySeconds,
                                                       const QString &action) {
  startCaptureWorkflow(CaptureMode::Fullscreen, delaySeconds, action, false);
}

void CaptureEngine::requestWindowCapture(int delaySeconds) {
  requestWindowCaptureWithAction(delaySeconds, {});
}

void CaptureEngine::requestWindowCaptureWithAction(int delaySeconds,
                                                   const QString &action) {
  startCaptureWorkflow(CaptureMode::Window, delaySeconds, action, false);
}

void CaptureEngine::requestLastRegionCapture(int delaySeconds) {
  requestLastRegionCaptureWithAction(delaySeconds, {});
}

void CaptureEngine::requestLastRegionCaptureWithAction(int delaySeconds,
                                                       const QString &action) {
  if (!hasLastRegion()) {
    failCapture(
        tr("Önceki yakalama bölgesi mevcut ekran düzeninde geçerli değil."),
        CaptureErrorCode::InvalidImage);
    return;
  }
  startCaptureWorkflow(CaptureMode::Region, delaySeconds, action, true);
}

void CaptureEngine::requestMonitorCapture(int monitorIndex, int delaySeconds,
                                          const QString &action) {
  auto screens = QGuiApplication::screens();
  if (screens.isEmpty()) {
    failCapture(tr("Bağlı monitör bulunamadı."),
                CaptureErrorCode::InvalidImage);
    return;
  }

  const int clampedIndex =
      std::clamp(monitorIndex, 0, static_cast<int>(screens.size()) - 1);
  startCaptureWorkflow(CaptureMode::Fullscreen, delaySeconds, action, false,
                       clampedIndex);
}

void CaptureEngine::requestScrollingCapture(int delaySeconds) {
  // Region capture first to define scrolling container bounds
  requestRegionCapture(delaySeconds);
}

void CaptureEngine::startCaptureWorkflow(CaptureMode mode, int delaySeconds,
                                         const QString &action,
                                         bool isLastRegion, int monitorIndex) {
  if (m_isCapturing) {
    cancelCapture();
  }

  m_delayTimer.stop();
  m_isCapturing = true;
  m_pendingMode = mode;
  m_pendingAction = action;
  m_pendingLastRegion = isLastRegion;
  m_pendingMonitorIndex = monitorIndex;
  m_portalFallbackAttempted = false;
  m_currentProvider = nullptr;

  emit isCapturingChanged();
  emit captureUiShouldHide();
  emit captureProgress(10, tr("Yakalama başlatılıyor..."));

  // Give the compositor time to hide our window and any closing notification
  // popup (their fade-out animations) before the screen is read.
  const int clampedDelay = std::clamp(delaySeconds, 0, 3600);
  const int delayMs = clampedDelay > 0 ? (clampedDelay * 1000) : 400;
  m_delayTimer.start(delayMs);
}

void CaptureEngine::executeCapture(CaptureMode mode) {
  IScreenshotProvider *provider = activeProvider();
  if (!provider) {
    failCapture(tr("Kullanılabilir ekran görüntüsü sağlayıcısı bulunamadı."),
                CaptureErrorCode::PortalUnavailable);
    return;
  }

  emit captureProgress(30, tr("Ekran görüntüsü alınıyor..."));
  m_currentProvider = provider;
  provider->capture(mode);
}

void CaptureEngine::handleProviderCaptureReady(const QImage &image,
                                               const QRect &sourceRect) {
  Q_UNUSED(sourceRect)
  m_currentProvider = nullptr;

  if (image.isNull()) {
    failCapture(tr("Sağlayıcı geçersiz görsel döndürdü."),
                CaptureErrorCode::InvalidImage);
    return;
  }

  emit captureProgress(70, tr("Görsel işleniyor..."));

  // Check if specific monitor capture was requested
  if (m_pendingMonitorIndex >= 0) {
    auto screens = QGuiApplication::screens();
    if (m_pendingMonitorIndex < static_cast<int>(screens.size())) {
      const QRect screenGeom = screens[m_pendingMonitorIndex]->geometry();
      const QRect canvasGeom =
          m_geometryManager->logicalToVirtualCanvas(screenGeom);
      const QRect mappedGeom = m_geometryManager->mapOverlayToImage(
          canvasGeom, m_geometryManager->totalVirtualSize(), image.size());
      const QRect validGeom =
          m_geometryManager->sanitizeRegion(mappedGeom, image.size());
      if (validGeom.isEmpty()) {
        failCapture(tr("Seçilen monitör bölgesi geçersiz."),
                    CaptureErrorCode::InvalidImage);
        return;
      }
      QImage monitorImg = image.copy(validGeom);
      m_cachedDesktopFrame = monitorImg;
      m_imageWriter->setCachedImage(monitorImg);
      m_pendingMonitorIndex = -1;
      saveAndProcessResult(monitorImg, CaptureMode::Fullscreen, validGeom,
                           m_pendingAction);
      m_isCapturing = false;
      m_pendingAction.clear();
      emit isCapturingChanged();
      emit captureUiMayRestore();
      return;
    }
    m_pendingMonitorIndex = -1;
  }

  if (m_pendingMode == CaptureMode::Region) {
    if (m_pendingLastRegion) {
      if (!m_settings) {
        failCapture(tr("Önceki yakalama bölgesi ayarları okunamadı."),
                    CaptureErrorCode::InvalidImage);
        return;
      }
      const QRect lastReg = m_settings->lastRegion();
      const QSize savedFrameSize = m_settings->lastRegionFrameSize();
      const QRect mappedReg =
          (savedFrameSize.isValid() && !savedFrameSize.isEmpty() &&
           savedFrameSize != image.size())
              ? m_geometryManager->mapOverlayToImage(lastReg, savedFrameSize,
                                                     image.size())
              : lastReg;
      const QRect validReg =
          m_geometryManager->sanitizeRegion(mappedReg, image.size());
      if (validReg.isEmpty()) {
        failCapture(tr("Önceki yakalama bölgesi geçersiz."),
                    CaptureErrorCode::InvalidImage);
        return;
      }
      const QImage cropped = image.copy(validReg);
      m_imageWriter->setCachedImage(cropped);
      saveAndProcessResult(cropped, CaptureMode::Region, validReg,
                           m_pendingAction);
      m_isCapturing = false;
      m_pendingLastRegion = false;
      m_pendingAction.clear();
      emit isCapturingChanged();
      emit captureUiMayRestore();
      return;
    }

    m_cachedDesktopFrame = image;
    m_imageWriter->setCachedImage(image);

    // Give every overlay session a new URL. Rewriting the same path leaves a
    // QML Image displaying its already-decoded frame, even with cache=false.
    const QString previousFrozenFramePath = m_frozenFramePath;
    const QString nextFrozenFramePath = m_imageWriter->createTempFilePath(
        QStringLiteral("frozen_frame"), QStringLiteral(".png"));
    const SaveResult frozenFrameResult = m_imageWriter->writeImageAtomically(
        image, nextFrozenFramePath, QStringLiteral("PNG"), -1);
    if (!frozenFrameResult.success) {
      m_imageWriter->cleanupFile(nextFrozenFramePath);
      failCapture(tr("Seçim önizlemesi hazırlanamadı: %1")
                      .arg(frozenFrameResult.errorMessage),
                  frozenFrameResult.errorCode);
      return;
    }

    m_frozenFramePath = nextFrozenFramePath;
    emit frozenFrameChanged();
    m_imageWriter->cleanupFile(previousFrozenFramePath);

    emit openSniperOverlay(m_frozenFramePath, image.width(), image.height());
    return;
  }

  // Fullscreen or Window
  m_cachedDesktopFrame = image;
  m_imageWriter->setCachedImage(image);
  saveAndProcessResult(image, m_pendingMode, image.rect(), m_pendingAction);

  m_isCapturing = false;
  m_pendingAction.clear();
  emit isCapturingChanged();
  emit captureUiMayRestore();
}

void CaptureEngine::handleProviderCaptureFailed(const QString &errorMessage,
                                                CaptureErrorCode errorCode) {
  const bool wlrCanFallback =
      sender() == m_wlrProvider && !m_portalFallbackAttempted &&
      (errorCode == CaptureErrorCode::PortalUnavailable ||
       errorCode == CaptureErrorCode::PermissionDenied);
  if (wlrCanFallback) {
    m_portalFallbackAttempted = true;
    if (m_portalProvider && m_portalProvider->isAvailable()) {
      m_currentProvider = m_portalProvider;
      emit captureProgress(
          35, tr("Compositor protokolü kullanılamıyor; güvenli ekran yakalama "
                 "portalına geçiliyor..."));
      m_portalProvider->capture(m_pendingMode);
      return;
    }

    failCapture(
        tr("%1 XDG Desktop Portal ekran görüntüsü servisi de kullanılamıyor. "
           "Oturum portalını ve ekran yakalama izinlerini kontrol edin.")
            .arg(errorMessage),
        CaptureErrorCode::PortalUnavailable);
    return;
  }

  failCapture(errorMessage, errorCode);
}

void CaptureEngine::handleProviderCaptureCancelled() { cancelCapture(); }

void CaptureEngine::failCapture(const QString &message, CaptureErrorCode code) {
  m_delayTimer.stop();
  m_isCapturing = false;
  m_pendingLastRegion = false;
  m_pendingMonitorIndex = -1;
  m_pendingAction.clear();
  m_currentProvider = nullptr;
  m_portalFallbackAttempted = false;
  emit isCapturingChanged();
  emit captureError(message);
  emit captureErrorCode(message, code);
  emit captureUiMayRestore();
}

void CaptureEngine::processRegionSelected(int x, int y, int width, int height,
                                          const QString &action) {
  if (m_cachedDesktopFrame.isNull()) {
    emit closeSniperOverlay();
    m_isCapturing = false;
    m_pendingAction.clear();
    emit isCapturingChanged();
    emit captureCancelled();
    emit captureUiMayRestore();
    return;
  }

  QRect targetRect(x, y, width, height);
  targetRect = m_geometryManager->sanitizeRegion(targetRect,
                                                 m_cachedDesktopFrame.size());

  if (targetRect.width() <= 2 || targetRect.height() <= 2) {
    emit closeSniperOverlay();
    m_isCapturing = false;
    m_pendingAction.clear();
    emit isCapturingChanged();
    emit captureCancelled();
    emit captureUiMayRestore();
    return;
  }

  QImage cropped = m_cachedDesktopFrame.copy(targetRect);
  m_imageWriter->setCachedImage(cropped);

  if (m_settings) {
    m_settings->setLastRegionGeometry(targetRect, m_cachedDesktopFrame.size());
  }

  saveAndProcessResult(cropped, CaptureMode::Region, targetRect,
                       action.isEmpty() ? m_pendingAction : action);

  if (m_settings && m_settings->closeOverlayOnCapture()) {
    emit closeSniperOverlay();
  }

  m_isCapturing = false;
  m_pendingAction.clear();
  emit isCapturingChanged();
  emit captureUiMayRestore();
}

void CaptureEngine::processPolygonSelected(const QVariantList &points,
                                           const QString &action) {
  if (m_cachedDesktopFrame.isNull() || points.size() < 3) {
    cancelCapture();
    return;
  }

  QPolygonF polygon;
  for (const QVariant &ptVal : points) {
    const QVariantMap ptMap = ptVal.toMap();
    bool xOk = false;
    bool yOk = false;
    const double px = ptMap["x"].toDouble(&xOk);
    const double py = ptMap["y"].toDouble(&yOk);
    if (!xOk || !yOk || !std::isfinite(px) || !std::isfinite(py)) {
      continue;
    }
    polygon.append(QPointF(px, py));
  }

  if (polygon.size() < 3) {
    cancelCapture();
    return;
  }

  QRectF bRect = polygon.boundingRect();
  QRect boundInt =
      bRect.toAlignedRect().intersected(m_cachedDesktopFrame.rect());

  if (boundInt.width() <= 4 || boundInt.height() <= 4) {
    cancelCapture();
    return;
  }

  QImage cropped(boundInt.size(), QImage::Format_ARGB32_Premultiplied);
  cropped.fill(Qt::transparent);

  QPainter painter(&cropped);
  painter.setRenderHint(QPainter::Antialiasing, true);

  QPainterPath path;
  path.addPolygon(polygon.translated(-boundInt.topLeft()));
  painter.setClipPath(path);
  painter.drawImage(QPoint(0, 0), m_cachedDesktopFrame, boundInt);
  painter.end();

  m_imageWriter->setCachedImage(cropped);
  saveAndProcessResult(cropped, CaptureMode::Region, boundInt,
                       action.isEmpty() ? m_pendingAction : action);

  if (m_settings && m_settings->closeOverlayOnCapture()) {
    emit closeSniperOverlay();
  }

  m_isCapturing = false;
  m_pendingAction.clear();
  emit isCapturingChanged();
  emit captureUiMayRestore();
}

void CaptureEngine::cancelCapture() {
  if (m_cancelling) {
    return;
  }
  if (!m_isCapturing) {
    return;
  }
  m_cancelling = true;
  m_delayTimer.stop();

  IScreenshotProvider *provider = m_currentProvider;
  m_currentProvider = nullptr;
  if (provider) {
    provider->cancel();
  }

  emit closeSniperOverlay();
  m_isCapturing = false;
  m_pendingLastRegion = false;
  m_pendingAction.clear();
  m_pendingMonitorIndex = -1;
  m_portalFallbackAttempted = false;
  m_cancelling = false;
  emit isCapturingChanged();
  emit captureCancelled();
  emit captureUiMayRestore();
}

void CaptureEngine::finishForRecording() {
  m_delayTimer.stop();
  m_isCapturing = false;
  m_pendingLastRegion = false;
  m_pendingMonitorIndex = -1;
  m_pendingAction.clear();
  m_currentProvider = nullptr;
  m_portalFallbackAttempted = false;
  emit closeSniperOverlay();
  emit isCapturingChanged();
}

bool CaptureEngine::saveAndProcessResult(const QImage &image,
                                         CaptureMode /*mode*/,
                                         const QRect & /*sourceRect*/,
                                         const QString &action) {
  if (image.isNull() || !m_settings) {
    return false;
  }

  bool copied = false;
  bool saved = false;
  QString finalPath;

  const bool shouldCopy =
      action == QStringLiteral("copy") ||
      (action.isEmpty() && m_settings->autoCopyToClipboard());
  const bool shouldSave = action == QStringLiteral("save") ||
                          (action.isEmpty() && m_settings->autoSaveToDisk());

  if (!shouldCopy && !shouldSave) {
    emit captureError(tr("En az bir çıktı seçilmelidir: Pano veya Disk."));
    emit captureErrorCode(tr("En az bir çıktı seçilmelidir: Pano veya Disk."),
                          CaptureErrorCode::PermissionDenied);
    return false;
  }

  if (shouldCopy) {
    if (QClipboard *clipboard = QGuiApplication::clipboard()) {
      clipboard->setImage(image);
      copied = true;
    }
  }

  if (shouldSave) {
    finalPath = m_settings->generateFullPathWithOverrides(m_captureOverrides);
    const QString effectiveFormat = m_captureOverrides.imageFormat.isEmpty()
                                        ? m_settings->imageFormat()
                                        : m_captureOverrides.imageFormat;
    const QString fmt = effectiveFormat.toUpper();
    const int effectiveQuality = m_captureOverrides.jpegQuality > 0
                                     ? m_captureOverrides.jpegQuality
                                     : m_settings->jpegQuality();
    const int quality =
        (fmt == QStringLiteral("JPEG") || fmt == QStringLiteral("JPG") ||
         fmt == QStringLiteral("WEBP"))
            ? effectiveQuality
            : -1;

    const SaveResult saveRes =
        m_imageWriter->writeImageAtomically(image, finalPath, fmt, quality);

    if (saveRes.success) {
      saved = true;
      m_lastCapturedFilePath = finalPath;
      emit lastCaptureChanged();

      if (m_library) {
        m_library->refresh();
      }
    } else {
      finalPath.clear();
      emit captureError(saveRes.errorMessage);
      if (!copied) {
        emit captureErrorCode(saveRes.errorMessage, saveRes.errorCode);
      }
    }
  }

  if (!saved && !copied) {
    return false;
  }

  QFileInfo info(finalPath);
  emit captureProgress(100, tr("Tamamlandı"));
  emit captureSuccess(finalPath, info.fileName(), saved, copied);
  return true;
}

bool CaptureEngine::copyImageToClipboard(const QString &filePath) {
  QImage img(filePath);
  if (!img.isNull()) {
    QGuiApplication::clipboard()->setImage(img);
    return true;
  }
  return false;
}

bool CaptureEngine::copyTextToClipboard(const QString &text) {
  if (QClipboard *clipboard = QGuiApplication::clipboard()) {
    clipboard->setText(text);
    return true;
  }
  return false;
}

bool CaptureEngine::saveImageAs(const QString &sourcePath,
                                const QString &destinationPath) {
  const QImage image(sourcePath);
  const QString format = QFileInfo(destinationPath).suffix().toUpper();
  const SaveResult res = m_imageWriter->writeImageAtomically(
      image, destinationPath, format.isEmpty() ? QStringLiteral("PNG") : format,
      -1);
  return res.success;
}

QString CaptureEngine::colorAt(int x, int y) const {
  return colorAtFormat(x, y, QStringLiteral("HEX"));
}

QString CaptureEngine::colorAtFormat(int x, int y,
                                     const QString &format) const {
  if (m_cachedDesktopFrame.isNull() ||
      !m_cachedDesktopFrame.rect().contains(x, y)) {
    return {};
  }
  const QColor color = m_cachedDesktopFrame.pixelColor(x, y);
  const QString upperFmt = format.toUpper();

  if (upperFmt == "RGB") {
    return DesktopFeedback::formatColor(color, ColorFormat::Rgb);
  } else if (upperFmt == "HSL") {
    return DesktopFeedback::formatColor(color, ColorFormat::Hsl);
  }
  return DesktopFeedback::formatColor(color, ColorFormat::Hex);
}

bool CaptureEngine::copyColorAt(int x, int y) {
  return copyColorAtFormat(x, y, QStringLiteral("HEX"));
}

bool CaptureEngine::copyColorAtFormat(int x, int y, const QString &format) {
  const QString colorStr = colorAtFormat(x, y, format);
  if (colorStr.isEmpty()) {
    return false;
  }
  QGuiApplication::clipboard()->setText(colorStr);
  emit colorCopied(colorStr);
  return true;
}

} // namespace ro_screenshot
