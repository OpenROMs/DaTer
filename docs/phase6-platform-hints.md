# Phase 6 Track A: content-based platform hints

`src/disc/platform_sniff.cpp` reads at most the first 4096 bytes of a file and
looks for disc-family signatures. It never reads the whole file, never
decompresses, and never invokes an external tool.

## Signatures

| Hint | Test | Window |
|------|------|--------|
| `saturn` | `SEGA SEGASATURN` at `0x10` or `SEGA SATURN ` at `0x00` | exact offsets |
| `sega_cd` | `SEGADISCSYSTEM` at `0x10` or `SEGA_CD` at `0x00` | exact offsets |
| `pc_engine_cd` | `PC Engine CD-ROM SYSTEM` | first 2048 bytes |
| `neo_geo_cd` | `NEO-GEO CD` | first `0x800` bytes |

Precedence follows that table. A file that matches no signature produces no
hint, so existing extension/name classification is unchanged.

## Contract

- Hints are report-only today. They are exposed as
  `AuditReport::platform_hints` and JSON `platform_hints[]`:
  `{ "path": "saturn.bin", "platform": "saturn", "label": "Sega Saturn" }`.
- `format_class.h` remains the only Cartridge/Disc decision point.
- Matching, dedup, fix, repack, rename and organize do not consume hints.
- DaTer currently loads one DAT per run. Multi-DAT loading and using a hint to
  choose which DAT to try first is a follow-up; this phase intentionally does
  not add `--dat-dir`.
