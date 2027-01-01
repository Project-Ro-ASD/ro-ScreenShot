#include "ScrollingCaptureEngine.hpp"
#include <QPainter>
#include <algorithm>
#include <cstdlib>
#include <limits>

namespace ro_screenshot {

ScrollingCaptureEngine::ScrollingCaptureEngine(QObject *parent)
    : QObject(parent) {}

int ScrollingCaptureEngine::findVerticalOverlap(const QImage &topFrame,
                                                const QImage &bottomFrame,
                                                int maxSearch) {
  if (topFrame.isNull() || bottomFrame.isNull() || maxSearch <= 0)
    return 0;
  if (topFrame.width() != bottomFrame.width())
    return 0;

  const int w = topFrame.width();
  const int hTop = topFrame.height();
  const int hBottom = bottomFrame.height();

  const int searchLimit = std::min({maxSearch, hTop, hBottom});
  if (searchLimit < 20)
    return 0;

  // Extract and convert only the overlapping search bands
  const QImage f1 = topFrame.copy(0, hTop - searchLimit, w, searchLimit)
                        .convertToFormat(QImage::Format_Grayscale8);
  const QImage f2 = bottomFrame.copy(0, 0, w, searchLimit)
                        .convertToFormat(QImage::Format_Grayscale8);

  int bestOverlap = 0;
  double minDiff = 1e9;
  const int sampleStep = std::max(1, w / 40); // 40 horizontal samples

  // Test different vertical overlap heights (from 20px to searchLimit)
  for (int overlap = 20; overlap <= searchLimit; overlap += 2) {
    double totalDiff = 0.0;
    double sum1 = 0.0;
    double sumSq1 = 0.0;
    double horizEdgeSum = 0.0;
    double vertEdgeSum = 0.0;
    int horizEdgeSamples = 0;
    int vertEdgeSamples = 0;
    int samples = 0;
    const uchar *prevLine1 = nullptr;

    for (int y = 0; y < overlap; y += 2) {
      const uchar *line1 = f1.constScanLine(searchLimit - overlap + y);
      const uchar *line2 = f2.constScanLine(y);
      int prevVal1 = -1;

      for (int x = 0; x < w; x += sampleStep) {
        const int v1 = static_cast<int>(line1[x]);
        const int v2 = static_cast<int>(line2[x]);
        totalDiff += std::abs(v1 - v2);
        sum1 += static_cast<double>(v1);
        sumSq1 += static_cast<double>(v1 * v1);
        if (prevVal1 >= 0) {
          horizEdgeSum += std::abs(v1 - prevVal1);
          horizEdgeSamples++;
        }
        if (prevLine1 != nullptr) {
          vertEdgeSum += std::abs(v1 - static_cast<int>(prevLine1[x]));
          vertEdgeSamples++;
        }
        prevVal1 = v1;
        samples++;
      }
      prevLine1 = line1;
    }

    if (samples > 0) {
      const double invSamples = 1.0 / static_cast<double>(samples);
      const double mean1 = sum1 * invSamples;
      const double variance1 =
          std::max(0.0, (sumSq1 * invSamples) - (mean1 * mean1));
      const double avgHorizEdge =
          horizEdgeSamples > 0
              ? (horizEdgeSum / static_cast<double>(horizEdgeSamples))
              : 0.0;
      const double avgVertEdge =
          vertEdgeSamples > 0
              ? (vertEdgeSum / static_cast<double>(vertEdgeSamples))
              : 0.0;

      // Skip uniform / solid-color or vertically flat bands so we don't
      // falsely lock onto the 20px minimum overlap.
      constexpr double kMinVariance = 25.0;
      constexpr double kMinEdgeEnergy = 1.5;
      constexpr double kMinVertEdge = 0.25;
      if (variance1 < kMinVariance ||
          (avgHorizEdge + avgVertEdge) < kMinEdgeEnergy ||
          avgVertEdge < kMinVertEdge) {
        continue;
      }

      const double avgDiff = totalDiff * invSamples;
      if (avgDiff < minDiff) {
        minDiff = avgDiff;
        bestOverlap = overlap;
      }
    }
  }

  // If match error is sufficiently low (< 15 gray levels)
  if (minDiff < 15.0) {
    return bestOverlap;
  }
  return 0;
}

QImage ScrollingCaptureEngine::stitchFrames(const QVector<QImage> &frames,
                                            int maxOverlapSearch) {
  if (frames.isEmpty())
    return {};

  struct StitchSegment {
    const QImage *image{nullptr};
    int srcY{0};
    int height{0};
  };

  QVector<StitchSegment> segments;
  segments.reserve(frames.size());

  int maxW = 0;
  qint64 totalH = 0;
  const QImage *lastKept = nullptr;

  for (qsizetype i = 0; i < frames.size(); ++i) {
    const QImage &frame = frames[i];
    if (frame.isNull() || frame.width() <= 0 || frame.height() <= 0)
      continue;

    if (!lastKept) {
      segments.append({&frame, 0, frame.height()});
      maxW = frame.width();
      totalH = frame.height();
      lastKept = &frame;
      continue;
    }

    const int overlap = findVerticalOverlap(*lastKept, frame, maxOverlapSearch);
    const int appendHeight = frame.height() - overlap;
    if (appendHeight <= 0)
      continue;

    if (totalH > std::numeric_limits<int>::max() - appendHeight) {
      return {};
    }

    const qint64 nextTotalH = totalH + appendHeight;
    const int nextMaxW = std::max(maxW, frame.width());
    if (nextTotalH * static_cast<qint64>(nextMaxW) * 4 >
        static_cast<qint64>(std::numeric_limits<int>::max())) {
      return {};
    }

    segments.append({&frame, overlap, appendHeight});
    maxW = nextMaxW;
    totalH = nextTotalH;
    lastKept = &frame;
  }

  if (segments.isEmpty())
    return {};
  if (segments.size() == 1)
    return *segments.first().image;

  QImage stitched(maxW, static_cast<int>(totalH), QImage::Format_ARGB32);
  if (stitched.isNull())
    return {};
  stitched.fill(Qt::transparent);

  QPainter p(&stitched);
  if (!p.isActive())
    return {};

  int dstY = 0;
  for (const auto &seg : segments) {
    p.drawImage(0, dstY, *seg.image, 0, seg.srcY, seg.image->width(),
                seg.height);
    dstY += seg.height;
  }
  p.end();

  return stitched;
}

} // namespace ro_screenshot
