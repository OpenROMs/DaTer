#include "empty_state.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

#include "icon_loader.h"

namespace dater_gui {

EmptyStateWidget::EmptyStateWidget(QWidget* parent) : QWidget(parent) {
  setObjectName(QStringLiteral("EmptyState"));

  auto* outer = new QHBoxLayout(this);
  outer->setContentsMargins(28, 28, 28, 28);
  outer->addStretch(1);

  auto* column = new QVBoxLayout();
  column->setSpacing(10);
  column->setAlignment(Qt::AlignCenter);

  art_ = new QLabel(this);
  art_->setAlignment(Qt::AlignCenter);
  art_->setPixmap(mascotPixmap(QSize(176, 176)));
  column->addWidget(art_, 0, Qt::AlignHCenter);

  title_ = new QLabel(QStringLiteral("Run your first audit"), this);
  title_->setProperty("role", "h1");
  title_->setAlignment(Qt::AlignCenter);
  title_->setWordWrap(true);
  column->addWidget(title_);

  body_ = new QLabel(
      QStringLiteral("Choose a DAT and a ROM folder above. DaTer will verify "
                     "every set and keep the results table ready while it "
                     "works in the background."),
      this);
  body_->setProperty("role", "muted");
  body_->setAlignment(Qt::AlignCenter);
  body_->setWordWrap(true);
  body_->setMaximumWidth(480);
  column->addWidget(body_, 0, Qt::AlignHCenter);

  action_ = new QPushButton(QStringLiteral("Run your first audit"), this);
  action_->setObjectName(QStringLiteral("PrimaryButton"));
  action_->setCursor(Qt::PointingHandCursor);
  action_->setIcon(lucideIcon(QStringLiteral("scan-search"), QColor("#ffffff"), 18));
  action_->setIconSize(QSize(18, 18));
  action_text_ = action_->text();
  column->addSpacing(6);
  column->addWidget(action_, 0, Qt::AlignHCenter);

  outer->addLayout(column);
  outer->addStretch(1);

  connect(action_, &QPushButton::clicked, this, &EmptyStateWidget::runRequested);
}

void EmptyStateWidget::setMessage(const QString& title, const QString& body,
                                  const QString& action) {
  title_->setText(title);
  body_->setText(body);
  action_text_ = action;
  action_->setText(action);
}

void EmptyStateWidget::setBusy(bool busy) {
  action_->setEnabled(!busy);
  action_->setText(busy ? QStringLiteral("Auditing…") : action_text_);
}

void EmptyStateWidget::setActionEnabled(bool enabled) {
  action_->setEnabled(enabled);
}

}  // namespace dater_gui
