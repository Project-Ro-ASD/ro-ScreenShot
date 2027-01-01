#include "SmartWindowDetector.hpp"

namespace ro_screenshot {

SmartWindowDetector::SmartWindowDetector(QObject *parent) : QObject(parent) {}

QRect SmartWindowDetector::snapToWindowOrEdge(
    const QPoint &cursorPos, const QVector<QRect> &knownWindows,
    const QSize &screenSize, int snapThreshold) {
  const int threshold = snapThreshold < 0 ? 0 : snapThreshold;

  for (const QRect &win : knownWindows) {
    if (!win.isValid())
      continue;
    if (win.contains(cursorPos)) {
      return win;
    }
    if (win.adjusted(-threshold, -threshold, threshold, threshold)
            .contains(cursorPos)) {
      return win;
    }
  }

  const int screenW = screenSize.width() > 0 ? screenSize.width() : 0;
  const int screenH = screenSize.height() > 0 ? screenSize.height() : 0;
  const int halfW = screenW / 2;
  const int halfH = screenH / 2;
  const int remW = screenW - halfW;
  const int remH = screenH - halfH;

  if (cursorPos.x() < halfW && cursorPos.y() < halfH) {
    return QRect(0, 0, halfW, halfH);
  } else if (cursorPos.x() >= halfW && cursorPos.y() < halfH) {
    return QRect(halfW, 0, remW, halfH);
  } else if (cursorPos.x() < halfW && cursorPos.y() >= halfH) {
    return QRect(0, halfH, halfW, remH);
  } else {
    return QRect(halfW, halfH, remW, remH);
  }
}

QVector<QRect>
SmartWindowDetector::detectCandidateWindows(const QImage &desktopFrame,
                                            int /*minSize*/) {
  QVector<QRect> candidates;
  if (desktopFrame.isNull())
    return candidates;

  const int w = desktopFrame.width();
  const int h = desktopFrame.height();
  const int halfW = w / 2;

  candidates.append(QRect(0, 0, w, h));
  candidates.append(QRect(0, 0, halfW, h));
  candidates.append(QRect(halfW, 0, w - halfW, h));
  candidates.append(QRect(w / 4, h / 4, halfW, h / 2));
  candidates.append(QRect(w / 6, h / 6, (w * 2) / 3, (h * 2) / 3));

  return candidates;
}

} // namespace ro_screenshot
