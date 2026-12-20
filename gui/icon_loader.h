#pragma once

#include <QColor>
#include <QIcon>
#include <QPixmap>
#include <QSize>
#include <QString>

namespace dater_gui {

QString assetPath(const QString& relative);
QPixmap renderSvgPixmap(const QString& relative, const QSize& size,
                        const QColor& tint = QColor(), qreal device_pixel_ratio = 2.0);
QIcon lucideIcon(const QString& name, const QColor& color, int size = 16);
QPixmap mascotPixmap(const QSize& size);
QPixmap brandMarkPixmap(const QSize& size);

}  // namespace dater_gui
