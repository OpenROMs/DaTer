# Phase 7: Multi-DAT loading and platform-hint-assisted routing

`--dat-dir <dir>` loads every `.dat` and `.xml` DAT in a folder and audits one
mixed ROM folder against all of them. `--dat` and `--dat-dir` are mutually
exclusive.

## Pipeline

1. `dat_parser` parses every DAT. Both Logiqx XML and ClrMamePro text use the
   existing parser; the router adds no DAT grammar.
2. `scan_units()` scans and hashes the ROM folder once.
3. `audit_scanned()` runs the existing per-DAT index, matcher and report
   builder against that shared scan. No folder is rescanned per DAT.
4. The router collects, for each physical unit, the DATs whose
   `Correct`/`Misnamed` games matched it by checksum.
5. `--organize` plans each DAT through the existing organizer, filtered to the
   units routed to that DAT.

## Routing decisions

| Candidates | Hint | Result |
|------------|------|--------|
| Exactly one DAT | not needed | Routed to that DAT |
| Several DATs | resolves to one DAT | Routed to that DAT |
| Several DATs | absent or still several | `ambiguous`, all candidates listed |
| No DAT | any | `unmatched` |

The hint is matched against the DAT name, description and path. Supported
hints are Saturn, Sega CD, PC-Engine CD and Neo Geo CD. A hint never creates a
match when no DAT checksum matched the unit.

An ambiguous unit is not renamed and not organized. It remains in the source
folder and appears in `routing.ambiguous[]`.

## JSON

`--dat-dir` adds:

- `routing.dats[]`: per-DAT `matched`, `misnamed`, `bad`, `missing` and
  `routed` counts.
- `routing.routed`: total routed units.
- `routing.hint_resolved[]`: units resolved by a platform hint.
- `routing.ambiguous[]`: `path`, candidate DAT names and optional hint.
- `routing.unmatched[]`: paths with no checksum candidate.
- `dats[]`: one existing per-DAT report per loaded DAT, including its own
  `games` and `organize` sections.

Single-`--dat` output and JSON shape are unchanged; these fields only appear
with `--dat-dir`.

## Current limits

- `--dedup` and `--repack` are rejected with `--dat-dir` until content groups
  have a per-DAT routing story.
- Hint-only routing is intentionally not implemented.
- A checksum match against several DATs with a hint that matches several of
  them remains ambiguous.
