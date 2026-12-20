#include "main_window.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QButtonGroup>
#include <QComboBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFrame>
#include <QGridLayout>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPushButton>
#include <QSet>
#include <QSplitter>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTimer>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

#include "dater.h"
#include "details_panel.h"
#include "empty_state.h"
#include "icon_loader.h"
#include "progress_panel.h"
#include "settings_page.h"
#include "status_delegate.h"

namespace dater_gui {
namespace {

SetStatus statusFromJson(const QString& value) {
  if (value == QStringLiteral("correct")) return SetStatus::Correct;
  if (value == QStringLiteral("misnamed")) return SetStatus::Misnamed;
  if (value == QStringLiteral("bad")) return SetStatus::Bad;
  return SetStatus::Missing;
}

QString humanBytes(qint64 bytes) {
  if (bytes <= 0) return QStringLiteral("—");
  const double value = static_cast<double>(bytes);
  if (bytes >= (qint64{1} << 30)) {
    return QString::number(value / static_cast<double>(qint64{1} << 30), 'f', 1) +
           QStringLiteral(" GiB");
  }
  if (bytes >= (qint64{1} << 20)) {
    return QString::number(value / static_cast<double>(qint64{1} << 20), 'f', 1) +
           QStringLiteral(" MiB");
  }
  if (bytes >= (qint64{1} << 10)) {
    return QString::number(value / static_cast<double>(qint64{1} << 10), 'f', 1) +
           QStringLiteral(" KiB");
  }
  return QStringLiteral("%1 B").arg(bytes);
}

QLabel* fieldLabel(const QString& text, QWidget* parent) {
  auto* label = new QLabel(text, parent);
  label->setProperty("role", "field-label");
  return label;
}

QString valueOrDash(const QJsonObject& object, const QString& key) {
  const QJsonValue value = object.value(key);
  if (value.isNull() || value.isUndefined()) return QStringLiteral("—");
  return value.toString();
}

}  // namespace

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
  setWindowTitle(QStringLiteral("DaTer — ROM Auditor"));
  resize(1440, 920);
  setMinimumSize(1100, 720);

  auto* root = new QWidget(this);
  root->setObjectName(QStringLiteral("Root"));
  auto* root_layout = new QHBoxLayout(root);
  root_layout->setContentsMargins(0, 0, 0, 0);
  root_layout->setSpacing(0);
  root_layout->addWidget(createSidebar());

  pages_ = new QStackedWidget(root);
  pages_->addWidget(createAuditPage());
  settings_page_ = new SettingsPage(pages_);
  pages_->addWidget(settings_page_);
  root_layout->addWidget(pages_, 1);
  setCentralWidget(root);

  progress_timer_ = new QTimer(this);
  connect(progress_timer_, &QTimer::timeout, this, [this] {
    if (!audit_running_) return;
    progress_value_ = qMin(progress_value_ + 3, 92);
    progress_->setProgress(progress_value_, QStringLiteral("Auditing…"),
                           QStringLiteral("Scanning and hashing in the background."));
  });
  connect(&watcher_, &QFutureWatcher<AuditResult>::finished, this,
          &MainWindow::auditFinished);

  statusBar()->setLayoutDirection(Qt::LeftToRight);
  statusBar()->setContentsMargins(8, 0, 8, 0);
  statusBar()->showMessage(
      QStringLiteral("No audit run yet — choose a DAT and ROM folder, then run an audit"));
  showEmptyState();
  showPage(0);
}

QWidget* MainWindow::createSidebar() {
  auto* sidebar = new QFrame(this);
  sidebar->setObjectName(QStringLiteral("Sidebar"));
  sidebar->setFixedWidth(224);

  auto* layout = new QVBoxLayout(sidebar);
  layout->setContentsMargins(16, 22, 16, 18);
  layout->setSpacing(10);

  auto* brand = new QHBoxLayout();
  brand->setSpacing(10);
  auto* mark = new QLabel(sidebar);
  mark->setObjectName(QStringLiteral("BrandMark"));
  mark->setAlignment(Qt::AlignCenter);
  mark->setFixedSize(44, 44);
  mark->setPixmap(brandMarkPixmap(QSize(44, 44)));
  mark->setToolTip(QStringLiteral("DeTa, the DaTer mascot"));
  auto* brand_text = new QVBoxLayout();
  brand_text->setSpacing(0);
  auto* name = new QLabel(QStringLiteral("DaTer"), sidebar);
  name->setProperty("role", "brand");
  auto* sub = new QLabel(QStringLiteral("ROM auditor"), sidebar);
  sub->setProperty("role", "brand-sub");
  brand_text->addWidget(name);
  brand_text->addWidget(sub);
  brand->addWidget(mark, 0, Qt::AlignVCenter);
  brand->addLayout(brand_text, 1);
  layout->addLayout(brand);
  layout->addSpacing(14);

  auto* section = new QLabel(QStringLiteral("WORKSPACE"), sidebar);
  section->setProperty("role", "nav-section");
  layout->addWidget(section);
  layout->addSpacing(4);

  audit_nav_ = new QPushButton(QStringLiteral("Audit"), sidebar);
  audit_nav_->setObjectName(QStringLiteral("NavButton"));
  audit_nav_->setCheckable(true);
  audit_nav_->setCursor(Qt::PointingHandCursor);
  audit_nav_->setIcon(lucideIcon(QStringLiteral("clipboard-check"), QColor("#9fb0c4"), 18));
  audit_nav_->setIconSize(QSize(18, 18));
  audit_nav_->setToolTip(QStringLiteral("Audit workspace"));
  settings_nav_ = new QPushButton(QStringLiteral("Settings"), sidebar);
  settings_nav_->setObjectName(QStringLiteral("NavButton"));
  settings_nav_->setCheckable(true);
  settings_nav_->setCursor(Qt::PointingHandCursor);
  settings_nav_->setIcon(lucideIcon(QStringLiteral("settings"), QColor("#9fb0c4"), 18));
  settings_nav_->setIconSize(QSize(18, 18));
  settings_nav_->setToolTip(QStringLiteral("Theme, audit defaults and About"));

  auto* group = new QButtonGroup(sidebar);
  group->setExclusive(true);
  group->addButton(audit_nav_);
  group->addButton(settings_nav_);
  layout->addWidget(audit_nav_);
  layout->addWidget(settings_nav_);
  layout->addStretch(1);

  auto* divider = new QFrame(sidebar);
  divider->setProperty("divider", true);
  divider->setFixedHeight(1);
  layout->addWidget(divider);
  layout->addSpacing(8);

  auto* version = new QLabel(QStringLiteral("Visual mockup v%1").arg(QStringLiteral(DATER_VERSION)),
                             sidebar);
  version->setProperty("role", "muted");
  layout->addWidget(version);
  auto* core = new QLabel(QStringLiteral("C ABI %1").arg(QString::fromLatin1(dater_version())),
                          sidebar);
  core->setProperty("chip", true);
  core->setAlignment(Qt::AlignCenter);
  layout->addWidget(core);

  connect(audit_nav_, &QPushButton::clicked, this, [this] { showPage(0); });
  connect(settings_nav_, &QPushButton::clicked, this, [this] { showPage(1); });
  return sidebar;
}

QWidget* MainWindow::createAuditPage() {
  auto* page = new QWidget(this);
  auto* layout = new QVBoxLayout(page);
  layout->setContentsMargins(28, 24, 28, 18);
  layout->setSpacing(16);

  auto* header = new QHBoxLayout();
  header->setSpacing(12);
  auto* title_column = new QVBoxLayout();
  title_column->setSpacing(4);
  auto* title = new QLabel(QStringLiteral("Audit workspace"), page);
  title->setProperty("role", "h1");
  auto* subtitle = new QLabel(
      QStringLiteral("Verify a collection, route it to the right system, and "
                     "stage safe organize fixes without leaving the window."),
      page);
  subtitle->setProperty("role", "muted");
  subtitle->setWordWrap(true);
  title_column->addWidget(title);
  title_column->addWidget(subtitle);
  header->addLayout(title_column, 1);
  auto* demo_chip = new QLabel(QStringLiteral("Visual mockup"), page);
  demo_chip->setProperty("chip", true);
  header->addWidget(demo_chip, 0, Qt::AlignTop);
  layout->addLayout(header);

  layout->addWidget(createPickerCard());
  layout->addWidget(createStatsRow());

  auto* splitter = new QSplitter(Qt::Horizontal, page);
  splitter->setChildrenCollapsible(false);
  splitter->addWidget(createResultsCard());
  details_ = new DetailsPanel(splitter);
  splitter->addWidget(details_);
  splitter->setStretchFactor(0, 1);
  splitter->setStretchFactor(1, 0);
  layout->addWidget(splitter, 1);

  progress_ = new ProgressPanel(page);
  progress_->hide();
  layout->addWidget(progress_);
  return page;
}

QWidget* MainWindow::createPickerCard() {
  auto* card = new QFrame(this);
  card->setProperty("card", true);
  auto* layout = new QVBoxLayout(card);
  layout->setContentsMargins(18, 16, 18, 16);
  layout->setSpacing(12);

  auto* top = new QHBoxLayout();
  top->setSpacing(12);
  auto* title = new QLabel(QStringLiteral("Audit source"), card);
  title->setProperty("role", "h2");
  source_mode_ = new QComboBox(card);
  source_mode_->addItems({QStringLiteral("DAT file"), QStringLiteral("DAT folder")});
  auto* hint = new QLabel(
      QStringLiteral("One DAT file, or a folder of per-system .dat/.xml files."),
      card);
  hint->setProperty("role", "muted");
  hint->setWordWrap(true);
  top->addWidget(title);
  top->addWidget(source_mode_);
  top->addWidget(hint, 1);
  layout->addLayout(top);

  auto* grid = new QGridLayout();
  grid->setHorizontalSpacing(12);
  grid->setVerticalSpacing(8);
  grid->setColumnStretch(1, 1);

  dat_file_label_ = fieldLabel(QStringLiteral("DAT file"), card);
  dat_file_ = new QLineEdit(card);
  dat_file_->setPlaceholderText(QStringLiteral("path/to/no-intro.dat"));
  dat_file_browse_ = new QPushButton(QStringLiteral("Browse"), card);
  dat_file_browse_->setObjectName(QStringLiteral("GhostButton"));
  dat_file_browse_->setMinimumWidth(96);
  dat_file_browse_->setIcon(lucideIcon(QStringLiteral("file-text"), QColor("#8fb4ff"), 16));
  dat_file_browse_->setIconSize(QSize(16, 16));
  grid->addWidget(dat_file_label_, 0, 0);
  grid->addWidget(dat_file_, 0, 1);
  grid->addWidget(dat_file_browse_, 0, 2);

  dat_dir_label_ = fieldLabel(QStringLiteral("DAT folder"), card);
  dat_dir_ = new QLineEdit(card);
  dat_dir_->setPlaceholderText(QStringLiteral("path/to/dats"));
  dat_dir_browse_ = new QPushButton(QStringLiteral("Browse"), card);
  dat_dir_browse_->setObjectName(QStringLiteral("GhostButton"));
  dat_dir_browse_->setMinimumWidth(96);
  dat_dir_browse_->setIcon(lucideIcon(QStringLiteral("folder"), QColor("#8fb4ff"), 16));
  dat_dir_browse_->setIconSize(QSize(16, 16));
  grid->addWidget(dat_dir_label_, 1, 0);
  grid->addWidget(dat_dir_, 1, 1);
  grid->addWidget(dat_dir_browse_, 1, 2);

  auto* folder_label = fieldLabel(QStringLiteral("ROM folder"), card);
  folder_ = new QLineEdit(card);
  folder_->setPlaceholderText(QStringLiteral("path/to/roms"));
  auto* folder_browse = new QPushButton(QStringLiteral("Browse"), card);
  folder_browse->setObjectName(QStringLiteral("GhostButton"));
  folder_browse->setMinimumWidth(96);
  folder_browse->setIcon(lucideIcon(QStringLiteral("folder-open"), QColor("#8fb4ff"), 16));
  folder_browse->setIconSize(QSize(16, 16));
  grid->addWidget(folder_label, 2, 0);
  grid->addWidget(folder_, 2, 1);
  grid->addWidget(folder_browse, 2, 2);
  layout->addLayout(grid);

  auto* actions = new QHBoxLayout();
  actions->setSpacing(10);
  run_button_ = new QPushButton(QStringLiteral("Run audit"), card);
  run_button_->setObjectName(QStringLiteral("PrimaryButton"));
  run_button_->setCursor(Qt::PointingHandCursor);
  run_button_->setIcon(lucideIcon(QStringLiteral("scan-search"), QColor("#ffffff"), 18));
  run_button_->setIconSize(QSize(18, 18));
  actions->addWidget(run_button_);
  auto* note = new QLabel(
      QStringLiteral("Progress stays in the bottom panel; the results table "
                     "remains usable while the audit runs."),
      card);
  note->setProperty("role", "muted");
  note->setWordWrap(true);
  actions->addWidget(note, 1);
  layout->addLayout(actions);

  const QString sample_dat = QStringLiteral("tests/fixtures/sample.dat");
  if (QFileInfo::exists(sample_dat)) dat_file_->setText(sample_dat);
  const QString sample_roms = QStringLiteral("tests/fixtures/roms");
  if (QFileInfo::exists(sample_roms)) folder_->setText(sample_roms);

  connect(source_mode_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
          &MainWindow::setSourceMode);
  connect(dat_file_browse_, &QPushButton::clicked, this, [this] {
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("Choose DAT"), QString(),
        QStringLiteral("DAT files (*.dat *.xml);;All files (*)"));
    if (!path.isEmpty()) dat_file_->setText(path);
  });
  connect(dat_dir_browse_, &QPushButton::clicked, this, [this] {
    const QString path = QFileDialog::getExistingDirectory(
        this, QStringLiteral("Choose DAT folder"));
    if (!path.isEmpty()) dat_dir_->setText(path);
  });
  connect(folder_browse, &QPushButton::clicked, this, [this] {
    const QString path = QFileDialog::getExistingDirectory(
        this, QStringLiteral("Choose ROM folder"));
    if (!path.isEmpty()) folder_->setText(path);
  });
  connect(run_button_, &QPushButton::clicked, this, &MainWindow::runAudit);
  setSourceMode(0);
  return card;
}

QWidget* MainWindow::createStatsRow() {
  auto* row = new QWidget(this);
  auto* layout = new QHBoxLayout(row);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(12);
  layout->addWidget(makeStatCard(QStringLiteral("Correct"), QStringLiteral("correct"),
                                 &correct_value_), 1);
  layout->addWidget(makeStatCard(QStringLiteral("Misnamed"), QStringLiteral("misnamed"),
                                 &misnamed_value_), 1);
  layout->addWidget(makeStatCard(QStringLiteral("Bad"), QStringLiteral("bad"),
                                 &bad_value_), 1);
  layout->addWidget(makeStatCard(QStringLiteral("Missing"), QStringLiteral("missing"),
                                 &missing_value_), 1);
  return row;
}

QFrame* MainWindow::makeStatCard(const QString& title, const QString& tone,
                                 QLabel** value_out) {
  auto* card = new QFrame(this);
  card->setProperty("card", true);
  card->setProperty("stat", true);
  card->setProperty("tone", tone);
  auto* layout = new QVBoxLayout(card);
  layout->setContentsMargins(16, 12, 16, 12);
  layout->setSpacing(2);
  auto* value = new QLabel(QStringLiteral("0"), card);
  value->setProperty("role", "stat-value");
  auto* label = new QLabel(title, card);
  label->setProperty("role", "stat-label");
  layout->addWidget(value);
  layout->addWidget(label);
  *value_out = value;
  return card;
}

QWidget* MainWindow::createResultsCard() {
  auto* card = new QFrame(this);
  card->setProperty("card", true);
  auto* layout = new QVBoxLayout(card);
  layout->setContentsMargins(18, 16, 18, 16);
  layout->setSpacing(12);

  auto* header = new QHBoxLayout();
  header->setSpacing(10);
  auto* title = new QLabel(QStringLiteral("Results"), card);
  title->setProperty("role", "h2");
  results_count_ = new QLabel(card);
  results_count_->setProperty("role", "muted");
  filter_ = new QLineEdit(card);
  filter_->setPlaceholderText(QStringLiteral("Filter games…"));
  filter_->setMaximumWidth(220);
  status_filter_ = new QComboBox(card);
  status_filter_->addItem(QStringLiteral("All statuses"), QStringLiteral("all"));
  status_filter_->addItem(QStringLiteral("Correct"), QStringLiteral("correct"));
  status_filter_->addItem(QStringLiteral("Misnamed"), QStringLiteral("misnamed"));
  status_filter_->addItem(QStringLiteral("Bad"), QStringLiteral("bad"));
  status_filter_->addItem(QStringLiteral("Missing"), QStringLiteral("missing"));
  header->addWidget(title);
  header->addWidget(results_count_);
  header->addStretch(1);
  header->addWidget(filter_);
  header->addWidget(status_filter_);
  layout->addLayout(header);

  table_ = new QTableWidget(0, 4, card);
  table_->setHorizontalHeaderLabels({QStringLiteral("Status"), QStringLiteral("Game"),
                                     QStringLiteral("System"), QStringLiteral("Files")});
  table_->setShowGrid(false);
  table_->setAlternatingRowColors(true);
  table_->setSelectionBehavior(QAbstractItemView::SelectRows);
  table_->setSelectionMode(QAbstractItemView::SingleSelection);
  table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
  table_->setSortingEnabled(true);
  table_->verticalHeader()->setVisible(false);
  table_->verticalHeader()->setDefaultSectionSize(44);
  table_->horizontalHeader()->setStretchLastSection(false);
  table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Fixed);
  table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
  table_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
  table_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
  table_->setColumnWidth(0, 128);
  table_->setItemDelegateForColumn(0, new StatusDelegate(table_));

  empty_state_ = new EmptyStateWidget(card);
  results_stack_ = new QStackedWidget(card);
  results_stack_->addWidget(empty_state_);
  results_stack_->addWidget(table_);
  layout->addWidget(results_stack_, 1);

  connect(empty_state_, &EmptyStateWidget::runRequested, this, &MainWindow::runAudit);
  connect(table_, &QTableWidget::currentCellChanged, this,
          [this](int row, int, int, int) { updateDetails(row); });
  connect(filter_, &QLineEdit::textChanged, this, [this] { applyFilter(); });
  connect(status_filter_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
          [this] { applyFilter(); });
  return card;
}

void MainWindow::setSourceMode(int index) {
  const bool file_mode = index == 0;
  dat_file_label_->setVisible(file_mode);
  dat_file_->setVisible(file_mode);
  dat_file_browse_->setVisible(file_mode);
  dat_dir_label_->setVisible(!file_mode);
  dat_dir_->setVisible(!file_mode);
  dat_dir_browse_->setVisible(!file_mode);
}

void MainWindow::showPage(int index) {
  if (pages_ == nullptr) return;
  pages_->setCurrentIndex(index);
  if (audit_nav_ != nullptr) audit_nav_->setChecked(index == 0);
  if (settings_nav_ != nullptr) settings_nav_->setChecked(index == 1);
}

void MainWindow::showAuditPage() { showPage(0); }

void MainWindow::showSettingsPage() {
  showPage(1);
  statusBar()->showMessage(QStringLiteral("Settings are a mockup stub for now"));
}

void MainWindow::showAboutPage() {
  showSettingsPage();
  settings_page_->showAboutTab();
  statusBar()->showMessage(
      QStringLiteral("DeTa is the brand mascot; audit status stays text-labeled"));
}

void MainWindow::showEmptyState() {
  if (progress_timer_ != nullptr) progress_timer_->stop();
  if (progress_ != nullptr) {
    progress_->setRunning(false);
    progress_->hide();
  }
  rows_.clear();
  total_games_ = 0;
  systems_ = 0;
  if (table_ != nullptr) {
    table_->clearContents();
    table_->setRowCount(0);
  }
  if (results_stack_ != nullptr && empty_state_ != nullptr) {
    results_stack_->setCurrentWidget(empty_state_);
  }
  if (empty_state_ != nullptr) empty_state_->setBusy(false);
  if (filter_ != nullptr) {
    filter_->clear();
    filter_->setEnabled(false);
  }
  if (status_filter_ != nullptr) {
    status_filter_->setCurrentIndex(0);
    status_filter_->setEnabled(false);
  }
  if (details_ != nullptr) details_->setVisible(false);
  if (run_button_ != nullptr) run_button_->setEnabled(true);
  setStats(0, 0, 0, 0, 0, 0);
  if (results_count_ != nullptr) results_count_->setText(QStringLiteral("No audit yet"));
  showPage(0);
  statusBar()->showMessage(
      QStringLiteral("No audit run yet — choose a DAT and ROM folder"));
}

void MainWindow::loadDemoResults() {
  rows_ = demoRows();
  total_games_ = 1284;
  systems_ = 5;
  if (details_ != nullptr) details_->setVisible(true);
  populateTable();
  setStats(1092, 118, 41, 33, total_games_, systems_);
  updateResultsCount();
  selectGame(QStringLiteral("Streets of Rage 2 (USA)"));
  details_->setTechnicalVisible(true);
  statusBar()->showMessage(
      QStringLiteral("Mockup data — choose a DAT and ROM folder to run an audit"));
}

void MainWindow::populateTable() {
  if (results_stack_ != nullptr && table_ != nullptr) {
    results_stack_->setCurrentWidget(table_);
  }
  if (filter_ != nullptr) filter_->setEnabled(true);
  if (status_filter_ != nullptr) status_filter_->setEnabled(true);
  table_->setSortingEnabled(false);
  table_->clearContents();
  table_->setRowCount(rows_.size());
  for (int i = 0; i < rows_.size(); ++i) {
    const AuditRow& row = rows_[i];
    auto* status = new QTableWidgetItem(statusName(row.status));
    status->setData(Qt::UserRole, statusKey(row.status));
    status->setData(Qt::UserRole + 1, i);
    status->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
    auto* game = new QTableWidgetItem(row.game);
    game->setData(Qt::UserRole + 1, i);
    auto* system = new QTableWidgetItem(row.system);
    system->setData(Qt::UserRole + 1, i);
    auto* files = new QTableWidgetItem(QString::number(row.files));
    files->setTextAlignment(Qt::AlignCenter);
    table_->setItem(i, 0, status);
    table_->setItem(i, 1, game);
    table_->setItem(i, 2, system);
    table_->setItem(i, 3, files);
  }
  table_->setSortingEnabled(true);
  table_->sortItems(1, Qt::AscendingOrder);
}

void MainWindow::applyFilter() {
  const QString needle = filter_->text().trimmed().toLower();
  const QString status = status_filter_->currentData().toString();
  for (int row = 0; row < table_->rowCount(); ++row) {
    const QTableWidgetItem* game = table_->item(row, 1);
    const QTableWidgetItem* system = table_->item(row, 2);
    const QTableWidgetItem* status_item = table_->item(row, 0);
    bool matches = true;
    if (!needle.isEmpty()) {
      matches = game->text().toLower().contains(needle) ||
                system->text().toLower().contains(needle);
    }
    if (matches && status != QStringLiteral("all")) {
      matches = status_item->data(Qt::UserRole).toString() == status;
    }
    table_->setRowHidden(row, !matches);
  }
  updateResultsCount();
}

void MainWindow::updateDetails(int row) {
  if (row < 0 || row >= table_->rowCount()) {
    details_->clear();
    return;
  }
  const QTableWidgetItem* game = table_->item(row, 1);
  if (game == nullptr) {
    details_->clear();
    return;
  }
  const int index = game->data(Qt::UserRole + 1).toInt();
  if (index < 0 || index >= rows_.size()) {
    details_->clear();
    return;
  }
  details_->setRow(rows_[index]);
}

void MainWindow::updateResultsCount() {
  int visible = 0;
  for (int row = 0; row < table_->rowCount(); ++row) {
    if (!table_->isRowHidden(row)) ++visible;
  }
  const QString total = QLocale().toString(total_games_);
  if (visible == total_games_) {
    results_count_->setText(
        QStringLiteral("%1 games · %2 systems").arg(total).arg(systems_));
  } else {
    results_count_->setText(
        QStringLiteral("Showing %1 of %2 games · %3 systems")
            .arg(visible)
            .arg(total)
            .arg(systems_));
  }
}

void MainWindow::setStats(int correct, int misnamed, int bad, int missing,
                          int total, int systems) {
  total_games_ = total;
  systems_ = systems;
  correct_value_->setText(QLocale().toString(correct));
  misnamed_value_->setText(QLocale().toString(misnamed));
  bad_value_->setText(QLocale().toString(bad));
  missing_value_->setText(QLocale().toString(missing));
}

void MainWindow::selectGame(const QString& game) {
  for (int row = 0; row < table_->rowCount(); ++row) {
    const QTableWidgetItem* item = table_->item(row, 1);
    if (item != nullptr && item->text() == game) {
      table_->setCurrentCell(row, 1);
      table_->scrollToItem(item, QAbstractItemView::PositionAtCenter);
      return;
    }
  }
}

void MainWindow::setTechnicalVisible(bool visible) {
  details_->setTechnicalVisible(visible);
}

void MainWindow::showProgressDemo() {
  showPage(0);
  progress_->setProgress(
      62, QStringLiteral("Auditing Sega - Saturn"),
      QStringLiteral("2,384 of 3,842 files scanned · reading ZIP entries"));
  progress_->show();
  progress_->setRunning(true);
  statusBar()->showMessage(QStringLiteral("Audit running in the background"));
}

void MainWindow::runAudit() {
  if (audit_running_) return;
  if (source_mode_->currentIndex() == 1) {
    progress_value_ = 18;
    progress_->setProgress(
        18, QStringLiteral("Routing DAT folder…"),
        QStringLiteral("Multi-DAT routing is not exposed by the C ABI yet; "
                       "this preview uses mockup data."));
    progress_->show();
    progress_->setRunning(true);
    if (run_button_ != nullptr) run_button_->setEnabled(false);
    if (empty_state_ != nullptr) empty_state_->setBusy(true);
    statusBar()->showMessage(QStringLiteral("DAT-folder preview is running"));
    QTimer::singleShot(900, this, [this] {
      progress_->setProgress(
          100, QStringLiteral("Preview complete"),
          QStringLiteral("Mockup results loaded; multi-DAT C ABI wiring is next."));
      loadDemoResults();
      if (run_button_ != nullptr) run_button_->setEnabled(true);
      if (empty_state_ != nullptr) empty_state_->setBusy(false);
      QTimer::singleShot(900, this, [this] {
        progress_->hide();
        progress_->setRunning(false);
      });
    });
    return;
  }

  const QString dat = dat_file_->text().trimmed();
  const QString folder = folder_->text().trimmed();
  if (dat.isEmpty() || folder.isEmpty()) {
    statusBar()->showMessage(QStringLiteral("Choose a DAT file and ROM folder first"));
    return;
  }
  startRealAudit();
}

void MainWindow::startRealAudit() {
  audit_running_ = true;
  progress_value_ = 4;
  progress_->setProgress(4, QStringLiteral("Auditing…"),
                         QStringLiteral("Starting the background audit."));
  progress_->show();
  progress_->setRunning(true);
  progress_->setMockControlsEnabled(false);
  if (run_button_ != nullptr) run_button_->setEnabled(false);
  if (empty_state_ != nullptr) empty_state_->setBusy(true);
  statusBar()->showMessage(QStringLiteral("Audit running in the background"));
  progress_timer_->start(120);

  const QString dat = dat_file_->text().trimmed();
  const QString folder = folder_->text().trimmed();
  watcher_.setFuture(QtConcurrent::run([dat, folder]() -> AuditResult {
    const QByteArray dat_bytes = dat.toUtf8();
    const QByteArray folder_bytes = folder.toUtf8();
    DaTerAuditOptions options{};
    char* error = nullptr;
    char* json = dater_audit_json(dat_bytes.constData(), folder_bytes.constData(),
                                  &options, &error);
    AuditResult result;
    if (json == nullptr) {
      result.ok = false;
      result.error = error != nullptr ? QString::fromUtf8(error)
                                      : QStringLiteral("Audit failed");
    } else {
      result.ok = true;
      result.json = QString::fromUtf8(json);
    }
    if (json != nullptr) dater_free_string(json);
    if (error != nullptr) dater_free_string(error);
    return result;
  }));
}

void MainWindow::auditFinished() {
  progress_timer_->stop();
  audit_running_ = false;
  if (run_button_ != nullptr) run_button_->setEnabled(true);
  if (empty_state_ != nullptr) empty_state_->setBusy(false);
  const AuditResult result = watcher_.result();
  progress_->setProgress(100,
                         result.ok ? QStringLiteral("Audit complete")
                                   : QStringLiteral("Audit failed"),
                         result.ok ? QStringLiteral("Report ready.")
                                   : result.error);
  progress_->setRunning(false);
  if (result.ok) {
    populateFromJson(result.json);
    statusBar()->showMessage(QStringLiteral("Audit complete — results updated"));
  } else {
    statusBar()->showMessage(QStringLiteral("Audit failed: %1").arg(result.error));
  }
  QTimer::singleShot(900, this, [this] { progress_->hide(); });
}

void MainWindow::populateFromJson(const QString& json) {
  QJsonParseError parse_error{};
  const QJsonDocument doc = QJsonDocument::fromJson(json.toUtf8(), &parse_error);
  if (parse_error.error != QJsonParseError::NoError || !doc.isObject()) {
    statusBar()->showMessage(QStringLiteral("Audit returned invalid JSON: %1")
                                 .arg(parse_error.errorString()));
    return;
  }
  const QJsonObject root = doc.object();
  const QJsonObject stats = root.value(QStringLiteral("stats")).toObject();
  const QString dat_name =
      root.value(QStringLiteral("dat")).toObject().value(QStringLiteral("name")).toString();
  const QJsonArray games = root.value(QStringLiteral("games")).toArray();

  rows_.clear();
  QSet<QString> systems;
  for (const QJsonValue& value : games) {
    const QJsonObject game = value.toObject();
    AuditRow row;
    row.status = statusFromJson(game.value(QStringLiteral("status")).toString());
    row.game = game.value(QStringLiteral("name")).toString();
    row.system = dat_name;
    row.path = valueOrDash(game, QStringLiteral("matched_path"));
    row.suggested = valueOrDash(game, QStringLiteral("suggested_name"));
    row.detail = game.value(QStringLiteral("detail")).toString();
    const QJsonArray roms = game.value(QStringLiteral("roms")).toArray();
    row.files = roms.size();
    if (!roms.isEmpty()) {
      const QJsonObject rom = roms.first().toObject();
      row.expected = rom.value(QStringLiteral("name")).toString();
      row.crc = valueOrDash(rom, QStringLiteral("actual_crc"));
      if (row.crc == QStringLiteral("—")) {
        row.crc = valueOrDash(rom, QStringLiteral("expected_crc"));
      }
      row.sha1 = valueOrDash(rom, QStringLiteral("actual_sha1"));
      if (row.sha1 == QStringLiteral("—")) {
        row.sha1 = valueOrDash(rom, QStringLiteral("expected_sha1"));
      }
      row.md5 = valueOrDash(rom, QStringLiteral("actual_md5"));
      if (row.md5 == QStringLiteral("—")) {
        row.md5 = valueOrDash(rom, QStringLiteral("expected_md5"));
      }
      row.size = humanBytes(rom.value(QStringLiteral("size")).toVariant().toLongLong());
    }
    if (!row.system.isEmpty()) systems.insert(row.system);
    rows_.push_back(row);
  }

  populateTable();
  if (details_ != nullptr) details_->setVisible(true);
  setStats(stats.value(QStringLiteral("correct")).toInt(),
           stats.value(QStringLiteral("misnamed")).toInt(),
           stats.value(QStringLiteral("bad")).toInt(),
           stats.value(QStringLiteral("missing")).toInt(),
           stats.value(QStringLiteral("total")).toInt(), systems.size());
  updateResultsCount();
  if (!rows_.isEmpty()) selectGame(rows_.first().game);
}

}  // namespace dater_gui
