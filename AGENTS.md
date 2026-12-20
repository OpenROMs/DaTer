# AGENTS.md

Guidance for AI coding agents (OpenHands, Claude, Jules, Codex, …) working in
the DaTer repository. Read this before changing code or cutting a release.

DaTer is a cross-platform ROM auditor and organizer: it reads DAT files, scans
a ROM folder (including ZIP archives), classifies every set as correct,
misnamed, bad or missing, and plans content-addressable dedup fixes. It is a
C++17 library plus CLI, with an optional Qt6 Widgets GUI mockup, licensed
GPL-3.0-only.

---

## 1. Repository architecture

| Path | What it is |
|------|------------|
| `include/dater.h` | Public C ABI. Keep it C-compatible and stable; the optional GUI and future FFI bind here. |
| `src/xml.{h,cpp}` | Streaming XML scanner (`on_start`/`on_end`/`on_text`) with entity decoding, CDATA, comments, DOCTYPE and processing instructions. |
| `src/header.{h,cpp}` | Console-header detection (NES/FDS/Lynx/SNES/A7800/PCE/PSID/SPC) and payload offsets. |
| `src/hash.{h,cpp}` | Hand-rolled streaming CRC32, MD5 and SHA1, including payload hashes after a detected header. **No external crypto libraries.** |
| `src/zip.{h,cpp}` | ZIP central-directory metadata (`ZipEntryMeta`) and streamed entry hashing, backed by vendored miniz. |
| `src/zip_writer.{h,cpp}` | Canonical TorrentZip-style ZIP writer, entry verifier and experimental byte-identical comparison helper. Layout-only; do not claim reference TorrentZip byte identity. |
| `src/disc/gamecube.{h,cpp}` | Read-only GameCube boot header/FST parser and fixed-size block hashing. No write path. |
| `src/disc/chd.{h,cpp}` | Read-only CHD v4/v5 header parser and embedded SHA1 reader. No decompression, hunk extraction or write path. |
| `src/disc/platform_sniff.{h,cpp}` | Read-only content signature hints for Saturn, Sega CD, PC-Engine CD and Neo Geo CD. Additive only. |
| `src/organizer.{h,cpp}` | DAT-driven layout planner and verified copy/hardlink/move application. |
| `src/dat_router.{h,cpp}` | Multi-DAT loading, checksum-primary routing, platform-hint tie-breaking, and routed organizer plans. |
| `src/safe_name.h` | Shared `safe_filename()` used by `--rename` and `--organize`. |
| `src/dat_parser.{h,cpp}` | Shared `Dat`/`Game`/`Rom`/`Disk` model, Logiqx XML parser, ClrMamePro tokenizer/parser, format sniffing and checksum normalisation. |
| `src/model.h` | Shared `Entry`/`Unit` scanning model. |
| `src/content_unit.h` | `ContentUnit` boundary: `WholeFileUnit` wraps the existing `Unit`; `BlockedUnit` carries real read-only GameCube blocks. |
| `src/format_class.h` | Cartridge-vs-disc classifier (disc extensions plus optional header signatures). |
| `src/dedup.{h,cpp}` | Content groups, alternate-header matching, dedup statistics and the copy/hardlink/move/repack planner. |
| `src/auditor.{h,cpp}` | Folder scanning (`scan_units`), per-DAT matching/reporting (`audit_scanned`), checksum index, thread pool, classification, rename planner, text/JSON renderers. |
| `src/c_api.cpp` | C ABI implementation (`dater_version`, `dater_audit_json`, …). |
| `src/cli.cpp` | `dater` command-line front end. |
| `gui/` | Optional Qt6 Widgets `dater-gui` visual mockup (`icon_loader` for tinted Lucide SVGs, `empty_state` for the mascot onboarding state). May include only `include/dater.h`, never `src/*` internals. |
| `skins/default/` | Runtime `default.qss` and `manifest.json` stub, copied next to `dater-gui`. |
| `assets/branding/` | DeTa mascot mark, transparent mascot PNG and approved source art. GPL-3.0-only. Decorative only. |
| `assets/icons/lucide/` | Vendored Lucide SVGs (ISC) on the 24x24 grid. Tinted at load time; do not edit the SVGs. |
| `third_party/miniz/` | Vendored miniz (zlib license). |
| `third_party/nlohmann/` | Vendored nlohmann/json single header (MIT). |
| `tests/` | Catch2 v2.13.10 tests and fixture DATs/ROMs. |
| `.github/workflows/quality.yml` | Build + test on Linux, Windows and macOS. |

Conventions:

- C++17, no exceptions-as-control-flow, no external runtime dependencies
  beyond vendored miniz and nlohmann/json. Do not add OpenSSL, Botan, pugixml,
  libzip, or a package manager dependency.
- Keep the core headless. The CLI and optional Qt6 GUI are separate front ends;
  both consume `include/dater.h`. Qt6 must never become a requirement for
  building `dater_cli`, `dater_static`, `dater_shared` or `dater_tests`.
- Warnings are part of the gate: `-Wall -Wextra -Wpedantic` (MSVC `/W4
  /permissive-`). CI configures with `-DDATER_WERROR=ON`.
- Public C symbols use the `dater_` prefix and `DATER_API`.

---

## 2. Local verification / quality gate

Run these before committing. CI runs the same steps.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DDATER_WERROR=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

Acceptance smoke tests:

```bash
./build/dater --dat tests/fixtures/sample.dat --folder tests/fixtures/roms --json
./build/dater --dat tests/fixtures/gamecube.dat --folder tests/fixtures/gamecube --json
./build/dater --dat tests/fixtures/chd.dat --folder tests/fixtures/chd --json
./build/dater --dat tests/fixtures/sample.dat --folder tests/fixtures/platform --json
./build/dater --dat tests/fixtures/sample.dat --folder tests/fixtures/roms --organize /tmp/dater-sorted --json
./build/dater --dat-dir tests/fixtures/multi/dats --folder tests/fixtures/multi/roms --json
./build/dater --dat-dir tests/fixtures/multi/dats --folder tests/fixtures/multi/roms --organize /tmp/dater-multi-sorted --json
```

The first configure fetches the Catch2 v2.13.10 single header via
`FetchContent`, so it needs network access. Everything else builds offline.

### Optional GUI mockup

`DATER_BUILD_GUI` defaults to `ON`, but CMake only adds `dater-gui` when
`find_package(Qt6 COMPONENTS Widgets Concurrent Svg QUIET)` succeeds. Use
`-DDATER_BUILD_GUI=OFF` or `-DCMAKE_DISABLE_FIND_PACKAGE_Qt6=ON` to prove the
core/CLI/test path still configures without Qt6.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DDATER_WERROR=ON
cmake --build build --parallel --target dater-gui
QT_QPA_PLATFORM=offscreen ./build/gui/dater-gui --screenshots docs/gui/screenshots
ctest --test-dir build --output-on-failure
```

Qt6 packages: Debian/Ubuntu `qt6-base-dev qt6-base-dev-tools qt6-svg-dev`;
Fedora `qt6-qtbase-devel qt6-qtsvg-devel`; macOS `brew install qt` plus
`-DCMAKE_PREFIX_PATH="$(brew --prefix qt)"`; Windows Qt Online Installer
(MSVC 2019/2022 64-bit, including Qt SVG) or `vcpkg install qtbase qtsvg`.

The GUI loads `skins/default/default.qss` and `assets/` at runtime from next to
the executable. Do not move them into a Qt resource file: the runtime folders
are the seed of the future `.orskin` system. `--screenshots` emits five PNGs
and CTest checks that all five exist. `--rtl` is a QA flag for the mirrored
layout; see `docs/gui/README.md` for current caveats.

---

## 3. Domain & regression guardrails

### GUI boundaries

- `gui/` links `dater_static` and Qt6 only. It must not include `src/auditor.h`,
  `src/dedup.h`, `src/organizer.h` or any other internal header; go through
  `include/dater.h`.
- Qt6 is optional. Never add Qt includes or link requirements to the core,
  CLI or test targets.
- Status labels are DaTer's existing `SetStatus` values: Correct, Misnamed,
  Bad, Missing. Do not invent GUI-only status names.
- The stylesheet is runtime data under `skins/default/`, not a compiled
  resource. Keep the skin format small until the `.orskin` phase.
- The GUI must not block the window for audit/organize work. Use the bottom
  progress panel (or another non-modal surface) and keep the table usable.

### Branding and icons

- DeTa is decorative brand identity. Keep it to the sidebar mark, the About
  tab, the empty state and the window/app icon. Never put the mascot in the results table, status
  badges, progress panel or anywhere that could imply audit state.
- Status stays textual: `Correct`, `Misnamed`, `Bad` and `Missing` are the
  existing text-labeled pills. Do not add mascot expressions, status icons or
  icon-only status indicators.
- Use only `assets/icons/lucide/` for UI icons. They are Lucide (ISC) on a
  24x24 grid and are tinted at load time by `gui/icon_loader`; do not edit the
  SVG files or add a second icon family.
- Every button and tab pairs its icon with a visible text label. Do not ship
  icon-only actions. The current set is direction-neutral; do not add
  directional arrows without an RTL-mirrored variant.
- The cyan/magenta neon belongs to the mascot asset only. Do not add new
  brand-colored accents to `default.qss`; keep the Phase 8 dark surface, blue
  focus accent and four status colors.
- Keep small text above the 4.5:1 contrast target. The new section labels use
  `#7d8fa6`/`#8b9bb0` on dark surfaces. Do not lower existing contrast.
- No animation, bounce, sound or interactive mascot. The mascot is a static
  illustration.

### Streaming, not DOM

- `xml::scan_file` must keep a bounded sliding window. Never replace it with a
  full-document parser: MAME-sized DATs are the design target.
- `dat_parser` must retain only the current game and header fields, not all
  text nodes.

### ZIP handling

- `zip_list_meta` reads metadata from the central directory; do not extract
  entries just to list them.
- `zip_hash_entries` streams decompression through the hash objects. Do not
  buffer whole entries in memory.
- Treat archive paths as untrusted. Rename targets are reduced to a single
  filename; existing targets are never overwritten. Future extraction code
  must stay Zip-Slip safe.
- `zip_write_canonical` is layout-only. Keep `/` names, case-insensitive order
  with a case-sensitive tie-break, fixed DOS timestamp 0x2198BC00, no extra
  fields/data descriptors, deflate level 9, `03 00` for zero-length entries,
  and `TORRENTZIPPED-<crc32-of-central-directory>`.
- `zip_is_byte_identical_to_reference` is experimental. Miniz deflate is not
  guaranteed to match zlib 1.1.3/1.2.x; do not claim general TorrentZip byte
  identity in README, CLI help or release notes.

### Hashing

- CRC32/MD5/SHA1 are hand-written and must match the known vectors in
  `tests/test_hash.cpp`. Keep incremental and one-shot results identical.
- CRC values from DATs are normalised to lowercase 8-hex strings; MD5/SHA1 to
  32/40 lowercase hex characters. Invalid checksums are dropped, not guessed.

### ContentUnit foundation and read-only discs

- `src/content_unit.h` is the boundary for content kinds. `WholeFileUnit`
  delegates to the existing `Unit`; `BlockedUnit` has a real read-only GameCube
  block implementation. Keep other disc formats data-only until their reader
  lands.
- `AuditReport::units` is `std::vector<ContentUnit>`. New code must use
  `path()`, `relative()`, `set_name()`, `error()`, `is_zip()`,
  `is_dir_group()`, `is_disc()` and `entries()`, not raw `Unit` fields.
  `as_whole_file()` and `as_blocked()` are for typed access only.
- `src/format_class.h` recognizes disc containers by extension: `.iso`,
  `.rvz`, `.wbfs`, `.cso`, `.gcz`, `.chd`, `.nkit`, `.nkit.iso`,
  `.nkit.gcz`. Optional signatures cover `MComprHD`, `RVZ`, `WBFS`, `CISO`
  and the ISO9660 `CD001` descriptor. Everything else defaults to `Cartridge`.
- GameCube `.iso` files are detected by the boot magic `0xC2339F3D`, audited
  by their whole-image hash, and recorded in `AuditReport::gamecube` with
  boot/FST metadata and fixed-size CRC32+SHA1 block summaries.
- CHD v4/v5 files are read-only. Only the 124-byte header probe is read; the
  embedded SHA1 is matched against MAME-style DAT `<disk>` entries. Never
  shell out to chdman, decompress hunks or extract tracks. Unsupported
  versions, wrong magic and truncated headers are reported per file in
  `AuditReport::chd` and JSON `discs.chd[]`; they must never crash or be
  silently skipped.
- `src/disc/platform_sniff.cpp` reads at most 4096 bytes and reports
  `platform_hints[]`. It is a hint layer only: never use it to override
  `format_class.h` or to change single-DAT matching results. With `--dat-dir`,
  `dat_router` may use it only to break a checksum tie between DATs.
- Other disc files are recorded in `AuditReport::disc_paths` and reported as
  unsupported. Never silently classify a disc as a cartridge.
- Disc units (`is_disc()`) and CHD files are excluded from content groups,
  dedup, fix, repack and rename actions. Block and CHD data is report-only;
  do not feed it into cartridge fix paths.
- Keep the C ABI stable. ContentUnit/disc additions are C++ library API
  changes, not C ABI changes.

### Content groups and dedup

- `src/dedup.cpp` buckets entries by CRC, then splits a bucket when SHA1/MD5
  disagree. CRC is only the bucket; the full tuple is the discriminator.
- Missing tuple fields are filled from new members, but two known fields must
  agree. Do not use wildcard equality as an `unordered_map` key.
- DAT entries join the same groups after files. Try normal tuples first, then
  alternate payload tuples for headered formats.
- `fixable` is true only for missing or bad games whose content exists
  elsewhere. Misnamed games are renamed, not content-fixable.
- Alternate-header detection is fixed to the researched offsets: NES/FDS 16,
  Lynx 64, SNES 512, A7800 128, PCE 512, PSID 118/124, SPC 256.
- Dedup reporting is additive. The four `SetStatus` values and existing JSON
  fields must not change; `fixable`, `dedup`, `organize`, `plan` and `fix` are new fields. `routing` and `dats` are multi-DAT-only additions.

### Multi-DAT routing

- `--dat` and `--dat-dir` are mutually exclusive. `--dat-dir` loads every
  `.dat`/`.xml` through `dat_parser`; do not add a second DAT parser.
- `scan_units()` scans/hashes once. `audit_scanned()` reuses that scan for each
  DAT. Do not rescan the folder or rebuild matching/indexing logic in the
  router.
- Routing candidates come only from `Correct`/`Misnamed` checksum matches.
  One candidate routes directly. Multiple candidates use `platform_hints[]`
  to narrow DATs by name/description/path; if exactly one remains, route it.
  Otherwise report `ambiguous` with every candidate. Never assign the first
  DAT. No candidate means `unmatched`; a hint alone must not create a match.
- `--dat-dir` JSON adds `routing` and `dats[]`. Single-`--dat` output and JSON
  shape must stay unchanged; routing is additive and multi-only.
- `--organize` with `--dat-dir` plans per DAT using the routed unit paths and
  the existing `plan_organize()`/`apply_fixes()` path. Do not add a second
  organizer or move implementation. Ambiguous units are excluded.
- `--dedup` and `--repack` are rejected with `--dat-dir` until a per-DAT
  content-group story exists.

### Organize safety

- `src/organizer.cpp` plans only `Correct`/`Misnamed` cartridge sets.
  `--organize` is dry-run by default; `--fix` is required to apply.
- Reuse `safe_filename()` and `apply_fixes()`; do not add another sanitizer or
  copy/move implementation.
- Different-content destinations are conflicts and are never overwritten.
  Identical destinations are `already_organized` no-ops.
- Disc units and CHD files are excluded from organize.

### Fix safety

- `plan_fixes` is a dry run. `apply_fixes(..., apply=false, ...)` must never
  touch the filesystem.
- A destination is re-hashed before a source is removed. A failed verification
  leaves the source untouched and records an error for that action only.
- Hardlinks are only attempted on the same filesystem. A failed hardlink falls
  back to a copy and records the strategy; never fail silently.
- Never delete a file that is the only entry in its content group, is protected
  by a correct/misnamed set, or is the source of an earlier failed action.
- `--repack` requires `--fix`. Write the new ZIP to a temporary path, re-read
  and verify every entry against the expected size/CRC/SHA1, and only then
  replace the target. On mismatch, remove the temporary archive and leave the
  old target and every source untouched. Report the failure for that game only.
- Disc units are never sources or targets for copy/move/repack/rename/organize
  actions in the current phase.

### Matching and statuses

- `correct`: all ROMs matched and the set name matches the DAT name.
- `misnamed`: all ROMs matched, name differs.
- `bad`: a same-named unit exists but a checksum differs.
- `missing`: neither checksums nor name matched.
- Size is checked when the DAT provides it. Name matching is case-insensitive.
- A ZIP is one set; a top-level loose file is one set; loose files in a
  subdirectory form one directory-based set. Keep this behaviour covered by
  tests.

### Threading

- Work is distributed through the small `ThreadPool` in `auditor.cpp`, sized to
  `hardware_concurrency()` unless `--threads` is given.
- Tasks write to distinct pre-sized slots. Do not introduce shared mutable
  state without synchronisation; `unknown` tracking uses `std::atomic<bool>`.
- Results must remain deterministic and ordered like the DAT, regardless of
  thread count.

---

## 4. Release & version bump checklist

Every release (`X.Y.Z`) must keep these in sync:

| File | Value / action |
|------|----------------|
| `CMakeLists.txt` | `project(dater VERSION X.Y.Z …)` |
| `include/dater.h` | `#define DATER_VERSION "X.Y.Z"` |
| `README.md` | version line and any changed CLI/JSON documentation |
| `CHANGELOG.md` | new `## [vX.Y.Z] - YYYY-MM-DD` section (Keep a Changelog) |
| Git tag | annotated `vX.Y.Z` on the release commit |

Notes:

- The CLI prints `DATER_VERSION`; no separate `VERSION` file exists yet.
- Update the fixture DATs only if the audit semantics or fixture ROMs change;
  `tests/test_auditor.cpp` and the CTest regexes assert the exact counts.

---

## 5. Agent safety rules

- **Do not merge PRs, close issues, push to `main`, move/delete tags, or run
  release automation without explicit maintainer approval.**
- Do not force-push to `main`. Do not rewrite published history.
- Keep `CHANGELOG.md` current for user-facing changes.
- Do not commit `build/`, `.openhands/`, `.agent_tmp/`, or local cache folders.
- Do not add dependencies without justification; prefer the existing stack.
- Security: never embed secrets; never pipe remote scripts to a shell; keep
  archive handling Zip-Slip safe.
- When in doubt, open a draft PR with a clear description instead of pushing
  directly.

---

## Quick reference

| Task | Command |
|------|---------|
| Configure + build | `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --parallel` |
| Tests | `ctest --test-dir build --output-on-failure` |
| GUI build (optional) | `cmake --build build --parallel --target dater-gui` |
| GUI screenshots | `QT_QPA_PLATFORM=offscreen ./build/gui/dater-gui --screenshots docs/gui/screenshots` |
| Audit fixtures | `./build/dater --dat tests/fixtures/sample.dat --folder tests/fixtures/roms` |
| JSON audit | `./build/dater --dat tests/fixtures/sample.dat --folder tests/fixtures/roms --json` |
| Rename preview | `./build/dater --dat <dat> --folder <dir> --rename` |
| Dedup preview | `./build/dater --dat <dat> --folder <dir> --dedup` |
| Apply renames + dedup | `./build/dater --dat <dat> --folder <dir> --dedup --hardlink --fix` |
| Repack ZIP fixes | `./build/dater --dat <dat> --folder <dir> --dedup --fix --repack` |
| GameCube fixture | `./build/dater --dat tests/fixtures/gamecube.dat --folder tests/fixtures/gamecube --json` |
