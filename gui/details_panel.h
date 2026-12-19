#pragma once

#include <QFrame>

#include "audit_model.h"

class QLabel;
class QPushButton;

namespace dater_gui {

class DetailsPanel : public QFrame {
 public:
  explicit DetailsPanel(QWidget* parent = nullptr);

  void clear();
  void setRow(const AuditRow& row);
  void setTechnicalVisible(bool visible);

 private:
  void setStatusPill(SetStatus status);

  QLabel* game_label_ = nullptr;
  QLabel* status_label_ = nullptr;
  QLabel* meta_label_ = nullptr;
  QLabel* path_value_ = nullptr;
  QLabel* expected_value_ = nullptr;
  QLabel* suggested_value_ = nullptr;
  QLabel* crc_value_ = nullptr;
  QLabel* sha1_value_ = nullptr;
  QLabel* md5_value_ = nullptr;
  QLabel* size_value_ = nullptr;
  QPushButton* tech_toggle_ = nullptr;
  QWidget* tech_content_ = nullptr;
};

}  // namespace dater_gui
