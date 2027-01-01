#pragma once

#include <QFileInfo>
#include <QPainter>
#include <QQuickImageProvider>
#include <QSvgRenderer>
#include <algorithm>

namespace ro_screenshot {

class ThemeIconProvider final : public QQuickImageProvider {
public:
  ThemeIconProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}

  QImage requestImage(const QString &id, QSize *size,
                      const QSize &requestedSize) override {
    const QString name = QFileInfo(id.section('/', 1)).fileName();
    const QColor tint(QStringLiteral("#") + id.section('/', 0, 0));
    if (!name.startsWith(QStringLiteral("icon-")) ||
        !name.endsWith(QStringLiteral(".svg")) || !tint.isValid())
      return {};
    QSvgRenderer renderer(QStringLiteral(":/qt/qml/ro_screenshot/assets/") +
                          name);
    if (!renderer.isValid())
      return {};

    QSize dimensions(20, 20);
    if (requestedSize.width() > 0 && requestedSize.height() > 0) {
      dimensions = requestedSize;
    } else if (requestedSize.width() > 0) {
      dimensions = QSize(requestedSize.width(), requestedSize.width());
    } else if (requestedSize.height() > 0) {
      dimensions = QSize(requestedSize.height(), requestedSize.height());
    }
    dimensions.setWidth(std::clamp(dimensions.width(), 1, 512));
    dimensions.setHeight(std::clamp(dimensions.height(), 1, 512));

    QImage image(dimensions, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    renderer.render(&painter);
    painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
    painter.fillRect(image.rect(), tint);
    if (size)
      *size = image.size();
    return image;
  }
};

} // namespace ro_screenshot
