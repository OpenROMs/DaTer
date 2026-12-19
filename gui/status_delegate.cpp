#include "status_delegate.h"

#include <QApplication>
#include <QFontMetrics>
#include <QPainter>
#include <QStyle>
#include <QStyleOptionViewItem>

namespace dater_gui {
namespace {

struct PillColors {
  QColor background;
  QColor border;
  QColor text;
};

PillColors colorsFor(const QString& key) {
  if (key == QStringLiteral("correct")) {
    return {QColor("#143324"), QColor("#2f6f4f"), QColor("#6ee7a8")};
  }
  if (key == QStringLiteral("misnamed")) {
    return {QColor("#3a2d12"), QColor("#7a5a1f"), QColor("#fbbf24")};
  }
  if (key == QStringLiteral("bad")) {
    return {QColor("#3b1f24"), QColor("#7a2f3a"), QColor("#f87171")};
  }
  return {QColor("#242b36"), QColor("#475569"), QColor("#a8b6c8")};
}

}  // namespace

StatusDelegate::StatusDelegate(QObject* parent) : QStyledItemDelegate(parent) {}

void StatusDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option,
                           const QModelIndex& index) const {
  QStyleOptionViewItem opt = option;
  initStyleOption(&opt, index);
  const QString text = opt.text;
  opt.text.clear();
  const QWidget* widget = opt.widget;
  QStyle* style = widget != nullptr ? widget->style() : QApplication::style();
  style->drawControl(QStyle::CE_ItemViewItem, &opt, painter, widget);

  const PillColors colors = colorsFor(index.data(Qt::UserRole).toString());
  QFont font = opt.font;
  font.setBold(true);
  if (font.pointSizeF() > 0) {
    font.setPointSizeF(font.pointSizeF() * 0.92);
  }
  painter->save();
  painter->setRenderHint(QPainter::Antialiasing, true);
  painter->setFont(font);
  const QFontMetrics metrics(font);
  const int width = metrics.horizontalAdvance(text) + 22;
  const int height = metrics.height() + 8;
  const QRect pill(option.rect.center().x() - width / 2,
                   option.rect.center().y() - height / 2, width, height);
  painter->setPen(QPen(colors.border, 1));
  painter->setBrush(colors.background);
  painter->drawRoundedRect(pill, height / 2.0, height / 2.0);
  painter->setPen(colors.text);
  painter->drawText(pill, Qt::AlignCenter, text);
  painter->restore();
}

QSize StatusDelegate::sizeHint(const QStyleOptionViewItem& option,
                               const QModelIndex& index) const {
  QSize size = QStyledItemDelegate::sizeHint(option, index);
  size.setWidth(qMax(size.width(), 118));
  size.setHeight(qMax(size.height(), 38));
  return size;
}

}  // namespace dater_gui
