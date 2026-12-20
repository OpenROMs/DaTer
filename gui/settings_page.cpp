#include "settings_page.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QFile>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QUrl>
#include <QVBoxLayout>

#include "dater.h"
#include "icon_loader.h"

namespace dater_gui {
namespace {

QLabel* sectionLabel(const QString& text, QWidget* parent) {
  auto* label = new QLabel(text, parent);
  label->setProperty("role", "section");
  return label;
}

QFrame* swatch(QWidget* parent, const QString& name) {
  auto* frame = new QFrame(parent);
  frame->setProperty("swatch", name);
  frame->setFixedSize(28, 18);
  return frame;
}

QWidget* makeAppearanceTab(QWidget* parent) {
  auto* page = new QWidget(parent);
  auto* layout = new QVBoxLayout(page);
  layout->setContentsMargins(20, 20, 20, 20);
  layout->setSpacing(16);

  auto* intro = new QLabel(
      QStringLiteral("Theme and skin selection will eventually read the same "
                     "runtime skin folder as the CLI's future .orskin system."),
      page);
  intro->setProperty("role", "muted");
  intro->setWordWrap(true);
  layout->addWidget(intro);
  layout->addWidget(sectionLabel(QStringLiteral("Theme & skin"), page));

  auto* form = new QFormLayout();
  form->setHorizontalSpacing(18);
  form->setVerticalSpacing(12);
  form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

  auto* theme = new QComboBox(page);
  theme->addItems({QStringLiteral("Dark (default)"), QStringLiteral("System"),
                   QStringLiteral("Light (future)")});
  form->addRow(QStringLiteral("Theme"), theme);

  auto* skin = new QComboBox(page);
  skin->addItem(QStringLiteral("default"));
  form->addRow(QStringLiteral("Skin"), skin);

  auto* skin_folder = new QLineEdit(page);
  skin_folder->setText(QCoreApplication::applicationDirPath() +
                       QStringLiteral("/skins/default"));
  skin_folder->setReadOnly(true);
  form->addRow(QStringLiteral("Skin folder"), skin_folder);
  layout->addLayout(form);

  auto* actions = new QHBoxLayout();
  actions->setSpacing(8);
  auto* reload = new QPushButton(QStringLiteral("Reload skin"), page);
  reload->setObjectName(QStringLiteral("PrimaryButton"));
  reload->setIcon(lucideIcon(QStringLiteral("refresh-cw"), QColor("#ffffff"), 16));
  reload->setIconSize(QSize(16, 16));
  auto* open = new QPushButton(QStringLiteral("Open skins folder"), page);
  open->setIcon(lucideIcon(QStringLiteral("folder-open"), QColor("#8fb4ff"), 16));
  open->setIconSize(QSize(16, 16));
  actions->addWidget(reload);
  actions->addWidget(open);
  actions->addStretch(1);
  layout->addLayout(actions);

  auto* palette = new QFrame(page);
  palette->setProperty("card", true);
  auto* palette_layout = new QVBoxLayout(palette);
  palette_layout->setContentsMargins(16, 14, 16, 14);
  palette_layout->setSpacing(10);
  auto* palette_title = new QLabel(QStringLiteral("Palette preview"), palette);
  palette_title->setProperty("role", "h2");
  palette_layout->addWidget(palette_title);
  auto* chips = new QHBoxLayout();
  chips->setSpacing(8);
  chips->addWidget(swatch(palette, QStringLiteral("accent")));
  chips->addWidget(swatch(palette, QStringLiteral("correct")));
  chips->addWidget(swatch(palette, QStringLiteral("misnamed")));
  chips->addWidget(swatch(palette, QStringLiteral("bad")));
  chips->addWidget(swatch(palette, QStringLiteral("muted")));
  chips->addStretch(1);
  palette_layout->addLayout(chips);
  auto* palette_note = new QLabel(
      QStringLiteral("Dark-first surface, blue focus accent, and the four "
                     "DaTer set-status colors."),
      palette);
  palette_note->setProperty("role", "muted");
  palette_note->setWordWrap(true);
  palette_layout->addWidget(palette_note);
  layout->addWidget(palette);

  layout->addStretch(1);

  QObject::connect(open, &QPushButton::clicked, page, [skin_folder] {
    QDesktopServices::openUrl(QUrl::fromLocalFile(skin_folder->text()));
  });
  QObject::connect(reload, &QPushButton::clicked, page, [skin_folder] {
    QFile qss(skin_folder->text() + QStringLiteral("/default.qss"));
    if (qss.open(QIODevice::ReadOnly | QIODevice::Text)) {
      qApp->setStyleSheet(QString::fromUtf8(qss.readAll()));
    }
  });

  return page;
}

QWidget* makeAuditTab(QWidget* parent) {
  auto* page = new QWidget(parent);
  auto* layout = new QVBoxLayout(page);
  layout->setContentsMargins(20, 20, 20, 20);
  layout->setSpacing(14);

  auto* note = new QLabel(
      QStringLiteral("Defaults are a stub. They show where audit options will "
                     "live once the GUI drives more of the C ABI."),
      page);
  note->setProperty("role", "muted");
  note->setWordWrap(true);
  layout->addWidget(note);
  layout->addWidget(sectionLabel(QStringLiteral("Hashing & scanning"), page));

  auto* md5 = new QCheckBox(QStringLiteral("Compute MD5 hashes"), page);
  auto* sha1 = new QCheckBox(QStringLiteral("Compute SHA1 hashes"), page);
  auto* recursive = new QCheckBox(QStringLiteral("Scan subfolders recursively"), page);
  recursive->setChecked(true);
  auto* verify = new QCheckBox(QStringLiteral("Verify copies before moving sources"), page);
  verify->setChecked(true);
  layout->addWidget(md5);
  layout->addWidget(sha1);
  layout->addWidget(recursive);
  layout->addWidget(verify);
  layout->addSpacing(4);
  layout->addWidget(sectionLabel(QStringLiteral("Performance"), page));

  auto* form = new QFormLayout();
  form->setHorizontalSpacing(18);
  form->setVerticalSpacing(12);
  auto* threads = new QSpinBox(page);
  threads->setRange(0, 128);
  threads->setValue(0);
  threads->setSpecialValueText(QStringLiteral("Auto (CPU cores)"));
  form->addRow(QStringLiteral("Worker threads"), threads);
  layout->addLayout(form);
  layout->addStretch(1);
  return page;
}

QWidget* makeAboutTab(QWidget* parent) {
  auto* page = new QWidget(parent);
  auto* layout = new QVBoxLayout(page);
  layout->setContentsMargins(20, 20, 20, 20);
  layout->setSpacing(10);

  auto* art = new QLabel(page);
  art->setAlignment(Qt::AlignCenter);
  art->setPixmap(mascotPixmap(QSize(200, 200)));
  layout->addWidget(art, 0, Qt::AlignHCenter);

  auto* name = new QLabel(QStringLiteral("Meet DeTa"), page);
  name->setProperty("role", "h1");
  name->setAlignment(Qt::AlignCenter);
  layout->addWidget(name);
  auto* tagline = new QLabel(
      QStringLiteral("DaTer's archive-cabinet mascot, keeping watch over the "
                     "collection."),
      page);
  tagline->setProperty("role", "muted");
  tagline->setAlignment(Qt::AlignCenter);
  tagline->setWordWrap(true);
  layout->addWidget(tagline);

  auto* guardrail = new QLabel(
      QStringLiteral("Brand mascot only. Correct, Misnamed, Bad and Missing "
                     "are always the text-labeled badges in the results table, "
                     "never a mascot expression."),
      page);
  guardrail->setProperty("role", "muted");
  guardrail->setAlignment(Qt::AlignCenter);
  guardrail->setWordWrap(true);
  layout->addWidget(guardrail);

  auto* version = new QLabel(
      QStringLiteral("Version %1 · core C ABI %2")
          .arg(QStringLiteral(DATER_VERSION), QString::fromLatin1(dater_version())),
      page);
  version->setProperty("role", "muted");
  version->setAlignment(Qt::AlignCenter);
  layout->addWidget(version);
  auto* license = new QLabel(
      QStringLiteral("GPL-3.0-only. This first pass is a visual review build; "
                     "audit, dedup and organize wiring is intentionally partial."),
      page);
  license->setProperty("role", "muted");
  license->setAlignment(Qt::AlignCenter);
  license->setWordWrap(true);
  layout->addWidget(license);
  layout->addStretch(1);
  return page;
}

}  // namespace

SettingsPage::SettingsPage(QWidget* parent) : QWidget(parent) {
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(28, 24, 28, 18);
  layout->setSpacing(14);

  auto* title = new QLabel(QStringLiteral("Settings"), this);
  title->setProperty("role", "h1");
  layout->addWidget(title);
  auto* subtitle = new QLabel(
      QStringLiteral("Theme, skin and audit defaults. Most controls are stubs "
                     "for the next phase."),
      this);
  subtitle->setProperty("role", "muted");
  subtitle->setWordWrap(true);
  layout->addWidget(subtitle);

  tabs_ = new QTabWidget(this);
  tabs_->setIconSize(QSize(16, 16));
  tabs_->addTab(makeAppearanceTab(tabs_),
                lucideIcon(QStringLiteral("palette"), QColor("#9fb0c4"), 16),
                QStringLiteral("Appearance"));
  tabs_->addTab(makeAuditTab(tabs_),
                lucideIcon(QStringLiteral("sliders-horizontal"),
                           QColor("#9fb0c4"), 16),
                QStringLiteral("Audit defaults"));
  tabs_->addTab(makeAboutTab(tabs_),
                lucideIcon(QStringLiteral("info"), QColor("#9fb0c4"), 16),
                QStringLiteral("About"));
  tabs_->setTabToolTip(0, QStringLiteral("Theme, skin and palette preview"));
  tabs_->setTabToolTip(1, QStringLiteral("Hashing, scanning and worker defaults"));
  tabs_->setTabToolTip(2, QStringLiteral("About DaTer and the DeTa mascot"));
  layout->addWidget(tabs_, 1);
}

void SettingsPage::showAboutTab() {
  if (tabs_ != nullptr) tabs_->setCurrentIndex(2);
}

}  // namespace dater_gui
