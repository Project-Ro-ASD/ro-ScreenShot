#include "AccessibilityAnalyzer.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace ro_screenshot {

namespace {

constexpr std::size_t kLinearToSrgbLutSize = 4096;

const std::array<double, 256> &srgbToLinearTable() {
  static const std::array<double, 256> srgbToLinear = []() {
    std::array<double, 256> table{};
    for (std::size_t i = 0; i < table.size(); ++i) {
      const double c = static_cast<double>(i) / 255.0;
      table[i] =
          (c <= 0.04045) ? (c / 12.92) : std::pow((c + 0.055) / 1.055, 2.4);
    }
    return table;
  }();
  return srgbToLinear;
}

const std::array<std::uint8_t, kLinearToSrgbLutSize> &linearToSrgbTable() {
  static const std::array<std::uint8_t, kLinearToSrgbLutSize> linearToSrgb =
      []() {
        std::array<std::uint8_t, kLinearToSrgbLutSize> table{};
        constexpr double maxIdx = static_cast<double>(kLinearToSrgbLutSize - 1);
        for (std::size_t i = 0; i < table.size(); ++i) {
          const double c = static_cast<double>(i) / maxIdx;
          const double srgb = (c <= 0.0031308)
                                  ? (c * 12.92)
                                  : (1.055 * std::pow(c, 1.0 / 2.4) - 0.055);
          table[i] = static_cast<std::uint8_t>(
              std::clamp(std::lround(srgb * 255.0), 0L, 255L));
        }
        return table;
      }();
  return linearToSrgb;
}

inline int
linearToSrgbByte(double linear,
                 const std::array<std::uint8_t, kLinearToSrgbLutSize> &lut) {
  const double clamped = std::clamp(linear, 0.0, 1.0);
  const auto idx = static_cast<std::size_t>(
      clamped * static_cast<double>(kLinearToSrgbLutSize - 1) + 0.5);
  return static_cast<int>(lut[idx]);
}

double srgbToLinearExact(double c) {
  c = std::clamp(c, 0.0, 1.0);
  if (c <= 0.04045) {
    return c / 12.92;
  }
  return std::pow((c + 0.055) / 1.055, 2.4);
}

std::array<double, 9> cvdMatrix(ColorBlindnessType type) {
  switch (type) {
  case ColorBlindnessType::Protanopia: // Red-blind
    return {0.56667, 0.43333, 0.0,     0.55833, 0.44167,
            0.0,     0.0,     0.24167, 0.75833};
  case ColorBlindnessType::Deuteranopia: // Green-blind
    return {0.625, 0.375, 0.0, 0.70, 0.30, 0.0, 0.0, 0.30, 0.70};
  case ColorBlindnessType::Tritanopia: // Blue-blind
    return {0.95, 0.05, 0.0, 0.0, 0.43333, 0.56667, 0.0, 0.475, 0.525};
  case ColorBlindnessType::Achromatopsia: // Monochromacy (linear luminance)
    return {0.2126, 0.7152, 0.0722, 0.2126, 0.7152,
            0.0722, 0.2126, 0.7152, 0.0722};
  default:
    return {1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0};
  }
}

} // namespace

AccessibilityAnalyzer::AccessibilityAnalyzer(QObject *parent)
    : QObject(parent) {}

double AccessibilityAnalyzer::relativeLuminance(const QColor &c) {
  const double r = srgbToLinearExact(static_cast<double>(c.redF()));
  const double g = srgbToLinearExact(static_cast<double>(c.greenF()));
  const double b = srgbToLinearExact(static_cast<double>(c.blueF()));

  return 0.2126 * r + 0.7152 * g + 0.0722 * b;
}

WcagContrastResult AccessibilityAnalyzer::evaluateContrast(const QColor &fg,
                                                           const QColor &bg) {
  WcagContrastResult res;
  res.foreground = fg;
  res.background = bg;

  // Alpha-composite translucent foreground over background
  QColor effectiveFg = fg;
  const double alpha = std::clamp(static_cast<double>(fg.alphaF()), 0.0, 1.0);
  if (alpha < 1.0) {
    const double invAlpha = 1.0 - alpha;
    effectiveFg = QColor::fromRgbF(
        static_cast<float>(static_cast<double>(fg.redF()) * alpha +
                           static_cast<double>(bg.redF()) * invAlpha),
        static_cast<float>(static_cast<double>(fg.greenF()) * alpha +
                           static_cast<double>(bg.greenF()) * invAlpha),
        static_cast<float>(static_cast<double>(fg.blueF()) * alpha +
                           static_cast<double>(bg.blueF()) * invAlpha),
        1.0f);
  }

  double l1 = relativeLuminance(effectiveFg);
  double l2 = relativeLuminance(bg);

  if (l1 < l2)
    std::swap(l1, l2);

  res.ratio = (l1 + 0.05) / (l2 + 0.05);
  res.passesAaNormal = (res.ratio >= 4.5);
  res.passesAaLarge = (res.ratio >= 3.0);
  res.passesAaaNormal = (res.ratio >= 7.0);
  res.passesAaaLarge = (res.ratio >= 4.5);

  if (res.passesAaaNormal) {
    res.grade = QStringLiteral("AAA");
  } else if (res.passesAaNormal) {
    res.grade = QStringLiteral("AA");
  } else if (res.passesAaLarge) {
    res.grade = QStringLiteral("AA (Large Text Only)");
  } else {
    res.grade = QStringLiteral("Fail");
  }

  return res;
}

QColor AccessibilityAnalyzer::simulateColor(const QColor &c,
                                            ColorBlindnessType type) {
  if (type == ColorBlindnessType::None)
    return c;

  const auto &toLinear = srgbToLinearTable();
  const auto &toSrgb = linearToSrgbTable();
  const auto m = cvdMatrix(type);

  // Linearize sRGB via 256-entry LUT before applying CVD simulation matrices
  const double r =
      toLinear[static_cast<std::size_t>(std::clamp(c.red(), 0, 255))];
  const double g =
      toLinear[static_cast<std::size_t>(std::clamp(c.green(), 0, 255))];
  const double b =
      toLinear[static_cast<std::size_t>(std::clamp(c.blue(), 0, 255))];

  const double nr = m[0] * r + m[1] * g + m[2] * b;
  const double ng = m[3] * r + m[4] * g + m[5] * b;
  const double nb = m[6] * r + m[7] * g + m[8] * b;

  return QColor(linearToSrgbByte(nr, toSrgb), linearToSrgbByte(ng, toSrgb),
                linearToSrgbByte(nb, toSrgb), c.alpha());
}

QImage AccessibilityAnalyzer::simulateColorBlindness(const QImage &source,
                                                     ColorBlindnessType type) {
  if (source.isNull() || type == ColorBlindnessType::None)
    return source;

  const auto &toLinear = srgbToLinearTable();
  const auto &toSrgb = linearToSrgbTable();
  const auto m = cvdMatrix(type);

  QImage sim = source.convertToFormat(QImage::Format_ARGB32);
  const int height = sim.height();
  const int width = sim.width();
  for (int y = 0; y < height; ++y) {
    QRgb *line = reinterpret_cast<QRgb *>(sim.scanLine(y));
    for (int x = 0; x < width; ++x) {
      const QRgb px = line[x];
      const double r = toLinear[static_cast<std::size_t>(qRed(px))];
      const double g = toLinear[static_cast<std::size_t>(qGreen(px))];
      const double b = toLinear[static_cast<std::size_t>(qBlue(px))];
      const double nr = m[0] * r + m[1] * g + m[2] * b;
      const double ng = m[3] * r + m[4] * g + m[5] * b;
      const double nb = m[6] * r + m[7] * g + m[8] * b;
      line[x] =
          qRgba(linearToSrgbByte(nr, toSrgb), linearToSrgbByte(ng, toSrgb),
                linearToSrgbByte(nb, toSrgb), qAlpha(px));
    }
  }
  return sim;
}

} // namespace ro_screenshot
