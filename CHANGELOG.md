# Changelog

All notable changes to DaTer are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses
[Semantic Versioning](https://semver.org/).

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
