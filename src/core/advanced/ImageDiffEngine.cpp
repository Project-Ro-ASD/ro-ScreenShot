#include "ImageDiffEngine.hpp"
#include <QPainter>
#include <QPen>
#include <algorithm>
#include <cstdlib>

namespace ro_screenshot {

ImageDiffEngine::ImageDiffEngine(QObject *parent) : QObject(parent) {}

DiffResult ImageDiffEngine::compare(const QImage &imgA, const QImage &imgB,
                                    int colorThreshold,
                                    const QColor &diffColor) {
  DiffResult result;
  if (imgA.isNull() || imgB.isNull()) {
    result.dimensionsMatch = false;
    result.similarityPercent = 0.0;
    return result;
  }

  const int threshold = std::max(0, colorThreshold);
  const int w = std::max(imgA.width(), imgB.width());
  const int h = std::max(imgA.height(), imgB.height());

  result.dimensionsMatch =
      (imgA.width() == imgB.width() && imgA.height() == imgB.height());
  result.totalPixels = static_cast<qint64>(w) * static_cast<qint64>(h);

  const QImage a = imgA.convertToFormat(QImage::Format_ARGB32);
  const QImage b = imgB.convertToFormat(QImage::Format_ARGB32);

  result.diffImage = QImage(w, h, QImage::Format_ARGB32);
  result.diffImage.fill(Qt::transparent);

  const QRgb diffRgba = diffColor.rgba();
  qint64 diffCount = 0;

  for (int y = 0; y < h; ++y) {
    QRgb *dstLine = reinterpret_cast<QRgb *>(result.diffImage.scanLine(y));
    const QRgb *lineA = (y < a.height())
                            ? reinterpret_cast<const QRgb *>(a.constScanLine(y))
                            : nullptr;
    const QRgb *lineB = (y < b.height())
                            ? reinterpret_cast<const QRgb *>(b.constScanLine(y))
                            : nullptr;

    for (int x = 0; x < w; ++x) {
      if (!lineA || !lineB || x >= a.width() || x >= b.width()) {
        dstLine[x] = diffRgba;
        ++diffCount;
        continue;
      }

      const QRgb pxA = lineA[x];
      const QRgb pxB = lineB[x];

      const int dr = std::abs(qRed(pxA) - qRed(pxB));
      const int dg = std::abs(qGreen(pxA) - qGreen(pxB));
      const int db = std::abs(qBlue(pxA) - qBlue(pxB));
      const int da = std::abs(qAlpha(pxA) - qAlpha(pxB));

      if (dr > threshold || dg > threshold || db > threshold ||
          da > threshold) {
        dstLine[x] = diffRgba;
        ++diffCount;
      } else {
        // Dim unchanged pixel
        dstLine[x] = qRgba(qRed(pxA), qGreen(pxA), qBlue(pxA), 60);
      }
    }
  }

  result.differentPixels = diffCount;
  if (result.totalPixels > 0) {
    result.differencePercent = (static_cast<double>(diffCount) /
                                static_cast<double>(result.totalPixels)) *
                               100.0;
    result.similarityPercent = 100.0 - result.differencePercent;
  }

  // Render side-by-side
  result.sideBySideImage = QImage(w * 2 + 10, h, QImage::Format_ARGB32);
  result.sideBySideImage.fill(QColor("#0F172A"));
  QPainter painter(&result.sideBySideImage);
  painter.drawImage(0, 0, imgA);
  painter.drawImage(w + 10, 0, imgB);
  painter.end();

  return result;
}

QImage ImageDiffEngine::renderSplitView(const QImage &imgA, const QImage &imgB,
                                        double splitRatio,
                                        bool showDividerLine) {
  if (imgA.isNull())
    return imgB;
  if (imgB.isNull())
    return imgA;

  int w = std::max(imgA.width(), imgB.width());
  int h = std::max(imgA.height(), imgB.height());
  splitRatio = std::clamp(splitRatio, 0.0, 1.0);

  int splitX = static_cast<int>(w * splitRatio);

  QImage output(w, h, QImage::Format_ARGB32);
  output.fill(Qt::transparent);
  QPainter painter(&output);

  // Draw full Image B in background
  painter.drawImage(0, 0, imgB);

  // Clip and draw Image A on the left side
  painter.save();
  painter.setClipRect(0, 0, splitX, h);
  painter.drawImage(0, 0, imgA);
  painter.restore();

  // Draw vertical slider divider line
  if (showDividerLine) {
    painter.setPen(QPen(QColor("#38BDF8"), 2));
    painter.drawLine(splitX, 0, splitX, h);

    // Draw circular grab handle in the middle
    int handleY = h / 2;
    painter.setBrush(QColor("#38BDF8"));
    painter.setPen(QPen(Qt::white, 2));
    painter.drawEllipse(QPoint(splitX, handleY), 12, 12);
  }

  painter.end();
  return output;
}

} // namespace ro_screenshot
