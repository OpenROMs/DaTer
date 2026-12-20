#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFont>
#include <QFontDatabase>
#include <QPixmap>
#include <QStringList>
#include <QTimer>

#include <cstdio>

#include "dater.h"
#include "icon_loader.h"
#include "main_window.h"

namespace {

QString optionValue(const QStringList& args, const QString& name,
                    const QString& fallback = QString()) {
  for (int i = 0; i < args.size(); ++i) {
    if (args[i] == name && i + 1 < args.size()) return args[i + 1];
    if (args[i].startsWith(name + QStringLiteral("="))) {
      return args[i].mid(name.size() + 1);
    }
  }
  return fallback;
}

bool hasFlag(const QStringList& args, const QString& name) {
  return args.contains(name);
}

QString pickFont() {
  const QStringList families = QFontDatabase::families();
  for (const char* candidate : {"Inter", "Segoe UI", "Noto Sans", "DejaVu Sans"}) {
    if (families.contains(QString::fromLatin1(candidate))) {
      return QString::fromLatin1(candidate);
    }
  }
  return QString();
}

bool savePng(QWidget* widget, const QString& path) {
  QApplication::processEvents();
  const QPixmap pixmap = widget->grab();
  return pixmap.save(path, "PNG");
}

}  // namespace

int main(int argc, char** argv) {
  QStringList args;
  for (int i = 1; i < argc; ++i) args << QString::fromLocal8Bit(argv[i]);

  if (hasFlag(args, QStringLiteral("--help")) || hasFlag(args, QStringLiteral("-h"))) {
    std::printf(
        "DaTer GUI %s - Qt Widgets mockup\n\n"
        "Usage:\n"
        "  dater-gui [--screenshots <dir>] [--rtl]\n\n"
        "Options:\n"
        "  --screenshots <dir>  Render the audit, progress, settings, About and\n"
        "                       empty-state screens to PNG files and exit\n"
        "                       (offscreen by default).\n"
        "  --rtl                Force right-to-left layout (mockup QA).\n"
        "  --version            Print the GUI version and exit.\n"
        "  --help               Show this help.\n",
        DATER_VERSION);
    return 0;
  }
  if (hasFlag(args, QStringLiteral("--version"))) {
    std::printf("DaTer GUI %s (core C ABI %s)\n", DATER_VERSION, dater_version());
    return 0;
  }

  const QString screenshot_dir = optionValue(args, QStringLiteral("--screenshots"));
  if (!screenshot_dir.isEmpty() && qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
  }

  QApplication app(argc, argv);
  if (hasFlag(args, QStringLiteral("--rtl"))) {
    QApplication::setLayoutDirection(Qt::RightToLeft);
  }
  QApplication::setApplicationName(QStringLiteral("DaTer"));
  QApplication::setApplicationVersion(QStringLiteral(DATER_VERSION));
  QApplication::setOrganizationName(QStringLiteral("OpenROMs"));
  QIcon app_icon(dater_gui::assetPath(QStringLiteral("branding/deta-app-icon.png")));
  if (app_icon.isNull()) {
    app_icon = QIcon(dater_gui::brandMarkPixmap(QSize(64, 64)));
  }
  QApplication::setWindowIcon(app_icon);

  const QString font_family = pickFont();
  if (!font_family.isEmpty()) {
    QFont font(font_family);
    font.setPointSize(10);
    app.setFont(font);
  }

  const QString qss_path =
      QDir(QCoreApplication::applicationDirPath())
          .filePath(QStringLiteral("skins/default/default.qss"));
  QFile qss(qss_path);
  if (qss.open(QIODevice::ReadOnly | QIODevice::Text)) {
    app.setStyleSheet(QString::fromUtf8(qss.readAll()));
  } else {
    std::fprintf(stderr, "Warning: could not load skin at %s\n",
                 qss_path.toLocal8Bit().constData());
  }

  dater_gui::MainWindow window;
  window.show();

  if (screenshot_dir.isEmpty()) {
    return app.exec();
  }

  QDir().mkpath(screenshot_dir);
  QTimer::singleShot(350, &app, [&app, &window, screenshot_dir] {
    bool all_saved = true;
    window.loadDemoResults();
    window.showAuditPage();
    window.setTechnicalVisible(true);
    window.selectGame(QStringLiteral("Streets of Rage 2 (USA)"));
    if (!savePng(&window, QDir(screenshot_dir).filePath(QStringLiteral("01-main-results.png")))) {
      std::fprintf(stderr, "Failed to save main-results screenshot\n");
      all_saved = false;
    }

    window.showProgressDemo();
    if (!savePng(&window, QDir(screenshot_dir).filePath(QStringLiteral("02-audit-progress.png")))) {
      std::fprintf(stderr, "Failed to save progress screenshot\n");
      all_saved = false;
    }

    window.showSettingsPage();
    if (!savePng(&window, QDir(screenshot_dir).filePath(QStringLiteral("03-settings.png")))) {
      std::fprintf(stderr, "Failed to save settings screenshot\n");
      all_saved = false;
    }

    window.showAboutPage();
    if (!savePng(&window, QDir(screenshot_dir).filePath(QStringLiteral("04-about.png")))) {
      std::fprintf(stderr, "Failed to save about screenshot\n");
      all_saved = false;
    }

    window.showEmptyState();
    if (!savePng(&window, QDir(screenshot_dir).filePath(QStringLiteral("05-empty-state.png")))) {
      std::fprintf(stderr, "Failed to save empty-state screenshot\n");
      all_saved = false;
    }
    app.exit(all_saved ? 0 : 1);
  });
  return app.exec();
}
