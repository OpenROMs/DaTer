#pragma once

#include <QFrame>

class QLabel;
class QProgressBar;
class QPushButton;

namespace dater_gui {

class ProgressPanel : public QFrame {
 public:
  explicit ProgressPanel(QWidget* parent = nullptr);

  void setProgress(int value, const QString& status, const QString& detail);
  void setRunning(bool running);
  void setMockControlsEnabled(bool enabled);

 private:
  QLabel* title_ = nullptr;
  QLabel* detail_ = nullptr;
  QLabel* elapsed_ = nullptr;
  QProgressBar* progress_ = nullptr;
  QPushButton* pause_ = nullptr;
  QPushButton* cancel_ = nullptr;
};

}  // namespace dater_gui
