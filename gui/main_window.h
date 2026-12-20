#pragma once

#include <QFutureWatcher>
#include <QMainWindow>
#include <QVector>

#include "audit_model.h"

class QComboBox;
class QFrame;
class QLabel;
class QLineEdit;
class QPushButton;
class QStackedWidget;
class QTableWidget;
class QTimer;

namespace dater_gui {

class DetailsPanel;
class EmptyStateWidget;
class ProgressPanel;
class SettingsPage;

struct AuditResult {
  bool ok = false;
  QString json;
  QString error;
};

class MainWindow : public QMainWindow {
  Q_OBJECT

 public:
  explicit MainWindow(QWidget* parent = nullptr);

  void loadDemoResults();
  void selectGame(const QString& game);
  void setTechnicalVisible(bool visible);
  void showAuditPage();
  void showSettingsPage();
  void showAboutPage();
  void showEmptyState();
  void showProgressDemo();

 private slots:
  void runAudit();
  void auditFinished();

 private:
  QWidget* createSidebar();
  QWidget* createAuditPage();
  QWidget* createPickerCard();
  QWidget* createStatsRow();
  QWidget* createResultsCard();
  QFrame* makeStatCard(const QString& title, const QString& tone,
                       QLabel** value_out);
  void setSourceMode(int index);
  void showPage(int index);
  void populateTable();
  void applyFilter();
  void updateDetails(int row);
  void updateResultsCount();
  void setStats(int correct, int misnamed, int bad, int missing, int total,
                int systems);
  void startRealAudit();
  void populateFromJson(const QString& json);

  QStackedWidget* pages_ = nullptr;
  SettingsPage* settings_page_ = nullptr;
  QPushButton* audit_nav_ = nullptr;
  QPushButton* settings_nav_ = nullptr;

  QComboBox* source_mode_ = nullptr;
  QLabel* dat_file_label_ = nullptr;
  QLineEdit* dat_file_ = nullptr;
  QPushButton* dat_file_browse_ = nullptr;
  QLabel* dat_dir_label_ = nullptr;
  QLineEdit* dat_dir_ = nullptr;
  QPushButton* dat_dir_browse_ = nullptr;
  QLineEdit* folder_ = nullptr;
  QPushButton* run_button_ = nullptr;

  QLabel* correct_value_ = nullptr;
  QLabel* misnamed_value_ = nullptr;
  QLabel* bad_value_ = nullptr;
  QLabel* missing_value_ = nullptr;
  QLabel* results_count_ = nullptr;
  QLineEdit* filter_ = nullptr;
  QComboBox* status_filter_ = nullptr;
  QStackedWidget* results_stack_ = nullptr;
  QTableWidget* table_ = nullptr;
  EmptyStateWidget* empty_state_ = nullptr;
  DetailsPanel* details_ = nullptr;
  ProgressPanel* progress_ = nullptr;
  QTimer* progress_timer_ = nullptr;

  QVector<AuditRow> rows_;
  QFutureWatcher<AuditResult> watcher_;
  bool audit_running_ = false;
  int progress_value_ = 0;
  int total_games_ = 0;
  int systems_ = 0;
};

}  // namespace dater_gui
