# DaTer

**DaTer — Save $$$ on ROM storage.**

## Why DaTer

DaTer verifies and organizes ROM/DAT collections the way clrmamepro and
RomVault do, but as a single native C++17 binary with zero .NET, Mono or Wine
runtime dependency. Auditing is multi-threaded, DATs and ZIPs are read with
streaming, hand-rolled code, and content-addressable deduplication cuts real
storage costs on large collections.

DaTer is part of the [OpenROM](https://github.com/M5Devs/OpenROM) family and
follows the same philosophy: a small, self-contained C++17 core with no
third-party runtime dependencies beyond a vendored ZIP reader and JSON writer.

- **License:** GPL-3.0-only
- **Language:** C++17
- **Version:** 0.7.0

## Features

- **Logiqx XML DATs** (No-Intro, Redump, TOSEC, MAME) parsed with a streaming
  scanner. The document is never loaded into memory as a DOM, so multi-hundred
  megabyte MAME DATs stay cheap.
- **ClrMamePro `.dat` files** parsed by a small tokenizer into the same
  `Dat`/`Game`/`Rom` model.
- **ZIP-aware scanning.** CRC32 and uncompressed size are read straight from
  the ZIP central directory; entries are never extracted to disk. MD5/SHA1 are
  computed by streaming decompression through the hash objects.
- **Content groups.** Identical files are grouped by `(size, crc32, md5, sha1)`
  so duplicate bytes and reclaimable space are reported for every collection.
  Missing or bad sets whose content exists elsewhere are marked `fixable`.
- **Alternate-header matching.** NES, FDS, Lynx, SNES, A7800, PC Engine, PSID
  and SPC headers are detected, and payload hashes are matched against DATs
  that store headerless checksums.
- **Safe dedup fixes.** A copy/hardlink/move planner previews by default and
  only applies with `--fix`; destinations are re-hashed before any source is
  removed.
- **DAT-driven organize/sort.** `--organize <root>` plans a
  `<root>/<DAT name>/<canonical game name>.<ext>` layout for verified matches.
  It is dry-run by default and reuses the same copy/hardlink/move safety model
  as dedup: verify the destination before removing any source, never overwrite
  different content, and treat identical destinations as already organized.
- **Multi-DAT auto-routing.** `--dat-dir <dir>` loads every `.dat`/`.xml` in a
  folder, routes each scanned unit by exact checksum first, and uses content
  platform hints only to break ties between DATs. A checksum that matches
  several DATs without a resolving hint is reported as `ambiguous`; it is
  never silently assigned to the first match. See
  `docs/phase7-multi-dat-routing.md`.
- **ZIP repacking.** `--repack` rebuilds a bad or missing set from entries
  scattered across other ZIPs. The new archive is re-read and verified against
  the DAT before the old archive is replaced; any mismatch removes the partial
  output and leaves every source untouched.
- **Canonical ZIP layout.** New archives follow the TorrentZip-style ordering,
  timestamp, no-extra-field and archive-comment rules. This is layout-only:
  byte-for-byte identity with reference TorrentZip tools is not yet claimed.
- **Read-only GameCube support.** GameCube `.iso` files are audited by their
  whole-image DAT hash and reported with boot.bin metadata, FST file listings
  and a fixed-size CRC32+SHA1 block summary. No disc fix, repack or write
  action is performed.
- **Read-only CHD header support.** `.chd` files are matched against MAME-style
  `<disk>` DAT entries using the SHA1 embedded in the CHD v4/v5 header. No
  chdman, no decompression and no hunk extraction; unsupported versions are
  reported per file instead of being silently skipped.
- **Content-based platform hints.** Saturn, Sega CD, PC-Engine CD and Neo Geo
  CD signatures are detected from the first 4 KiB of a file, independent of
  extension. Hints are additive and do not change today's cartridge/disc
  classification or matching results.
- **Disc-aware content foundation.** `ContentUnit` keeps the existing
  whole-file cartridge path and adds a `BlockedUnit` data model for future
  disc images. Disc containers (`.iso`, `.rvz`, `.wbfs`, `.cso`, `.gcz` and
  NKit variants) are detected and reported as not yet supported instead of
  being misclassified as cartridges.
- **Hand-written hashing.** CRC32, MD5, and SHA1 are implemented in
  `src/hash.cpp` with no OpenSSL, Botan, or other crypto dependency.
- **Parallel by default.** A `std::thread` pool sized to
  `hardware_concurrency()` hashes files and matches sets concurrently.
- **Four audit statuses:** Correct, Misnamed, Bad, Missing — plus unknown files.
- **Human table and `--json` output.**
- **Safe renaming** for misnamed sets (`--rename` to preview, `--fix` to apply).
- **C ABI** in `include/dater.h` so the Qt6 GUI mockup and future FFI layers
  can use the same engine.

## Build

Requirements: CMake ≥ 3.16, a C++17 compiler, and (for tests) network access
the first time CMake fetches the Catch2 single header.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

The CLI is written to `build/dater` (`build/dater.exe` on Windows). Both a
static library (`libdater_static.a`) and a shared library (`libdater.so` /
`dater.dll`) are built.

On Linux and macOS the repository root also contains a `./dater` convenience
launcher that runs `build/dater`, so the commands below work from the checkout
root.

### Optional Qt6 GUI mockup

Phase 9 adds the DeTa brand mark, a Lucide icon set, an About screen and an
empty state to the Phase 8 visual-review-only `dater-gui`. It is still a Qt6
Widgets mockup, not a finished desktop app. It links only through the public
C ABI in `include/dater.h`; the CLI, core libraries and tests still build
without Qt6.

| Main results | Audit progress | Settings |
|---|---|---|
| ![Main results](docs/gui/screenshots/01-main-results.png) | ![Audit progress](docs/gui/screenshots/02-audit-progress.png) | ![Settings](docs/gui/screenshots/03-settings.png) |

| About DeTa | Empty state | |
|---|---|---|
| ![About DeTa](docs/gui/screenshots/04-about.png) | ![Empty state](docs/gui/screenshots/05-empty-state.png) | |

Qt6 is optional. CMake tries `find_package(Qt6 COMPONENTS Widgets Concurrent
Svg QUIET)` and skips `dater-gui` when Qt6 or Qt SVG is unavailable. Set
`-DDATER_BUILD_GUI=OFF` to skip the search entirely.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DDATER_WERROR=ON
cmake --build build --parallel --target dater-gui
# Binary: build/gui/dater-gui (build/gui/dater-gui.exe on Windows)
./build/gui/dater-gui
```

Render the five review screenshots without a display:

```bash
QT_QPA_PLATFORM=offscreen ./build/gui/dater-gui --screenshots docs/gui/screenshots
```

Qt6 packages:

| OS | Packages |
|---|---|
| Debian/Ubuntu | `sudo apt install qt6-base-dev qt6-base-dev-tools qt6-svg-dev` |
| Fedora | `sudo dnf install qt6-qtbase-devel qt6-qtsvg-devel` |
| macOS | `brew install qt` (or `brew install qt@6`), then configure with `-DCMAKE_PREFIX_PATH="$(brew --prefix qt)"` |
| Windows | Qt Online Installer: Qt 6.x, MSVC 2019/2022 64-bit, including Qt SVG. Or `vcpkg install qtbase qtsvg`, then pass the vcpkg toolchain file. |

The GUI loads its stylesheet at runtime from
`skins/default/default.qss` next to the executable, with a small
`skins/default/manifest.json` stub. It is deliberately not a Qt resource: this
is the seed of the future `.orskin` system. Brand and icon assets are copied
from `assets/` next to the executable at build time and installed with the
target.

DeTa, the archive-cabinet mascot, is decorative: it appears only in the sidebar
mark, the About tab, the empty state and the window/app icon. Audit status is always the same
text-labeled Correct/Misnamed/Bad/Missing pills. Icons are Lucide (ISC) and are
always paired with visible text. See `docs/gui/README.md` for the branding,
accessibility and current RTL notes.

## Usage

```bash
# Human-readable audit
./build/dater --dat tests/fixtures/sample.dat --folder tests/fixtures/roms

# Machine-readable audit
./build/dater --dat tests/fixtures/sample.dat --folder tests/fixtures/roms --json

# Also verify against MD5/SHA1 when the DAT provides them
./build/dater --dat no-intro.xml --folder /roms --sha1 --md5 --threads 8

# Preview renames for misnamed sets, then apply them
./build/dater --dat no-intro.xml --folder /roms --rename
./build/dater --dat no-intro.xml --folder /roms --fix

# Report duplicate content and preview a dedup plan
./build/dater --dat no-intro.xml --folder /roms --dedup

# Apply the plan with hardlinks (same filesystem), verifying every copy first
./build/dater --dat no-intro.xml --folder /roms --dedup --hardlink --fix

# Rebuild fixable sets from ZIP entries, verifying the new archive first
./build/dater --dat no-intro.xml --folder /roms --dedup --fix --repack

# Preview a DAT-driven layout, then apply it with verified copies
./build/dater --dat no-intro.xml --folder /roms --organize /sorted
./build/dater --dat no-intro.xml --folder /roms --organize /sorted --fix

# Move instead of copy; the source is removed only after destination verification
./build/dater --dat no-intro.xml --folder /roms --organize /sorted --move --fix

# Load a folder of per-system DATs and route a mixed folder
./build/dater --dat-dir /dats --folder /mixed --json

# Route and organize each set under its own matched DAT's name
./build/dater --dat-dir /dats --folder /mixed --organize /sorted
./build/dater --dat-dir /dats --folder /mixed --organize /sorted --fix
```

### Options

| Option | Description |
|--------|-------------|
| `--dat <file>` | Logiqx XML or ClrMamePro DAT file (required unless `--dat-dir`) |
| `--dat-dir <dir>` | Folder of `.dat`/`.xml` DATs, one per system (mutually exclusive with `--dat`) |
| `--folder <dir>` | Folder containing ROMs and ZIP archives (required) |
| `--json` | Emit the audit report as JSON |
| `--threads <n>` | Worker threads (default: one per CPU core) |
| `--md5` | Compute MD5 and use it when the DAT has MD5 values |
| `--sha1` | Compute SHA1 and use it when the DAT has SHA1 values |
| `--no-recursive` | Scan only the top-level folder |
| `--rename` | Print the renames that would fix misnamed sets |
| `--dedup` | Group identical content, hash alternate headers, and print a dedup plan |
| `--hardlink` | Prefer hardlinks when applying dedup fixes (same filesystem only) |
| `--move` | Allow moving a source instead of copying it |
| `--repack` | Rebuild fixable sets as canonical ZIPs (requires `--fix`; implies `--dedup`) |
| `--organize <root>` | Plan a DAT-driven layout under `root`; dry-run unless `--fix` is also given |
| `--fix` | Apply renames and the dedup/organize plans |
| `-h`, `--help` | Show help |
| `-V`, `--version` | Show the version |

### Statuses

| Status | Meaning |
|--------|---------|
| `correct` | Every ROM in the set matched its checksum and the set name matches the DAT. |
| `misnamed` | Every ROM matched, but the file/archive/directory name differs from the DAT name. |
| `bad` | A file with the expected set name exists, but at least one checksum differs. |
| `missing` | No file matched the checksums and no file carries the expected name. |

Files that match no DAT entry are listed under `unknown` (and in the text
report after the summary).

### CHD statuses

CHD files are reported separately under `discs.chd[]`:

| Status | Meaning |
|--------|---------|
| `matched` | Header SHA1 matches a DAT `<disk>` entry and the filename matches. |
| `misnamed` | Header SHA1 matches, but the filename differs from the DAT disk name. |
| `mismatched` | A DAT disk with the same name exists, but its SHA1 differs. |
| `unmatched` | The header is valid but no DAT disk matches by SHA1 or name. |
| `unsupported_version` | The CHD magic is valid, but the version is not v4/v5. |
| `not_chd` | The file does not start with `MComprHD`. |
| `truncated` | The header is shorter than the version-specific SHA1 offset. |
| `io_error` | The file could not be opened. |

### JSON output

```json
{
  "tool": "dater",
  "version": "0.7.0",
  "dat": {
    "path": "tests/fixtures/sample.dat",
    "name": "Sample DAT",
    "description": "DaTer fixture DAT & audit sample",
    "version": "1.0"
  },
  "folder": "tests/fixtures/roms",
  "options": { "md5": false, "sha1": false, "dedup": false, "hardlink": false, "move": false, "repack": false, "threads": 4 },
  "stats": {
    "total": 5,
    "correct": 2,
    "misnamed": 1,
    "bad": 1,
    "missing": 1,
    "unknown": 0
  },
  "dedup": {
    "groups": 0,
    "duplicate_entries": 0,
    "duplicate_bytes": 0,
    "reclaimable_bytes": 0,
    "repack_required_bytes": 0,
    "unknown_groups": 0,
    "fixable_games": 0
  },
  "games": [
    {
      "name": "Game B",
      "description": "Game B",
      "status": "misnamed",
      "fixable": false,
      "detail": "checksums match; found as \"Misnamed Set\", rename to \"Game B.bin\"",
      "matched_path": "tests/fixtures/roms/Misnamed Set.bin",
      "matched_name": "Misnamed Set",
      "suggested_name": "Game B.bin",
      "roms": [
        {
          "name": "Game B.bin",
          "size": 20,
          "found": true,
          "expected_crc": "e06bb6dd",
          "expected_md5": "d21c84d7a7ddcb974434ef70b563c411",
          "expected_sha1": "45e189245182dd7f9916f59fd13d3b9c77920344",
          "actual_name": "Misnamed Set.bin",
          "actual_crc": "e06bb6dd",
          "actual_md5": null,
          "actual_sha1": null
        }
      ]
    }
  ],
  "unknown": [],
  "discs": {
    "detected": 0,
    "supported": false,
    "paths": [],
    "gamecube": [],
    "chd": []
  },
  "platform_hints": [],
  "organize": {
    "enabled": true,
    "root": "/sorted",
    "system": "Sample DAT",
    "planned": 3,
    "already_organized": 0,
    "conflicts": 0,
    "missing_sources": 0,
    "applied": 0,
    "failed": 0,
    "planned_bytes": 284,
    "applied_bytes": 0,
    "actions": [
      {
        "game": "Game A",
        "source": "tests/fixtures/roms/Game A.bin",
        "target": "/sorted/Sample DAT/Game A.bin",
        "op": "copy",
        "status": "planned",
        "bytes": 20,
        "strategy": "organize-copy",
        "error": null
      }
    ]
  },
  "plan": [],
  "fix": {
    "planned": 0,
    "applied": 0,
    "repacked": 0,
    "failed": 0,
    "planned_reclaimed_bytes": 0,
    "reclaimed_bytes": 0
  }
}
```

`--dat-dir` adds a top-level `routing` summary and a `dats[]` array. Each
`dats[]` entry is the same per-DAT report shape shown above, including its own
`dat`, `stats`, `games` and `organize` sections. The `dats[]` entry below is
truncated for brevity.

```json
{
  "tool": "dater",
  "version": "0.7.0",
  "mode": "multi_dat",
  "dat_dir": "tests/fixtures/multi/dats",
  "folder": "tests/fixtures/multi/roms",
  "routing": {
    "routed": 3,
    "dats": [
      {
        "name": "Sega - Saturn",
        "path": "tests/fixtures/multi/dats/system_a.xml",
        "matched": 1,
        "misnamed": 2,
        "bad": 0,
        "missing": 0,
        "routed": 2
      }
    ],
    "hint_resolved": [
      {
        "path": "saturn_shared.bin",
        "dat": "Sega - Saturn",
        "platform_hint": "saturn"
      }
    ],
    "ambiguous": [
      {
        "path": "plain_shared.bin",
        "candidates": ["Sega - Saturn", "Sega - Sega CD"],
        "platform_hint": null
      }
    ],
    "unmatched": ["unknown.bin"]
  },
  "dats": [
    {
      "dat": {
        "name": "Sega - Saturn",
        "path": "tests/fixtures/multi/dats/system_a.xml"
      }
    }
  ]
}
```

## Architecture

| Path | Purpose |
|------|---------|
| `include/dater.h` | Public C ABI (`dater_audit_json`, `dater_version`, …). |
| `src/xml.{h,cpp}` | Streaming XML scanner (`on_start` / `on_end` / `on_text`) with entity decoding, CDATA, comments and DOCTYPE handling. |
| `src/header.{h,cpp}` | Console-header detection (NES/FDS/Lynx/SNES/A7800/PCE/PSID/SPC) and payload offsets. |
| `src/hash.{h,cpp}` | Hand-rolled streaming CRC32, MD5 and SHA1, including payload hashes after a detected header. |
| `src/zip.{h,cpp}` | ZIP central-directory metadata (`ZipEntryMeta`) and streaming entry hashing, backed by vendored miniz. |
| `src/zip_writer.{h,cpp}` | Canonical TorrentZip-style ZIP writer, entry verifier and experimental byte-identical comparison helper. |
| `src/disc/gamecube.{h,cpp}` | Read-only GameCube boot header, FST listing and fixed-size block hashing. |
| `src/disc/chd.{h,cpp}` | Read-only CHD v4/v5 header parser and embedded SHA1 reader. No decompression, hunk extraction or write path. |
| `src/disc/platform_sniff.{h,cpp}` | Read-only content sniff for Saturn, Sega CD, PC-Engine CD and Neo Geo CD signatures. Additive hints only. |
| `src/dat_parser.{h,cpp}` | Shared `Dat` / `Game` / `Rom` model, Logiqx XML parser, ClrMamePro tokenizer/parser, format sniffing. |
| `src/model.h` | Shared `Entry` / `Unit` scanning model. |
| `src/content_unit.h` | `ContentUnit` boundary: `WholeFileUnit` wraps the existing `Unit`; `BlockedUnit` now carries real GameCube blocks. |
| `src/format_class.h` | Cartridge-vs-disc classifier (extensions plus optional header signatures). |
| `src/dedup.{h,cpp}` | Content groups, alternate-header matching, dedup statistics and the copy/hardlink/move/repack planner. |
| `src/organizer.{h,cpp}` | DAT-driven layout planning and verified copy/hardlink/move application. |
| `src/dat_router.{h,cpp}` | Multi-DAT loading, checksum-primary routing, hint tie-breaking, and routed organizer plans. |
| `src/safe_name.h` | The shared `safe_filename()` used by `--rename` and `--organize`. |
| `src/auditor.{h,cpp}` | Folder scanning, checksum indexing, parallel matching, classification, rename planner, text/JSON renderers. |
| `src/c_api.cpp` | C ABI implementation over the auditor. |
| `src/cli.cpp` | `dater` command-line front end. |
| `gui/` | Optional Qt6 Widgets `dater-gui` mockup. Links only to `include/dater.h`; never includes internal headers. |
| `skins/default/` | Runtime QSS skin and `manifest.json` stub copied next to `dater-gui`. |
| `third_party/miniz/` | Vendored miniz (zlib license). |
| `third_party/nlohmann/` | Vendored nlohmann/json single header (MIT). |
| `tests/` | Catch2 tests and fixture DATs/ROMs. |

### Design notes

- **Streaming XML.** `xml::scan_file` keeps a bounded sliding window and emits
  SAX-style callbacks. `dat_parser` keeps only the current game, not the whole
  document.
- **ZIP without extraction.** `zip_list_meta` reads CRC32 and size from the
  central directory. `zip_hash_entries` decompresses each entry through a
  callback that feeds CRC32/MD5/SHA1, so no entry is buffered in memory.
- **Parallel pipeline.** Units (files, archives, or directories) are hashed on
  a thread pool, then games are matched on the same pool. Results are written
  to pre-sized slots, so output order is deterministic.
- **Set units.** A `.zip` is one set. A loose file at the top level is one set.
  Loose files inside a subdirectory are grouped into one directory-based set,
  matching the clrmamepro convention for multi-file sets.
- **Rename safety.** Targets are reduced to a single filename (path separators
  are replaced), existing targets are never overwritten, and a dry run is the
  default (`--rename`), with `--fix` required to touch the filesystem.
- **Content groups.** `src/dedup.cpp` buckets entries by CRC, splits the bucket
  when a stronger hash disagrees, and merges missing tuple fields. DAT entries
  join the same groups, so a missing or bad game can be marked fixable when its
  content exists elsewhere. Alternate payload hashes let headerless DATs match
  headered files.
- **ContentUnit boundary.** The auditor and dedup engine consume
  `ContentUnit` accessors, not raw file paths. `WholeFileUnit` delegates to the
  existing `Unit` unchanged; `BlockedUnit` now has a real read-only GameCube
  block implementation. See `docs/phase3-disc-foundation.md` and
  `docs/phase4-repack-and-gamecube.md`.
- **Disc detection.** `src/format_class.h` routes cartridges to the existing
  whole-file path. GameCube `.iso` files are audited by their whole-image hash
  and reported read-only with FST and block summaries. CHD v4/v5 headers are
  matched to DAT `<disk>` SHA1 values without decompression. Other disc
  containers are listed as unsupported. Disc units and CHD files are excluded
  from dedup, fix, repack, rename and organize actions.
- **Platform hints.** `src/disc/platform_sniff.cpp` probes the first 4 KiB for
  known Saturn/Sega CD/PC-Engine CD/Neo Geo CD signatures and reports them in
  `platform_hints[]`. This is a hint layer, not a classifier; no single-DAT
  matching decision changes. `--dat-dir` uses it only to break a checksum tie
  between DATs, never to create a match on its own.
- **Canonical ZIP caveat.** The writer is layout-only. Byte identity with a
  reference TorrentZip archive also depends on the exact deflate stream; miniz
  is not guaranteed to match zlib 1.1.3/1.2.x at level 9. Use
  `zip_is_byte_identical_to_reference()` only as an experimental pair check.
- **Multi-DAT routing.** `src/dat_router.cpp` parses each DAT through the
  existing `dat_parser`, scans/hashes the folder once through `scan_units()`,
  and calls `audit_scanned()` per DAT. Routing candidates come from
  `Correct`/`Misnamed` checksum matches only. One candidate is routed directly.
  Multiple candidates are narrowed by matching the unit's `platform_hints[]`
  against the DAT name/description/path; a single remaining candidate wins,
  otherwise the unit is `ambiguous` with every candidate listed. No candidate
  means `unmatched`. A hint is never used without a checksum candidate.
- **Organize layout.** `src/organizer.cpp` considers `Correct` and `Misnamed`
  games only. A single-file set goes to
  `<root>/<DAT name>/<canonical game name><source extension>`; a ZIP set goes
  to `<root>/<DAT name>/<canonical game name>.zip`; a directory set goes to
  `<root>/<DAT name>/<canonical game name>/<DAT entry basename>`. The DAT
  `<name>` (or the DAT filename stem when absent) is sanitized with the same
  `safe_filename()` used by `--rename`. Disc units and CHD files are excluded.
  A destination with different content is a reported conflict and is never
  overwritten; an identical destination is `already_organized` and is a no-op.
- **Fix safety.** Dedup actions are planned first. `--fix` is required to apply
  them. A destination is re-hashed before a source is removed; hardlinks are
  used only on the same filesystem, with automatic copy fallback. A failed
  verification is reported for that entry and leaves the source untouched.

## DAT support

- **Logiqx XML:** `<datafile>` / `<header>` / `<game>` or `<machine>` /
  `<rom>` and `<disk>`, with `size`, `crc`, `md5`, and `sha1` attributes.
  Entities, numeric character references, CDATA, comments and DOCTYPEs are
  handled.
- **ClrMamePro text:** `clrmamepro (...)`, `game (...)`, nested `rom (...)`
  and `disk (...)` blocks, quoted or bare values, and `#` comments.

## Testing

The suite covers:

- XML edge cases: entities, numeric references, self-closing tags, comments,
  CDATA, DOCTYPE, single-quoted attributes, unterminated markup.
- CRC32/MD5/SHA1 known vectors, incremental vs one-shot hashing, file hashing.
- ZIP central-directory reading, streamed entry hashing, invalid archives.
- Both DAT parsers, format detection, checksum normalisation.
- End-to-end audits of the fixture DAT against the fixture ROM folder,
  including Correct/Misnamed/Bad/Missing classification, MD5/SHA1 mode,
  directory-based sets, rename/fix, non-recursive scanning, and the C ABI.
- Header detection for all supported console formats, payload hashing, content
  grouping, CRC-collision splitting, incomplete tuples, alternate-header
  matching for loose files and ZIP entries, and fixable-game reporting.
- Multi-DAT routing: disjoint checksums, `.dat`/`.xml` loading, hint-resolved
  duplicate checksums, ambiguous duplicate checksums without a hint, unmatched
  files, per-DAT organize placement, multi-DAT JSON shape, and the mutually
  exclusive `--dat`/`--dat-dir` CLI error.
- Organizer path planning, sanitizer reuse, multi-file directory sets, dry-run
  vs. real copy, move success, different/identical destination conflicts, and
  a forced-corruption move rollback that leaves the source untouched.
- End-to-end dedup planning and application across parent/clone sets, with
  hardlink replacement, redundant-file deletion, re-hashing of survivors, and
  failure tests proving that unverified moves/deletes leave sources untouched.
- `WholeFileUnit`/`ContentUnit` delegation, the `BlockedUnit` data model, and
  the disc/cartridge classifier, including disc-container detection in the CLI
  JSON report.
- Canonical ZIP layout fields and comment, zero-length entries, deterministic
  output, repack round trips, bad-ZIP repair, and rollback after a forced
  source/content mismatch.
- Synthetic GameCube boot header and FST parsing, deterministic block
  splitting, duplicate-block summaries, and JSON reporting alongside the
  existing disc-detection fields.
- Synthetic CHD v4/v5 headers, wrong-magic and truncated-input rejection,
  unsupported-version reporting, ClrMamePro `disk` parsing, and end-to-end
  `discs.chd[]` matching against a DAT `<disk>` SHA1.
- Platform-signature sniffing for both Saturn variants, both Sega CD variants,
  PC-Engine CD, Neo Geo CD, generic files with no hint, and regression checks
  that GameCube/CHD classification and reports are unchanged.
- Optional GUI screenshot smoke test when Qt6 is present; the same CTest suite
  drops back to the CLI/core tests when Qt6 is unavailable.

## Roadmap

Not in 0.7.0, deliberately:

- Full GUI feature wiring. The `feat/gui-mockup` branch ships a visual review
  pass only; it does not wire every CLI flag or implement dedup/repack actions
  from the GUI.
- Disc writing, block extraction/storage, or disc-image rebuilding. GameCube
  metadata and CHD header reporting are read-only; Wii and other disc formats
  are not implemented.
- CHD decompression, hunk/track extraction, or chdman/nintool invocation.
- Feeding disc blocks into dedup, fix or repack actions.
- Frontend-specific organizer templates (Batocera/RetroDECK/ES-DE layouts).
  The current organizer intentionally implements one simple DAT-driven layout.
- Multi-DAT dedup/repack. `--dedup` and `--repack` are rejected with
  `--dat-dir` until the routing layer has a per-DAT content-group story.
- Hint-only routing. A platform hint can break a checksum tie, but it cannot
  create a match when no DAT checksum matches the file.
- FUSE/VFS mounting or on-the-fly disc views.
- Exact TorrentZip byte-identical output. DaTer writes a canonical layout but
  does not claim reference-zlib deflate identity.
- DAT downloading and auto-update.
- 7z/RAR support (ZIP only for now).

## License

GPL-3.0-only. See [LICENSE](LICENSE). Vendored third-party code keeps its own
license in `third_party/*/`.
