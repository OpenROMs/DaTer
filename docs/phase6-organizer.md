# Phase 6 Track B: DAT-driven organize/sort

`--organize <root>` turns verified audit matches into a physical layout. It is
a plan-first feature: without `--fix` it only reports what would happen.

## Layout rule

Only `Correct` and `Misnamed` cartridge sets are considered. Disc units and CHD
files are excluded, matching the read-only disc policy.

| Set shape | Destination |
|-----------|-------------|
| Single loose file | `<root>/<DAT name>/<canonical game name><source extension>` |
| ZIP set | `<root>/<DAT name>/<canonical game name>.zip` |
| Directory set | `<root>/<DAT name>/<canonical game name>/<DAT entry basename>` |

`<DAT name>` is the Logiqx/ClrMamePro header name, or the DAT filename stem when
the header has no name. It is sanitized with the same `safe_filename()` used by
`--rename`. A missing or empty name falls back to `DAT`.

## Safety model

- `--organize` is dry-run by default. `--fix` is required to copy, hardlink or
  move anything.
- `--hardlink` prefers hardlinks on the same filesystem and falls back to a
  copy. `--move` stages the source, verifies the destination, and only then
  removes the source.
- The destination is hashed before any source is removed. A mismatch removes
  the partial output and leaves the source untouched.
- A destination with different content is a `conflict`: it is reported and
  skipped, never overwritten.
- A destination with identical content is `already_organized`: a no-op.
- Per-entry errors do not abort the rest of the run.

## JSON

```json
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
}
```

Statuses: `planned`, `already_organized`, `conflict`, `missing_source`,
`applied`, `failed`.

Frontend-specific templates (Batocera/RetroDECK/ES-DE) are explicitly out of
scope for this phase.
