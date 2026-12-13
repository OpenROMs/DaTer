# Phase 4: ZIP repacking and read-only GameCube support

Status: implemented in 0.4.0. The two tracks are independent and committed
separately so either can be reverted without the other.

## Track A — canonical ZIP repacking

### Writer contract

`zip_write_canonical()` writes a new archive from `ZipSource` records. A source
is either a loose file or an entry read from another ZIP, so a DAT set can be
assembled from entries scattered across the collection.

The layout follows the public TorrentZip rules:

- `/` path separators, no directory entries unless a genuinely empty directory
  is requested (the repack planner only writes files).
- Case-insensitive A-Z order with a case-sensitive tie-break.
- Fixed DOS timestamp `0x2198BC00` (1996-12-24 23:32:00).
- No extra fields and no data descriptors; local and central headers agree.
- Deflate level 9. A zero-length entry uses the canonical two-byte `03 00`
  empty deflate stream.
- The EOCD comment is `TORRENTZIPPED-` plus the uppercase 8-digit CRC32 of the
  central-directory bytes.

### Byte identity is not claimed

This is a **layout-only** implementation. Reference TorrentZip identity also
depends on the exact deflate stream, historically zlib 1.1.3 at level 9.
Miniz's deflate is not guaranteed to match it. Therefore:

- README and CLI help do not say "TorrentZip compatible".
- `zip_is_byte_identical_to_reference()` is a separate, clearly experimental
  helper that compares two concrete files. It does not make a general claim.
- A future exact-output test needs a real reference archive produced by a
  known zlib version before the project can claim byte identity.

### Fix-planner safety

`--repack` is opt-in and requires `--fix`. It implies `--dedup` because the
planner needs content groups.

For a bad ZIP or a missing set assembled from ZIP entries:

1. Build a source list from the DAT ROM names and content groups. Loose files
   are preferred; otherwise the source can be an entry from any ZIP, including
   the bad target ZIP when that entry's content is correct.
2. Write the replacement ZIP to a temporary path.
3. Re-read it with `zip_verify_sources()` and compare every entry's name, size,
   CRC32 and optional SHA1 against the DAT-derived expectations.
4. Only after verification, stage the existing target aside and install the
   temporary archive. If installation fails, restore the old target.
5. On any source or verification mismatch, delete the temporary archive and
   leave the target and every source untouched. Record a per-game error; never
   abort the rest of the run.

Other ZIPs are not removed or modified. The action repairs the target set; it
does not rewrite the pool of source archives.

## Track B — GameCube is read-only

### Parser

`src/disc/gamecube.{h,cpp}` reads a raw GameCube `.iso`:

- boot.bin: game code, maker code, disc number, version, title, DOL/FST
  offsets and the `0xC2339F3D` magic.
- FST: root entry, directory ranges, file names, absolute offsets and sizes.

The parser is metadata-only. It does not decrypt, extract, rebuild or write a
disc image.

### Block model

`populate_gamecube_blocks()` fills `BlockedUnit` with fixed-size blocks over the
image data region. The default block size is 32 KiB. Each block has
`{ offset, size, crc32, sha1 }`, using the existing hand-written hash code. No
new hash algorithm and no stride/interleaved-hash handling is needed for
GameCube.

`summarize_blocks()` reports:

- block count and total bytes,
- unique blocks and unique bytes,
- duplicate blocks,
- dedup potential in bytes.

### Audit/report path

A GameCube `.iso` is still a cartridge-style whole-file unit for matching:
the DAT's whole-image CRC32/SHA1/size is checked first. After matching, the
auditor parses the image and adds a read-only `AuditReport::gamecube` entry.

JSON shape (abridged):

```json
"discs": {
  "detected": 1,
  "supported": false,
  "paths": ["synthetic.gc.iso"],
  "gamecube": [{
    "path": "synthetic.gc.iso",
    "read_only": true,
    "game_code": "GTST",
    "magic": 3258163005,
    "files": [{"path": "readme.txt", "offset": 4096, "size": 32}],
    "blocks": {
      "block_size": 32768,
      "count": 4,
      "total_size": 131072,
      "unique_blocks": 2,
      "dedup_potential_bytes": 65536
    }
  }]
}
```

`discs.supported` stays `false` because no disc-level fix, repack or write
action exists. GameCube units are marked `is_disc()` and excluded from content
groups, dedup, fix, repack and rename actions. Other disc containers remain
unsupported.

## Fixtures

`tests/fixtures/gamecube/synthetic.gc.iso` and
`tests/fixtures/gamecube.dat` are hand-built synthetic data. They contain no
real copyrighted disc image or ROM content. The `.iso` is marked `-text` in
`.gitattributes` so Windows checkout preserves the exact bytes.
