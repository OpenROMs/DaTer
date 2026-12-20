# DaTer GUI mockup (Phase 9 branding pass)

This is a visual-review pass, not a finished desktop application. Phase 8
settled the audit workspace, progress panel and settings stub. Phase 9 adds the
DeTa brand mark, a Lucide icon set, an About screen and an empty state without
changing audit semantics or the text-only status model.

## Screens

| Screen | File |
|---|---|
| Main audit workspace | `screenshots/01-main-results.png` |
| Non-blocking audit progress | `screenshots/02-audit-progress.png` |
| Settings stub | `screenshots/03-settings.png` |
| About DeTa | `screenshots/04-about.png` |
| Empty state | `screenshots/05-empty-state.png` |

![Main audit workspace](screenshots/01-main-results.png)

![Non-blocking audit progress](screenshots/02-audit-progress.png)

![Settings stub](screenshots/03-settings.png)

![About DeTa](screenshots/04-about.png)

![Empty state](screenshots/05-empty-state.png)

## Build and capture

Qt6 Widgets, Concurrent and Svg are optional. The core, CLI and tests still
build when Qt6 is absent.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DDATER_WERROR=ON
cmake --build build --parallel --target dater-gui
QT_QPA_PLATFORM=offscreen ./build/gui/dater-gui --screenshots docs/gui/screenshots
```

The binary is under `build/gui/` because the target lives in the `gui/`
subdirectory. The CMake target copies `skins/` and `assets/` next to the
executable, and the application loads `skins/default/default.qss` plus the SVG
icons and mascot PNG from there at runtime. `icon_loader.cpp` also falls back
to the current directory and its parent so a source-tree run still finds the
assets.

Qt6 packages:

| OS | Packages |
|---|---|
| Debian/Ubuntu | `qt6-base-dev qt6-base-dev-tools qt6-svg-dev` |
| Fedora | `qt6-qtbase-devel qt6-qtsvg-devel` |
| macOS | `brew install qt` (configure with `-DCMAKE_PREFIX_PATH="$(brew --prefix qt)"`) |
| Windows | Qt Online Installer (Qt 6.x, MSVC 2019/2022 64-bit, including Qt SVG) or `vcpkg install qtbase qtsvg` |

## Branding and icon rules

- **DeTa is decorative.** The mascot appears only in the sidebar brand mark,
  the About tab, the empty state and the window/app icon. It never appears in the results table,
  status badges, progress panel or any place that could imply audit state.
- **Status stays textual.** `Correct`, `Misnamed`, `Bad` and `Missing` are
  still the same text-labeled pills from Phase 8. There are no mascot
  expressions, status icons or icon-only status indicators.
- **Palette stays neutral.** The cyan/magenta neon belongs to the mascot asset
  only. The app keeps the Phase 8 dark surface and blue focus accent; the four
  status colors are unchanged.
- **One icon family.** `assets/icons/lucide/` vendors Lucide (ISC) SVGs on its
  24x24 grid. `icon_loader` tints them at load time; the SVG files are not
  edited. Every button and tab pairs its icon with a visible text label.
- **No directional arrows.** The current icon set is direction-neutral so the
  RTL layout does not need mirrored icon variants.
- **Contrast.** New section labels use `#7d8fa6` and `#8b9bb0` on the dark
  surfaces, above the 4.5:1 target for small text. Phase 8 status colors and
  text colors were not changed.
- **No motion or sound.** The mascot and icons are static; there is no
  animation, bounce, sound or interactive mascot.

Brand assets live in `assets/branding/` and are GPL-3.0-only with the project.
Lucide icons live in `assets/icons/lucide/` under ISC; see the README and
LICENSE in each directory.

## What is real in this pass

- The GUI links the existing `dater_static` library and reads
  `dater_version()` through `include/dater.h`.
- A single-DAT audit can run from the picker. It uses
  `dater_audit_json()` on a worker thread and parses the returned JSON into the
  table. The progress panel is non-modal and the table remains visible.
- The DAT-folder mode is a visual preview only. The C ABI currently exposes a
  single-DAT audit; multi-DAT routing is already in the CLI and will get a C ABI
  entry point in a later phase.
- The application starts on the empty state. Demo rows are loaded only by the
  `--screenshots` capture path, so a normal launch does not pretend an audit
  has run.
- The table shows only Status, Game, System and Files. CRC32/SHA1/MD5/size live
  in the collapsible technical-details section.
- The settings page is a stub. Theme/skin selection is read-only. Its
  Appearance, Audit defaults and About tabs have icons and section labels, but
  they do not persist preferences yet.
- Pause and Cancel are visual stubs. They are disabled while a real audit is
  running; the C ABI has no cancellation hook yet.

## Design choices not explicitly specified

- A fixed sidebar plus stacked pages keeps audit and settings visibly separate
  without a toolbar or menu bar that would feel like an older desktop tool.
- The sidebar has a `WORKSPACE` section label and Lucide icons for Audit and
  Settings. Text labels remain visible at all times.
- The empty state uses the mascot as an illustration and one primary action.
  It is an onboarding state, not a replacement for the results table.
- The About tab explains the mascot's role and repeats the rule that audit
  status is always textual.
- Progress lives in a bottom panel inside the audit page, above the status bar.
  It is visible while the results table stays interactive.
- The QSS uses a dark-first surface, one blue focus accent, and the same four
  status colors used by the pills. The skin and asset folders are copied at
  build time but loaded from disk, not compiled into a Qt resource.
- `--screenshots` captures five PNGs and exits non-zero if any save fails.
  CTest also runs `tests/check_gui_screenshots.cmake` to verify all five files
  exist and are non-trivial.
- `--rtl` is a QA flag for inspecting mirrored layout before the real RTL pass.

## Known RTL spots to fix before a real RTL/.orskin pass

These were checked with `./build/gui/dater-gui --rtl --screenshots /tmp/rtl`.
The layout mirrors and the new icons stay on the correct side of their labels.
A few text/alignment details still need work:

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
4. The status-bar message is right-anchored in RTL. The bar now has 8px
   contents margins and messages avoid trailing punctuation, which stops the
   old edge-touching and leading-period artifacts. Long localized messages
   still need an elide policy.
5. Browse buttons use the short label `Browse` instead of `Browse…` so the
   ellipsis cannot drift to the leading edge in RTL. Re-check with longer
   localized labels.
6. Native file dialogs follow the platform, not the app QSS. That is expected,
   but it should be checked per OS during the RTL pass.

No directional QSS borders or hardcoded `Qt::AlignLeft`/`AlignRight` remain in
the main layout. The remaining issues are text alignment inside widgets, not
layout order.
