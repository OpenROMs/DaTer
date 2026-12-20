#include "progress_panel.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QVBoxLayout>

#include "icon_loader.h"

namespace dater_gui {

ProgressPanel::ProgressPanel(QWidget* parent) : QFrame(parent) {
  setObjectName(QStringLiteral("ProgressPanel"));

  auto* outer = new QHBoxLayout(this);
  outer->setContentsMargins(16, 12, 16, 12);
  outer->setSpacing(16);

  auto* text = new QVBoxLayout();
  text->setSpacing(3);
  title_ = new QLabel(QStringLiteral("Audit in progress"), this);
  title_->setProperty("role", "h2");
  detail_ = new QLabel(QStringLiteral("Scanning folder…"), this);
  detail_->setProperty("role", "muted");
  detail_->setWordWrap(true);
  text->addWidget(title_);
  text->addWidget(detail_);
  outer->addLayout(text, 2);

  auto* progress_column = new QVBoxLayout();
  progress_column->setSpacing(4);
  progress_ = new QProgressBar(this);
  progress_->setRange(0, 100);
  progress_->setValue(0);
  progress_->setTextVisible(true);
  progress_->setMinimumWidth(300);
  elapsed_ = new QLabel(QStringLiteral("Elapsed 00:18"), this);
  elapsed_->setProperty("role", "muted");
  progress_column->addWidget(progress_);
  progress_column->addWidget(elapsed_, 0, Qt::AlignTrailing);
  outer->addLayout(progress_column, 3);

  auto* actions = new QHBoxLayout();
  actions->setSpacing(8);
  pause_ = new QPushButton(QStringLiteral("Pause"), this);
  pause_->setObjectName(QStringLiteral("GhostButton"));
  pause_->setCheckable(true);
  pause_->setIcon(lucideIcon(QStringLiteral("pause"), QColor("#8fb4ff"), 16));
  pause_->setIconSize(QSize(16, 16));
  pause_->setToolTip(QStringLiteral("Mockup control; real pause/resume is not wired yet."));
  cancel_ = new QPushButton(QStringLiteral("Cancel"), this);
  cancel_->setObjectName(QStringLiteral("GhostButton"));
  cancel_->setIcon(lucideIcon(QStringLiteral("x"), QColor("#8fb4ff"), 16));
  cancel_->setIconSize(QSize(16, 16));
  cancel_->setToolTip(QStringLiteral("Mockup control; real cancellation is not wired yet."));
  actions->addWidget(pause_);
  actions->addWidget(cancel_);
  outer->addLayout(actions, 0);

  connect(pause_, &QPushButton::toggled, this, [this](bool paused) {
    pause_->setText(paused ? QStringLiteral("Resume") : QStringLiteral("Pause"));
    detail_->setText(paused ? QStringLiteral("Paused — the UI stays interactive.")
                            : QStringLiteral("Audit continues in the background."));
  });
  connect(cancel_, &QPushButton::clicked, this, [this] {
    title_->setText(QStringLiteral("Audit cancelled"));
    detail_->setText(QStringLiteral("No files were changed."));
    progress_->setValue(0);
    setRunning(false);
  });
}

void ProgressPanel::setProgress(int value, const QString& status,
                                const QString& detail) {
  progress_->setValue(qBound(0, value, 100));
  title_->setText(status);
  detail_->setText(detail);
}

void ProgressPanel::setRunning(bool running) {
  pause_->setEnabled(running);
  cancel_->setEnabled(running);
  if (!running) {
    pause_->setChecked(false);
  }
}

void ProgressPanel::setMockControlsEnabled(bool enabled) {
  pause_->setEnabled(enabled);
  cancel_->setEnabled(enabled);
}

}  // namespace dater_gui
