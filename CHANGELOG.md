# Changelog

All notable changes to DaTer are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses
[Semantic Versioning](https://semver.org/).

## [Unreleased]

### Added

- DeTa brand assets under `assets/branding/`: transparent mascot PNG, pixel-grid
  sidebar mark, approved source art and licensing notes.
- Lucide icon set under `assets/icons/lucide/` (ISC) with a Qt6 SVG loader that
  tints icons at runtime. Audit/Settings navigation, pickers, run/pause/cancel,
  settings tabs and skin actions now pair icons with visible text.
- About tab with the DeTa mascot and an explicit note that audit status stays
  text-labeled; empty state with the mascot and a primary "Run your first audit"
  action. Normal launches now start on the empty state instead of demo rows.
- `dater_gui_screenshots_check` CTest and a five-screen `--screenshots` capture
  (main results, progress, settings, About, empty state).
- Optional Qt6 Widgets `dater-gui` visual mockup for the audit workspace,
  non-blocking progress area and settings stub. It is built only when Qt6 is
  available and links only through `include/dater.h`.
- Runtime skin seed at `skins/default/default.qss` plus `manifest.json`.
- `--screenshots <dir>` for reproducible offscreen PNG captures and `--rtl`
  for mirrored-layout QA.

### Changed

- The GUI now requires Qt6 Svg in addition to Widgets/Concurrent. Brand and
  icon assets are copied next to `dater-gui` at build time and installed with
  the target.
- The sidebar has a `WORKSPACE` section label and icons; settings tabs have
  icons and section labels. Status-bar messages avoid trailing punctuation and
  use 8px contents margins so RTL bidi does not move a period to the leading
  edge.
- `DATER_BUILD_GUI` CMake option (default `ON`); Qt6 is auto-detected and
  skipped when unavailable. The CLI, core libraries and tests keep building
  without Qt6.
- README, AGENTS and `docs/gui/README.md` document Qt6 packages, screenshot
  capture, branding rules, icon licensing and current RTL caveats.

## [0.7.0] - 2026-12-13

### Added

- `--dat-dir <dir>`: loads every `.dat`/`.xml` DAT through the existing
  `dat_parser` and audits a mixed folder against all of them. `--dat` and
  `--dat-dir` are mutually exclusive.
- `src/dat_router.{h,cpp}`: checksum-primary routing across loaded DATs.
  One matching DAT routes directly; multiple matches are narrowed by matching
  the unit's `platform_hints[]` against DAT name/description/path. Unresolved
  duplicates are reported as `ambiguous` with every candidate; no match is
  `unmatched`.
- Multi-DAT JSON: top-level `routing` summary with per-DAT
  matched/misnamed/bad/missing/routed counts, `ambiguous[]`, `hint_resolved[]`
  and `unmatched[]`, plus a `dats[]` array whose entries keep the existing
  per-DAT report shape.
- `--organize` with `--dat-dir`: routed units are planned per DAT through the
  existing organizer, so each set lands under its own matched DAT's name.
  Ambiguous units are excluded.
- Synthetic two-DAT fixtures and tests for disjoint routing, `.dat`/`.xml`
  loading, hint-resolved duplicates, ambiguous duplicates without a hint,
  unmatched files, per-DAT organize placement, multi-DAT JSON, and the
  mutually exclusive CLI flags.

### Changed

- The version is now 0.7.0.
- `src/auditor.cpp` exposes `scan_units()` and `audit_scanned()` so the router
  scans/hashes once and reuses the existing index/matching code per DAT.
- `rename_misnamed()` accepts an optional routed-path filter for multi-DAT
  `--fix`.
- `plan_organize()` accepts an optional routed-path filter; single-DAT calls
  are unchanged.
- `--dedup` and `--repack` are rejected with `--dat-dir` for now.

### Notes

- Single-`--dat` output and JSON shape are unchanged; `routing`/`dats` only
  appear with `--dat-dir`.

## [0.6.0] - 2026-12-13

### Added

- `src/disc/platform_sniff.{h,cpp}`: content-based platform hints for Sega
  Saturn (both `SEGA SEGASATURN` at 0x10 and `SEGA SATURN ` at 0), Sega CD
  (`SEGADISCSYSTEM` at 0x10 or `SEGA_CD` at 0), PC-Engine CD and Neo Geo CD.
  Only the first 4096 bytes are read; no extension is required.
- `AuditReport::platform_hints` and JSON `platform_hints[]` with stable IDs
  (`saturn`, `sega_cd`, `pc_engine_cd`, `neo_geo_cd`) and display labels.
  Hints are additive: `format_class.h` and all matching results are unchanged.
- Synthetic platform fixtures and tests covering both Saturn variants, both
  Sega CD variants, PC-Engine CD, Neo Geo CD, generic files, and regression
  checks that GameCube/CHD reports remain unaffected.
- `src/organizer.{h,cpp}` and `--organize <root>`: a DAT-driven physical
  layout for `Correct`/`Misnamed` cartridge sets. Single files go to
  `<root>/<DAT name>/<canonical game name><ext>`, ZIPs to the same path with
  `.zip`, and directory sets to
  `<root>/<DAT name>/<canonical game name>/<entry>`.
- JSON `organize` section with per-game source, destination, operation,
  status, bytes and conflicts. Statuses are `planned`, `already_organized`,
  `conflict`, `missing_source`, `applied` and `failed`.
- Shared `src/safe_name.h` so `--rename` and `--organize` use the exact same
  sanitizer.
- Organizer tests for canonical paths, sanitizer reuse, multi-file directory
  sets, dry-run vs. real copy, move success, different/identical destination
  conflicts, and forced-corruption move rollback.

### Changed

- The version is now 0.6.0.
- `--fix` now applies the organizer plan when `--organize` is present.
- Move actions respect `replace=false`: a destination that appears after
  planning is never overwritten.

### Notes

- DaTer still accepts one `--dat` per run. Platform hints are report-only
  until multi-DAT loading and hint-driven DAT selection land.

## [0.5.0] - 2026-12-13

### Added

- `src/disc/chd.{h,cpp}`: read-only CHD header reader. It validates the
  `MComprHD` magic, recognises v4 and v5, and extracts the embedded SHA1 from
  the version-specific offset. Only the 124-byte header probe is read; no hunk
  decoding, track extraction or external tool is used.
- Explicit CHD error results: `not_chd`, `truncated`, `unsupported_version`
  and `io_error`, each with a legible message. Unsupported versions are
  reported per file instead of crashing or being silently skipped.
- `Disk` entries in the shared DAT model. Logiqx `<disk name= sha1=>` and
  ClrMamePro `disk (...)` blocks both populate `Game::disks`.
- CHD audit reporting: valid headers are matched against DAT disk SHA1 values
  and reported in JSON under `discs.chd[]` with `matched`, `misnamed`,
  `mismatched`, `unmatched`, `unsupported_version`, `not_chd`, `truncated` or
  `io_error` status. CHD files are read-only and never enter dedup, fix,
  repack or rename paths.
- `.chd` is classified as a disc container by extension, and the `MComprHD`
  signature is recognised by the header sniff.
- Synthetic CHD v4/v5 fixtures and tests for SHA1 offsets, wrong magic,
  truncated input, unsupported versions, ClrMamePro disk parsing, mismatched
  audit status and end-to-end `discs.chd[]` JSON matching.

### Changed

- The version is now 0.5.0.
- Disk-only DAT entries are omitted from the cartridge `stats` table and
  handled by the CHD report, so MAME disk sets are not counted as missing
  ROM sets.

### Notes

- CHD support is header metadata only. There is no chdman/nintool invocation,
  no CHD decompression, no track extraction and no CHD write path.
- GameCube and CHD reporting remain read-only; `discs.supported` stays `false`
  because no disc-level fix, repack or write action exists.

## [0.4.0] - 2026-12-13

### Added

- `src/zip_writer.{h,cpp}`: deterministic TorrentZip-style ZIP output built on
  the existing vendored miniz. The layout uses `/` names, case-insensitive
  entry order with a case-sensitive tie-break, the fixed DOS timestamp
  `0x2198BC00`, no extra fields or data descriptors, deflate level 9, the
  two-byte `03 00` empty deflate stream for zero-length entries, and the
  `TORRENTZIPPED-<crc32-of-central-directory>` comment.
- Canonical ZIP verification helpers: `zip_verify_sources()` re-reads a new
  archive and checks entry names, sizes, CRC32 and optional SHA1;
  `zip_is_byte_identical_to_reference()` is a separate, experimental pair-wise
  byte comparison.
- `--repack` (requires `--fix`, implies `--dedup`). Bad or missing sets whose
  content is scattered across ZIP entries can be rebuilt into a correct ZIP.
  The new archive is verified against the DAT before the target is replaced;
  on any mismatch the temporary output is deleted and all sources remain
  untouched. Failures are reported per game and never abort the run.
- `FixOp::Repack`, `FixAction::repack_sources`, `FixResult::repacked`, and
  JSON `fix.repacked` / plan `repack_entries` fields.
- `src/disc/gamecube.{h,cpp}`: read-only GameCube boot.bin parser (game code,
  maker code, disc number/version, `0xC2339F3D` magic, title, DOL/FST offsets)
  and FST file listing. Synthetic fixture only; no copyrighted disc data.
- Real GameCube `BlockedUnit` population: 32 KiB fixed-size blocks over the
  image data region, each with `ContentBlock { offset, size, crc, sha1 }`.
  `summarize_blocks()` reports count, total size, unique blocks/bytes,
  duplicate blocks and dedup potential.
- GameCube `.iso` files are audited by their whole-image DAT hash, then
  reported in JSON under `discs.gamecube[]` with boot/FST metadata and a
  `blocks` summary. `discs.supported` remains `false` because no disc-level
  fix, repack or write action exists yet.
- Tests: canonical layout fields and hand-built central directory, zero-length
  entries, deterministic output, repack round trip, bad-ZIP repair, forced
  source mismatch rollback, GameCube boot/FST parsing, deterministic block
  splitting, duplicate-block summaries and GameCube JSON reporting.
- `docs/phase4-repack-and-gamecube.md` documents the repack safety contract,
  the canonical layout caveat and the read-only GameCube scope.

### Changed

- `Unit` and `ContentUnit` expose `is_disc()`. GameCube images are audited as
  whole files but excluded from content groups and from dedup, fix, repack and
  rename actions, so no disc-level fix path exists.
- `AuditReport` gains `std::vector<GameCubeInfo> gamecube`; the CLI stderr note
  distinguishes read-only GameCube images from unsupported disc containers.
- The version is now 0.4.0.

### Notes

- The canonical writer is **layout-only**. Byte-for-byte identity with a
  reference TorrentZip archive also depends on miniz's deflate matching
  zlib 1.1.3/1.2.x at level 9. That is not guaranteed and is not claimed;
  `zip_is_byte_identical_to_reference()` exists only to check a specific pair
  experimentally. README and CLI help do not claim TorrentZip compatibility.
- GameCube support is read-only metadata/block reporting. There is no disc
  block extraction, dedup participation, repacking, writing or Wii support.

## [0.3.0] - 2026-12-13

### Added

- `src/content_unit.h`: a `ContentUnit` boundary with `WholeFileUnit` and
  `BlockedUnit`. `WholeFileUnit` is a thin wrapper around the existing `Unit`
  and preserves cartridge/ZIP audit and dedup behavior exactly.
- `BlockedUnit` data model for future disc images: configurable block size,
  stride, payload offset, total size and `ContentBlock { offset, size, crc,
  sha1 }` entries. No block reader or splitter is implemented yet.
- `src/format_class.h`: cartridge-vs-disc classifier. Disc extensions are
  `.iso`, `.rvz`, `.wbfs`, `.cso`, `.gcz`, `.nkit`, `.nkit.iso` and
  `.nkit.gcz`; optional header signatures cover `RVZ`, `WBFS`, `CISO` and the
  ISO9660 `CD001` descriptor.
- Disc detection reporting. Detected disc files are listed in the text report,
  exposed as JSON `discs { detected, supported, paths }`, and announced on
  stderr as detected but not yet supported. They are never silently treated as
  cartridges.
- `docs/phase3-disc-foundation.md` explains the block model, the CRC32+size+
  SHA1 choice, stride/padding awareness, and how block groups will plug into
  `dedup.cpp`.
- New tests for the `WholeFileUnit`/`ContentUnit` wrappers, the `BlockedUnit`
  data model, the format classifier, and the CLI disc-detection report.

### Changed

- `AuditReport::units` is now `std::vector<ContentUnit>`. The scanner still
  creates `Unit` objects internally and wraps them as `WholeFileUnit` when the
  report is assembled. The matching and dedup engines consume `ContentUnit`
  accessors instead of raw `Unit` fields.
- This is a C++ library API change; the C ABI in `include/dater.h` is
  unchanged. Cartridge/ZIP behavior, statuses and existing JSON fields are
  unchanged.

## [0.2.0] - 2026-12-13

### Added

- Content-addressable dedup engine in `src/dedup.{h,cpp}`: entries are grouped
  by CRC, split by SHA1/MD5 when they disagree, and DAT entries are merged into
  the same groups. Missing tuple fields are filled without merging conflicts.
- Alternate-header hashing for NES, FDS, Lynx, SNES, A7800, PC Engine, PSID and
  SPC. DAT entries that store payload hashes now match files and ZIP entries
  that include a header.
- Additive dedup reporting: duplicate groups, duplicate entries and bytes,
  reclaimable bytes, repack-required bytes, unknown groups and fixable sets.
  The four existing statuses and the 0.1.0 JSON fields are unchanged.
- `--dedup` to enable alternate-header hashing and print a dedup plan.
- `--hardlink` and `--move` planner options. Hardlinks are only attempted on
  the same filesystem and fall back to a verified copy with the strategy
  reported per file.
- `--fix` now also applies the dedup plan. Destinations are re-hashed before a
  source is removed; a failed verification leaves the source untouched and
  records a per-entry error instead of aborting the run.
- New tests: header detection for every supported format, payload hashing,
  content grouping, CRC-collision splitting, incomplete tuples, alternate
  matching for loose files and ZIP entries, end-to-end parent/clone dedup, and
  failure tests for unverified moves/deletes.
- `src/header.{h,cpp}` and `src/model.h` to keep the shared scanning model and
  header table out of the auditor implementation.

### Changed

- `Entry` now carries `header_type`, `header_len` and `alt_*` fields.
- `Rom` now carries `merge` and `nodump`; nodump entries are excluded from
  matching and dedup.
- `zip_hash_entries` accepts an optional `want_alt` flag and fills payload
  hashes from streamed decompression.
- README, AGENTS.md and the Phase 2 design note describe the dedup model and
  the fix safety rules.

## [0.1.0] - 2026-12-13

### Added

- Project scaffold: C++17 static and shared libraries, `dater` CLI, C ABI in
  `include/dater.h`, CMake build, GPL-3.0 license, README and AGENTS.md.
- Streaming Logiqx XML DAT parser (`datafile`, `header`, `game`, `machine`,
  `rom`) with entity decoding, CDATA, comments and DOCTYPE support.
- Legacy ClrMamePro text DAT parser (`clrmamepro`, `game`, nested `rom`) with
  quoted and bare values, producing the same `Dat`/`Game`/`Rom` model.
- Hand-written streaming CRC32, MD5 and SHA1 with no external crypto
  dependency.
- ZIP central-directory reader (`ZipEntryMeta`) and streamed entry hashing,
  backed by vendored miniz. No extraction to disk.
- Parallel auditor with a `std::thread` pool sized to
  `hardware_concurrency()` (overridable with `--threads`).
- Classification as `correct`, `misnamed`, `bad`, `missing`, plus unknown file
  reporting.
- Human-readable table and `--json` audit output.
- `--rename` (preview) and `--fix` (apply) for misnamed sets, with
  non-overwriting, path-sanitised targets.
- Catch2 test suite covering XML edge cases, hash vectors, ZIP metadata and
  entry hashing, both DAT parsers, end-to-end audits, directory-based sets,
  rename/fix, thread determinism and the C ABI.
- Fixture Logiqx and ClrMamePro DATs plus a fixture ROM folder.
- GitHub Actions quality workflow building and testing on Linux, Windows and
  macOS with warnings treated as errors.
