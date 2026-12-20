#include "icon_loader.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QPainter>
#include <QPointF>
#include <QRectF>
#include <QSizeF>
#include <QStringList>
#include <QSvgRenderer>
#include <QtGlobal>

namespace dater_gui {
namespace {

const QColor kDisabledIcon("#5b6b7f");

}  // namespace

QString assetPath(const QString& relative) {
  const QString app_dir = QCoreApplication::applicationDirPath();
  const QString cwd = QDir::currentPath();
  const QStringList candidates = {
      app_dir + QStringLiteral("/assets/") + relative,
      cwd + QStringLiteral("/assets/") + relative,
      app_dir + QStringLiteral("/../assets/") + relative,
      cwd + QStringLiteral("/../assets/") + relative,
  };
  for (const QString& candidate : candidates) {
    if (QFileInfo::exists(candidate)) return candidate;
  }
  return candidates.first();
}

QPixmap renderSvgPixmap(const QString& relative, const QSize& size,
                        const QColor& tint, qreal device_pixel_ratio) {
  QSvgRenderer renderer(assetPath(relative));
  if (!renderer.isValid() || size.isEmpty()) return {};

  const QSize pixel_size(qRound(size.width() * device_pixel_ratio),
                         qRound(size.height() * device_pixel_ratio));
  QPixmap pixmap(pixel_size);
  pixmap.fill(Qt::transparent);

  QPainter painter(&pixmap);
  painter.setRenderHint(QPainter::Antialiasing, true);
  painter.scale(device_pixel_ratio, device_pixel_ratio);
  renderer.render(&painter, QRectF(QPointF(0, 0), QSizeF(size)));
  if (tint.isValid()) {
    painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
    painter.fillRect(QRectF(QPointF(0, 0), QSizeF(size)), tint);
  }
  painter.end();

  pixmap.setDevicePixelRatio(device_pixel_ratio);
  return pixmap;
}

QIcon lucideIcon(const QString& name, const QColor& color, int size) {
  const QString path = QStringLiteral("icons/lucide/") + name + QStringLiteral(".svg");
  QIcon icon;
  icon.addPixmap(renderSvgPixmap(path, QSize(size, size), color), QIcon::Normal);
  icon.addPixmap(renderSvgPixmap(path, QSize(size, size), kDisabledIcon),
                 QIcon::Disabled);
  return icon;
}

QPixmap mascotPixmap(const QSize& size) {
  QPixmap source(assetPath(QStringLiteral("branding/deta-mascot.png")));
  if (source.isNull() || size.isEmpty()) return {};
  constexpr qreal kDpr = 2.0;
  const QSize target(qRound(size.width() * kDpr), qRound(size.height() * kDpr));
  QPixmap scaled = source.scaled(target, Qt::KeepAspectRatio,
                                 Qt::SmoothTransformation);
  scaled.setDevicePixelRatio(kDpr);
  return scaled;
}

QPixmap brandMarkPixmap(const QSize& size) {
  return renderSvgPixmap(QStringLiteral("branding/deta-mark.svg"), size);
}

}  // namespace dater_gui
