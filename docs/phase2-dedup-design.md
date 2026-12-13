# Phase 2 design note: content-addressable dedup

Status: implemented in 0.2.0 (content groups, alternate headers, fix planner).

## Scope and clean-room statement

Phase 2 adds a dedup engine that groups physically identical ROM content across
a collection and uses those groups to plan copies, moves, renames and storage
reclamation. A later phase may add canonical (TorrentZip-style) ZIP output.

The design was informed by reading RomVault's `FileGroup`/`rvFile` model and
its TorrentZip implementation for algorithmic understanding only. No C# code,
identifiers, comments, string literals or file structure will be copied,
translated or vendored. The C++ implementation will use DaTer's own types and
naming, and the tests will be written from observable behaviour and the public
TorrentZip rules, not from the reference source.

## What the reference design does, conceptually

### 1. Content groups

A content group is an equality class of files that have the same content. The
class is described by a tuple of `(size, crc32, md5, sha1)`. A group holds:

- the best-known tuple for the class,
- every physical file that belongs to it,
- every DAT entry that expects that content.

Files are bucketed by CRC first (cheap, always available), then split when a
stronger hash disagrees. This matters because CRC32 is not collision-free: two
files with the same CRC but different SHA1 must not be merged. The full tuple
is the discriminator; CRC is only the bucket.

The reference model also allows a group to be incomplete. When a file is added
to a group, missing tuple fields are filled from the new file; non-null fields
must agree. That "null matches anything, but two non-null values must match"
rule is what lets a DAT entry that only has SHA1 join a group discovered from
a file that only has CRC + size.

### 2. Alternate header hashes

Several console formats put a fixed-size header in front of the payload (NES,
FDS, Lynx, SNES, A7800, PC Engine, PSID, SPC). DATs for those sets usually hash
the payload, while files on disk often include the header. The reference model
therefore stores a second tuple, `Alt(size, crc, md5, sha1)`, computed over the
payload after the detected header, plus a `HeaderFileType`.

Matching tries the normal tuple first. If that fails and the file has a header,
it tries the DAT tuple against the file's alternate tuple (and the reverse).
This is the "Alt-header matching" behaviour.

### 3. How groups drive fixes

Once every found file and every missing DAT entry belongs to a group, a fix
planner can answer questions that a per-set audit cannot:

- One physical file satisfies several DAT entries: copy or hardlink it.
- A file exists under the wrong name: rename it.
- A file exists in another set: move or copy it.
- Several files are byte-identical: keep one and reclaim the rest.
- A group has no DAT entry: unknown content, candidate for the to-sort area.

The group is the unit of identity; the set is only a layout decision.

### 4. TorrentZip canonical layout

TorrentZip is an output convention that makes a ZIP archive deterministic and
byte-identical across tools, so archives can be shared and deduplicated at the
archive level. The rules observed in the reference implementation:

- Only regular files, plus directory entries for genuinely empty directories.
- Paths use `/`; `\` is invalid.
- Entries are ordered by a case-insensitive A-Z comparison, with a
  case-sensitive tie-break for names that fold to the same lowercase form.
- No extra fields, no data descriptors, and local/central headers agree.
- A fixed DOS timestamp of 1996-12-24 23:32:00 (`0x2198BC00`).
- Deflate (method 8) at maximum compression; zero-length entries use the
  canonical two-byte empty deflate block (`03 00`).
- The archive comment is `TORRENTZIPPED-` followed by the uppercase 8-digit
  CRC32 of the central-directory bytes.

## Mapping onto DaTer

### Data model additions

`dat_parser` stays the source of truth for expected content. Add to `Rom`:

- `std::string merge;` for merged-set aliases (Logiqx `merge=`).
- `bool nodump;` so no-dump entries are excluded from matching.
- Optional header metadata if a DAT carries it (most do not).

Add a `HeaderFileType` enum and a `ContentKey`/`ContentGroup` model to a new
`src/dedup.{h,cpp}` (or an `auditor` submodule):

```cpp
struct EntryRef { std::uint32_t unit; std::uint32_t entry; };
struct RomRef   { std::uint32_t game; std::uint32_t rom; };

struct ContentKey {
  std::uint64_t size = 0;
  bool has_size = false;
  std::string crc;   // 8 hex, may be empty
  std::string md5;   // 32 hex, may be empty
  std::string sha1;  // 40 hex, may be empty
};

struct ContentGroup {
  ContentKey key;
  std::vector<EntryRef> entries;  // physical occurrences
  std::vector<RomRef> roms;       // DAT expectations
  bool has_alt = false;           // key describes a headerless payload
};
```

`Entry` already carries `name/size/crc/md5/sha1`; extend it with
`header_type`, `header_len` and `alt_crc/alt_md5/alt_sha1` when a header is
detected. `Unit` remains the layout container (ZIP, loose file, or directory
group), but dedup operates at entry granularity.

### Grouping algorithm

1. Build a primary index `(crc, size) -> group ids`. CRC and size are always
   available for ZIP entries from the central directory; loose files get CRC
   from the existing hasher.
2. For each entry, collect candidate groups with the same `(crc, size)`.
3. Merge into the first compatible group: every non-empty field in the group
   key must equal the entry's corresponding field. If the entry has SHA1/MD5,
   they split CRC collisions instead of merging them.
4. If no candidate is compatible, create a new group. Fill missing fields from
   the entry, exactly like the reference "merge missing" rule.
5. Merge DAT entries afterwards, trying CRC + size first, then SHA1, then MD5,
   then the alternate tuple. A DAT entry with only SHA1 still finds a group
   through the SHA1 index.
6. Treat zero-byte files as a special group (`size == 0`, CRC `00000000`) and
   skip `nodump` entries.

The index must not use "null matches anything" as `unordered_map` equality:
that relation is not transitive. Use concrete keys for the map and an explicit
compatibility check when merging candidates.

### Alternate header scanning

Add a small magic table to the scanner (not to `dat_parser`):

| Type | Header length | Magic |
|------|---------------|-------|
| NES | 16 | `NES\x1A` |
| FDS | 16 | `FDS\x1A` |
| Lynx | 64 | `LYNX` |
| SNES | 512 | `\xAA\xBB\x04` at offset 22 (and `SUPERUFO`) |
| A7800 | 128 | `ATARI7800` at offset 1, or the ACTUAL CART DATA marker |
| PCE | 512 | `\x40\x00...\xAA\xBB\x02` |
| PSID | 118/124 | `PSID` |
| SPC | 256 | `SNES-SPC` |

When a header is detected and the file is larger than the header, compute the
alternate hashes over `data[header_len..]`. Only do this when the normal match
fails or when `--dedup`/`--deep` asks for it, so the common path stays cheap.

Matching order for a DAT ROM:

1. DAT tuple vs. file normal tuple.
2. DAT tuple vs. file alternate tuple (DAT stores payload hashes).
3. DAT alternate tuple vs. file normal tuple (DAT stores full-file hashes).

### Auditor pipeline

Phase 2a (read-only, low risk):

1. Keep the current per-set audit exactly as it is.
2. After hashing, build content groups from all entries.
3. Attach DAT ROMs to groups and compute:
   - duplicate entry count and bytes,
   - groups with more than one physical copy,
   - groups with no DAT owner (unknown content),
   - games whose ROMs exist in a group but not in the expected unit
     (`fixable`).
4. Emit these as extra JSON fields and a short text section. Do not change the
   four existing statuses.

Phase 2b (fix planner):

1. For each game ROM, choose a source entry from its group.
2. If the source is already at the target path, no action.
3. Otherwise emit `copy`, `hardlink`, `move` or `rename` with source, target
   and bytes. Reuse one source for several targets where possible.
4. Keep `--rename`/`--fix` semantics: dry-run by default, never overwrite an
   existing target, and apply operations only with `--fix`.

`GameResult` gains a `fixable` flag and a `std::vector<FixAction>`. The JSON
report gains `groups`, `duplicates`, `reclaimable_bytes` and per-game `plan`.
Keeping `SetStatus` unchanged avoids breaking 0.1.0 consumers; `fixable` is an
additive field.

### ZIP module changes

For dedup itself, `zip_list_meta` and `zip_hash_entries` are enough; only the
entry hashes are needed. For TorrentZip-style output, extend `ZipEntryMeta`
with `method`, `dos_time`, `extra_len` and the archive comment, and add:

- `zip_is_canonical(path)` — verify the layout rules without rewriting.
- `zip_write_canonical(...)` — later phase; build a deterministic archive.

The existing miniz dependency can write ZIPs, but see the caveat below.

## TorrentZip caveat: byte-identical deflate

The canonical *layout* (order, timestamp, no extras, comment) is straightforward
to implement with miniz. Byte-identical output is harder: TorrentZip identity
depends on the exact deflate stream, and miniz's deflate is not guaranteed to
match zlib 1.2.x at level 9. Two honest options:

1. Vendor a small zlib-compatible deflate (zlib license, still no runtime
   dependency) and match the canonical stream exactly.
2. Ship "TorrentZip-style canonical layout" first and state clearly that the
   bytes are deterministic for DaTer but not guaranteed identical to other
   TorrentZip tools.

Option 2 is enough for DaTer's own entry-level dedup. Archive-level sharing
needs option 1. Do not claim byte-identical output until the deflate stream is
verified against reference archives.

## Phased delivery

| Phase | Deliverable | Risk |
|-------|-------------|------|
| 2a | Content groups, alt hashes, duplicate/reclaimable report, `fixable` flag | Low; read-only |
| 2b | Fix planner (copy/hardlink/move/rename) with dry-run and `--fix` | Medium; filesystem writes |
| 3 | Canonical ZIP verification, then canonical ZIP writing | Medium/high; deflate compatibility |

## Test strategy

- Known duplicate fixtures: two names with identical content, one ZIP entry
  and one loose file with the same content, CRC collision simulation with
  different SHA1.
- Incomplete tuples: DAT with SHA1 only, file with CRC + size only, and the
  reverse; assert one group.
- Alt headers: synthetic NES/FDS/SNES/Lynx payloads with and without headers;
  assert normal and alternate matches.
- Nodump and zero-byte handling.
- Fix planner: copy vs. hardlink vs. move, no-overwrite, dry-run, one source
  feeding several targets.
- Canonical ZIP: order, separators, timestamp, comment, empty-directory rules,
  and a round-trip read with the existing ZIP reader.

## Open questions

- Should `fixable` become a fifth `SetStatus`, or stay an additive boolean?
  Recommendation: additive boolean for 0.2, revisit in 1.0.
- Do we want hardlinks by default, or copy? Recommendation: copy by default,
  `--hardlink` opt-in, because hardlinks surprise users and do not survive
  some backup tools.
- Do we need merged-set (`merge=`) semantics in 2a, or only in 2b? Recommendation:
  parse the attribute in 2a, use it in 2b.
- TorrentZip byte identity: accept layout-only first, or block on a zlib-level
  deflate? Recommendation: layout-only in Phase 3a, exact bytes in 3b if users
  ask for it.
