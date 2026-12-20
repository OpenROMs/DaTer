#pragma once

#include <QWidget>

class QTabWidget;

namespace dater_gui {

class SettingsPage : public QWidget {
 public:
  explicit SettingsPage(QWidget* parent = nullptr);

  void showAboutTab();

 private:
  QTabWidget* tabs_ = nullptr;
};

}  // namespace dater_gui
