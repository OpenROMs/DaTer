#pragma once

#include <QWidget>

class QLabel;
class QPushButton;

namespace dater_gui {

class EmptyStateWidget : public QWidget {
  Q_OBJECT

 public:
  explicit EmptyStateWidget(QWidget* parent = nullptr);

  void setMessage(const QString& title, const QString& body,
                  const QString& action);
  void setBusy(bool busy);
  void setActionEnabled(bool enabled);

 signals:
  void runRequested();

 private:
  QLabel* art_ = nullptr;
  QLabel* title_ = nullptr;
  QLabel* body_ = nullptr;
  QPushButton* action_ = nullptr;
  QString action_text_;
};

}  // namespace dater_gui
