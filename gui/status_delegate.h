#pragma once

#include <QStyledItemDelegate>

namespace dater_gui {

class StatusDelegate : public QStyledItemDelegate {
 public:
  explicit StatusDelegate(QObject* parent = nullptr);

  void paint(QPainter* painter, const QStyleOptionViewItem& option,
             const QModelIndex& index) const override;
  QSize sizeHint(const QStyleOptionViewItem& option,
                 const QModelIndex& index) const override;
};

}  // namespace dater_gui
