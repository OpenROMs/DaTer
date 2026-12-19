# DaTer GUI mockup (Phase 8)

This is a visual-review pass, not a finished desktop application. It exists to
settle the look and feel before wiring every CLI feature into the GUI.

## Screens

| Screen | File |
|---|---|
| Main audit workspace | `screenshots/01-main-results.png` |
| Non-blocking audit progress | `screenshots/02-audit-progress.png` |
| Settings stub | `screenshots/03-settings.png` |

![Main audit workspace](screenshots/01-main-results.png)

![Non-blocking audit progress](screenshots/02-audit-progress.png)

![Settings stub](screenshots/03-settings.png)

## Build and capture

Qt6 Widgets and Qt6 Concurrent are optional. The core, CLI and tests still
build when Qt6 is absent.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DDATER_WERROR=ON
cmake --build build --parallel --target dater-gui
QT_QPA_PLATFORM=offscreen ./build/gui/dater-gui --screenshots docs/gui/screenshots
```

The binary is under `build/gui/` because the target lives in the `gui/`
subdirectory. The CMake target copies `skins/` next to the executable, and the
application loads `skins/default/default.qss` from there at runtime.

Qt6 packages:

| OS | Packages |
|---|---|
| Debian/Ubuntu | `qt6-base-dev qt6-base-dev-tools` |
| Fedora | `qt6-qtbase-devel` |
| macOS | `brew install qt` (configure with `-DCMAKE_PREFIX_PATH="$(brew --prefix qt)"`) |
| Windows | Qt Online Installer (Qt 6.x, MSVC 2019/2022 64-bit) or `vcpkg install qtbase` |

## What is real in this pass

- The GUI links the existing `dater_static` library and reads
  `dater_version()` through `include/dater.h`.
- A single-DAT audit can run from the picker. It uses
  `dater_audit_json()` on a worker thread and parses the returned JSON into the
  table. The progress panel is non-modal and the table remains visible.
- The DAT-folder mode is a visual preview only. The C ABI currently exposes a
  single-DAT audit; multi-DAT routing is already in the CLI and will get a C ABI
  entry point in a later phase.
- The table shows only Status, Game, System and Files. CRC32/SHA1/MD5/size live
  in the collapsible technical-details section.
- The settings page is a stub. Theme/skin selection is read-only.
- Pause and Cancel are visual stubs. They are disabled while a real audit is
  running; the C ABI has no cancellation hook yet.

## Design choices not explicitly specified

- A fixed left sidebar plus stacked pages keeps audit and settings visibly
  separate without a toolbar or menu bar that would feel like an older desktop
  tool.
- Status is a text pill using DaTer's existing `Correct`, `Misnamed`, `Bad` and
  `Missing` names. No icon-only states and no legend.
- The details drawer is a separate column, not a modal. Hashes are behind a
  "Show technical details" toggle so they are available without becoming
  default table columns.
- Progress lives in a bottom panel inside the audit page, above the status bar.
  It is visible while the results table stays interactive.
- The QSS uses a dark-first surface, one blue focus accent, and the same four
  status colors used by the pills. The skin folder is copied at build time but
  loaded from disk, not compiled into a Qt resource.
- `--rtl` is a QA flag for inspecting mirrored layout before the real RTL pass.
  `--screenshots` always defaults to the offscreen Qt platform when no platform
  is set.

## Known RTL spots to fix before a real RTL/.orskin pass

These were checked with `./build/gui/dater-gui --rtl --screenshots /tmp/rtl`.
The layout mirrors, but a few text/alignment details still need work:

1. `QLabel` text inside stretched headers and drawers stays leading-left in
   RTL. Examples: "Audit workspace", "Details", "Settings" and the settings
   intro. Give these labels a direction-aware alignment helper or set
   `Qt::AlignRight` when the layout direction is RTL.
2. `QFormLayout` field labels and values in the details and settings pages can
   stay left-anchored. The layout columns mirror, but the text alignment needs
   an explicit RTL check.
3. Table header text alignment can remain left even though the column order
   mirrors. Use a header view with direction-aware alignment or a small
   `QHeaderView` subclass.
4. The status-bar message is right-anchored in RTL and can touch the edge with
   long text. Keep messages short or let the status bar elide explicitly.
5. Browse buttons have a fixed minimum width to avoid RTL elision; re-check
   with longer localized labels.
6. Native file dialogs follow the platform, not the app QSS. That is expected,
   but it should be checked per OS during the RTL pass.

No directional QSS borders or hardcoded `Qt::AlignLeft`/`AlignRight` remain in
the main layout. The remaining issues are text alignment inside widgets, not
layout order.
