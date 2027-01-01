#include "X11FallbackProvider.hpp"
#include <QGuiApplication>
#include <QPainter>
#include <QPixmap>
#include <QProcess>
#include <QRegularExpression>
#include <QScreen>
#include <QStandardPaths>
#include <algorithm>
#include <cmath>

namespace ro_screenshot {

X11FallbackProvider::X11FallbackProvider(ScreenGeometryManager *geometryManager,
                                         QObject *parent)
    : IScreenshotProvider(parent), m_geometryManager(geometryManager) {}

bool X11FallbackProvider::isAvailable() const {
  if (QGuiApplication::platformName().contains(QStringLiteral("wayland"),
                                               Qt::CaseInsensitive)) {
    return false;
  }
  return !QGuiApplication::screens().isEmpty();
}

void X11FallbackProvider::capture(CaptureMode mode,
                                  const QVariantMap & /*options*/) {
  m_isCapturing = true;
  emit captureStarted(mode);

  QImage captured;
  QRect sourceRect;

  switch (mode) {
  case CaptureMode::Fullscreen:
  case CaptureMode::Region:
    captured = captureCombinedDesktop();
    if (!captured.isNull()) {
      sourceRect = captured.rect();
    }
    break;
  case CaptureMode::Window:
    captured = captureActiveWindow();
    if (!captured.isNull()) {
      sourceRect = captured.rect();
    }
    break;
  }

  m_isCapturing = false;

  if (captured.isNull()) {
    emit captureFailed(tr("Ekran görüntüsü yakalanamadı."),
                       CaptureErrorCode::InvalidImage);
    return;
  }

  emit captureReady(captured, sourceRect);
}

void X11FallbackProvider::cancel() {
  if (m_isCapturing) {
    m_isCapturing = false;
    emit captureCancelled();
  }
}

QImage X11FallbackProvider::captureCombinedDesktop() const {
  const auto screens = QGuiApplication::screens();
  if (screens.isEmpty()) {
    return {};
  }

  if (screens.size() == 1) {
    return screens.first()->grabWindow(0).toImage();
  }

  const QRect totalGeometry =
      m_geometryManager ? m_geometryManager->totalVirtualGeometry()
                        : [screens]() {
                            QRect t = screens.first()->geometry();
                            for (qsizetype i = 1; i < screens.size(); ++i)
                              t = t.united(screens[i]->geometry());
                            return t;
                          }();

  qreal maxDpr = 1.0;
  for (QScreen *screen : screens) {
    maxDpr = std::max(maxDpr, screen->devicePixelRatio());
  }

  const QSize physicalSize(
      static_cast<int>(std::round(totalGeometry.width() * maxDpr)),
      static_cast<int>(std::round(totalGeometry.height() * maxDpr)));
  QImage combined(physicalSize, QImage::Format_ARGB32_Premultiplied);
  combined.setDevicePixelRatio(maxDpr);
  combined.fill(Qt::black);

  QPainter painter(&combined);
  painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
  for (QScreen *screen : screens) {
    const QPixmap pix = screen->grabWindow(0);
    const QRect geom = screen->geometry();
    const QRect targetRect(geom.x() - totalGeometry.x(),
                           geom.y() - totalGeometry.y(), geom.width(),
                           geom.height());
    painter.drawPixmap(targetRect, pix);
  }
  painter.end();
  combined.setDevicePixelRatio(1.0);

  return combined;
}

QImage X11FallbackProvider::captureActiveScreen() const {
  QScreen *screen = m_geometryManager ? m_geometryManager->activeScreen()
                                      : QGuiApplication::primaryScreen();
  if (!screen) {
    return {};
  }
  return screen->grabWindow(0).toImage();
}

WId X11FallbackProvider::parseActiveWindowId(const QString &xpropOutput) {
  static const QRegularExpression re(
      QStringLiteral(R"(window\s+id\s*#\s*0x([0-9a-fA-F]+))"),
      QRegularExpression::CaseInsensitiveOption);
  const QRegularExpressionMatch match = re.match(xpropOutput);
  if (!match.hasMatch()) {
    return static_cast<WId>(0);
  }
  bool ok = false;
  const qulonglong rawId = match.captured(1).toULongLong(&ok, 16);
  if (!ok || rawId == 0ULL) {
    return static_cast<WId>(0);
  }
  return static_cast<WId>(rawId);
}

QImage X11FallbackProvider::captureActiveWindow() const {
  QScreen *screen = m_geometryManager ? m_geometryManager->activeScreen()
                                      : QGuiApplication::primaryScreen();
  if (!screen) {
    return {};
  }

  const QString xprop = QStandardPaths::findExecutable(QStringLiteral("xprop"));
  if (!xprop.isEmpty()) {
    QProcess proc;
    proc.start(xprop,
               {QStringLiteral("-root"), QStringLiteral("_NET_ACTIVE_WINDOW")});
    if (proc.waitForFinished(1000) &&
        proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0) {
      const WId activeWindowId =
          parseActiveWindowId(QString::fromUtf8(proc.readAllStandardOutput()));
      if (activeWindowId != static_cast<WId>(0)) {
        const QPixmap pix = screen->grabWindow(activeWindowId);
        if (!pix.isNull()) {
          return pix.toImage();
        }
      }
    } else if (proc.state() != QProcess::NotRunning) {
      proc.kill();
      proc.waitForFinished(200);
    }
  }

  // Safe fallback to active screen if xprop is unavailable or failed.
  return captureActiveScreen();
}

} // namespace ro_screenshot
