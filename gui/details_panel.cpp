#include "details_panel.h"

#include <QFontDatabase>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QStyle>
#include <QVBoxLayout>

namespace dater_gui {
namespace {

QLabel* makeValue(QWidget* parent, bool monospace = false) {
  auto* label = new QLabel(QStringLiteral("—"), parent);
  label->setWordWrap(true);
  label->setTextInteractionFlags(Qt::TextSelectableByMouse);
  if (monospace) {
    label->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
  }
  return label;
}

}  // namespace

DetailsPanel::DetailsPanel(QWidget* parent) : QFrame(parent) {
  setObjectName(QStringLiteral("DetailsPanel"));
  setMinimumWidth(320);
  setMaximumWidth(430);

  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(18, 18, 18, 18);
  layout->setSpacing(12);

  auto* title = new QLabel(QStringLiteral("Details"), this);
  title->setProperty("role", "h2");
  layout->addWidget(title);

  auto* header = new QHBoxLayout();
  header->setSpacing(10);
  game_label_ = new QLabel(QStringLiteral("Select a game"), this);
  game_label_->setProperty("role", "h2");
  game_label_->setWordWrap(true);
  status_label_ = new QLabel(QStringLiteral("—"), this);
  status_label_->setProperty("pill", "missing");
  header->addWidget(game_label_, 1);
  header->addWidget(status_label_, 0, Qt::AlignTop);
  layout->addLayout(header);

  meta_label_ = new QLabel(QStringLiteral("Match metadata appears here."), this);
  meta_label_->setProperty("role", "muted");
  meta_label_->setWordWrap(true);
  layout->addWidget(meta_label_);

  auto* form = new QFormLayout();
  form->setContentsMargins(0, 4, 0, 0);
  form->setHorizontalSpacing(12);
  form->setVerticalSpacing(9);
  form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

  path_value_ = makeValue(this);
  expected_value_ = makeValue(this);
  suggested_value_ = makeValue(this);
  form->addRow(QStringLiteral("Matched path"), path_value_);
  form->addRow(QStringLiteral("Expected name"), expected_value_);
  form->addRow(QStringLiteral("Suggested rename"), suggested_value_);
  layout->addLayout(form);

  tech_toggle_ = new QPushButton(QStringLiteral("Show technical details"), this);
  tech_toggle_->setObjectName(QStringLiteral("TechToggle"));
  tech_toggle_->setCheckable(true);
  tech_toggle_->setCursor(Qt::PointingHandCursor);
  layout->addWidget(tech_toggle_);

  tech_content_ = new QWidget(this);
  auto* tech_form = new QFormLayout(tech_content_);
  tech_form->setContentsMargins(0, 0, 0, 0);
  tech_form->setHorizontalSpacing(12);
  tech_form->setVerticalSpacing(9);
  tech_form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
  crc_value_ = makeValue(tech_content_, true);
  sha1_value_ = makeValue(tech_content_, true);
  md5_value_ = makeValue(tech_content_, true);
  size_value_ = makeValue(tech_content_, true);
  tech_form->addRow(QStringLiteral("CRC32"), crc_value_);
  tech_form->addRow(QStringLiteral("SHA1"), sha1_value_);
  tech_form->addRow(QStringLiteral("MD5"), md5_value_);
  tech_form->addRow(QStringLiteral("Size"), size_value_);
  tech_content_->hide();
  layout->addWidget(tech_content_);

  layout->addStretch(1);

  connect(tech_toggle_, &QPushButton::toggled, this, [this](bool checked) {
    tech_content_->setVisible(checked);
    tech_toggle_->setText(checked ? QStringLiteral("Hide technical details")
                                  : QStringLiteral("Show technical details"));
  });
}

void DetailsPanel::clear() {
  game_label_->setText(QStringLiteral("Select a game"));
  setStatusPill(SetStatus::Missing);
  status_label_->setText(QStringLiteral("—"));
  meta_label_->setText(QStringLiteral("Match metadata appears here."));
  path_value_->setText(QStringLiteral("—"));
  expected_value_->setText(QStringLiteral("—"));
  suggested_value_->setText(QStringLiteral("—"));
  crc_value_->setText(QStringLiteral("—"));
  sha1_value_->setText(QStringLiteral("—"));
  md5_value_->setText(QStringLiteral("—"));
  size_value_->setText(QStringLiteral("—"));
}

void DetailsPanel::setRow(const AuditRow& row) {
  game_label_->setText(row.game);
  setStatusPill(row.status);
  status_label_->setText(statusName(row.status));
  meta_label_->setText(QStringLiteral("%1 · %2 file%3")
                           .arg(row.system)
                           .arg(row.files)
                           .arg(row.files == 1 ? QString() : QStringLiteral("s")));
  path_value_->setText(row.path.isEmpty() ? QStringLiteral("—") : row.path);
  expected_value_->setText(row.expected.isEmpty() ? QStringLiteral("—") : row.expected);
  suggested_value_->setText(row.suggested.isEmpty() ? QStringLiteral("—") : row.suggested);
  crc_value_->setText(row.crc.isEmpty() ? QStringLiteral("—") : row.crc);
  sha1_value_->setText(row.sha1.isEmpty() ? QStringLiteral("—") : row.sha1);
  md5_value_->setText(row.md5.isEmpty() ? QStringLiteral("—") : row.md5);
  size_value_->setText(row.size.isEmpty() ? QStringLiteral("—") : row.size);
}

void DetailsPanel::setTechnicalVisible(bool visible) {
  tech_toggle_->setChecked(visible);
  tech_content_->setVisible(visible);
  tech_toggle_->setText(visible ? QStringLiteral("Hide technical details")
                                : QStringLiteral("Show technical details"));
}

void DetailsPanel::setStatusPill(SetStatus status) {
  status_label_->setProperty("pill", statusKey(status));
  status_label_->style()->unpolish(status_label_);
  status_label_->style()->polish(status_label_);
}

}  // namespace dater_gui
