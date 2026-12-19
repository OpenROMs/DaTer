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

namespace dater_gui {
namespace {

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
  auto* open = new QPushButton(QStringLiteral("Open skins folder"), page);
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

  auto* name = new QLabel(QStringLiteral("DaTer GUI mockup"), page);
  name->setProperty("role", "h1");
  layout->addWidget(name);
  auto* version = new QLabel(
      QStringLiteral("Version %1 · core C ABI %2")
          .arg(QStringLiteral(DATER_VERSION), QString::fromLatin1(dater_version())),
      page);
  version->setProperty("role", "muted");
  layout->addWidget(version);
  auto* license = new QLabel(
      QStringLiteral("GPL-3.0-only. This first pass is a visual review build; "
                     "audit, dedup and organize wiring is intentionally partial."),
      page);
  license->setProperty("role", "muted");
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

  auto* tabs = new QTabWidget(this);
  tabs->addTab(makeAppearanceTab(tabs), QStringLiteral("Appearance"));
  tabs->addTab(makeAuditTab(tabs), QStringLiteral("Audit defaults"));
  tabs->addTab(makeAboutTab(tabs), QStringLiteral("About"));
  layout->addWidget(tabs, 1);
}

}  // namespace dater_gui
