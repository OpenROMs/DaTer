# Phase 3 — Disc content foundation

Status: foundation only. No disc parser, block splitter or storage layer is
implemented in this phase.

## Why discs need a different unit

Cartridge sets are naturally whole-file sets. A NES ROM, a SNES ROM or a ZIP
entry is small enough to hash as one blob, and two copies are either identical
or not. That is the model DaTer has used since 0.1: one `Entry` per file or ZIP
entry, one content tuple per entry.

Disc images are different. A single image can be hundreds of megabytes or
several gigabytes, and two images that share most of their data may differ in
a few sectors, a header, padding, or an interleaved metadata stream. Hashing
the whole image only answers "identical or not". It cannot tell us that two
images share 95% of their blocks, and it cannot reclaim the shared blocks
without rewriting the images.

NKDS solves this by thinking of an image as a sequence of **areas** made of
fixed-size, content-addressed blocks, with a configurable **stride** that
describes how payload and per-block metadata are laid out. The useful idea is
conceptual, not a specific implementation to copy: dedup granularity should
match the format's natural unit, and the reader should understand where the
payload actually lives inside a sector or record.

DaTer needs the same separation eventually:

- cartridge content: one whole-file unit;
- disc content: many block units, grouped independently;
- the audit and dedup engines should not care which kind they are looking at.

Phase 3 introduces that boundary without changing any cartridge behavior.

## The `ContentUnit` boundary

`src/content_unit.h` defines a small copyable union with two concrete kinds:

| Kind | Purpose | Status |
|------|---------|--------|
| `WholeFileUnit` | Thin wrapper around the existing `Unit` (loose file, directory-set member, or ZIP entry). | Working; all current behavior delegates here. |
| `BlockedUnit` | Data model for a future fixed-size block unit. | Stub only; no scanner or reader. |

`ContentUnit` exposes the common surface the auditor and dedup engine need:
`kind()`, `path()`, `relative()`, `set_name()`, `error()`, `is_zip()`,
`is_dir_group()` and `entries()`. For a `BlockedUnit`, `entries()` is empty and
the block data lives in its own fields. `as_whole_file()` and `as_blocked()`
give typed access when a caller needs the concrete representation.

`AuditReport::units` is now `std::vector<ContentUnit>`. The scanner still
creates `Unit` objects internally, because that is the whole-file scanner, and
converts them to `WholeFileUnit` when the report is assembled. The matching and
dedup code consumes `ContentUnit` accessors rather than raw file paths, so a
later block scanner can add `BlockedUnit` values without changing the public
matching logic.

This is a C++ library API change (`std::vector<Unit>` became
`std::vector<ContentUnit>`), but it is behavior-neutral. The C ABI in
`include/dater.h` is unchanged.

## `BlockedUnit` data model

`BlockedUnit` carries:

- `path`, `relative`, `set_name`, `error` — the same identity fields as a
  whole-file unit;
- `block_size` — configurable split size;
- `stride` — distance between block payload starts; `0` means tightly packed;
- `payload_offset` — bytes to skip before the first payload block;
- `total_size` — logical content size;
- `blocks` — `ContentBlock { offset, size, crc, sha1 }` entries.

### Hash choice: CRC32 + size + SHA1

Blocks reuse the existing `(size, crc32, sha1)` tuple instead of introducing
XXHash64. The tradeoff:

- **Reuse wins now.** CRC32 and SHA1 are already implemented, tested and used
  by the whole-file dedup index. No new third-party dependency or hash
  implementation is needed in a foundation-only phase.
- **CRC32 is fast and is already the bucket key.** SHA1 is the stronger
  discriminator when two blocks share a CRC but differ in content.
- **XXHash64 is a future optimization.** It would be faster for very large
  block indexes, but it adds another hash implementation and a second tuple
  format. That can be added later behind the same `ContentBlock` model without
  changing the grouping API.

## How block groups will plug into `dedup.cpp`

Today `build_groups` walks each `ContentUnit::entries()` and creates one
`EntryRef` per whole-file entry. A future block scanner can populate
`BlockedUnit::blocks` and a block-level grouping pass can reuse the same
pattern:

1. bucket blocks by `(size, crc32)`;
2. split a bucket when SHA1 disagrees;
3. merge missing tuple fields from later members;
4. record `(unit index, block index)` references instead of `(unit, entry)`;
5. report duplicate blocks, reclaimable bytes and repack-required bytes.

The grouping rules do not depend on file paths, ZIP membership or set names.
They only need a content tuple and a stable reference. That is why the
`ContentUnit` boundary is worth introducing before any disc reader exists.

### Stride and sector-padding awareness

Some disc formats interleave payload with per-sector hashes, padding or
metadata. A future `BlockedUnit` reader must know:

- where a block's payload starts (`payload_offset`);
- how far apart payloads are (`stride`);
- how large the payload is (`block_size`);
- whether the final block is short.

Without that, a block hash would include metadata that differs between two
otherwise identical images. The fields are present in the model now so the
future reader does not need another model change. No interleaving logic is
implemented in Phase 3.

## Format detection

`src/format_class.h` classifies a path as `Cartridge` or `Disc`:

- Disc extensions: `.iso`, `.rvz`, `.wbfs`, `.cso`, `.gcz`, `.nkit`,
  `.nkit.iso`, `.nkit.gcz`.
- Optional header signatures for callers that already have a buffer: `RVZ`,
  `WBFS`, `CISO`, and the ISO9660 `CD001` descriptor at sector 16.
- Everything else defaults to `Cartridge`.

The CLI uses the extension classifier, so scanning stays IO-free. A detected
disc file is not hashed or matched yet. It is recorded in
`AuditReport::disc_paths`, printed by the text report, exposed in JSON as
`discs { detected, supported, paths }`, and announced on stderr as "detected
but not yet supported". This is deliberate: a disc must never be silently
treated as a cartridge and reported as Bad or Missing.

## Out of scope for Phase 3

- Parsing ISO, RVZ, WBFS, CSO, GCZ or NKit internals.
- Splitting images into blocks or storing block maps.
- Rebuilding or repacking disc images.
- FUSE/VFS mounting or on-the-fly image views.
- Any new third-party dependency.
- Any change to cartridge/ZIP audit, dedup or fix behavior.

The next phase can add a block reader behind `BlockedUnit` and a block-level
grouping pass in `dedup.cpp` without changing the `ContentUnit` boundary or the
existing cartridge path.
