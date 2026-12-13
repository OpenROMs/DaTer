# Changelog

All notable changes to DaTer are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses
[Semantic Versioning](https://semver.org/).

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
