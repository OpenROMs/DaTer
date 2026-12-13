# Phase 5: read-only CHD header support

Status: implemented in 0.5.0.

DaTer reads the CHD header directly. It does not use chdman, does not
decompress hunks, and does not extract tracks. This is the same read-only
contract as the Phase 4 GameCube reader.

## Header layout used

Both v4 and v5 begin with the ASCII magic `MComprHD`. The reader probes at
most 124 bytes.

| Field | v4 offset | v5 offset |
|-------|-----------|-----------|
| magic | 0 | 0 |
| header length (BE32) | 8 | 8 |
| version (BE32) | 12 | 12 |
| embedded SHA1 (20 bytes) | 48 | 84 |

The v4 SHA1 is available once 68 bytes have been read; the v5 SHA1 needs 104
bytes. DaTer uses the combined SHA1 stored in the header, matching the field
that MAME DATs expose on `<disk>` entries.

## Results

`read_chd_header()` returns one of:

- `ok`
- `not_chd` — wrong magic
- `truncated` — fewer than 16 bytes, or not enough bytes for the declared
  version's SHA1
- `unsupported_version` — magic is valid, but the version is not v4 or v5
- `io_error` — the file cannot be opened

Every non-`ok` result carries a message. The audit report emits the same
per-file status rather than an empty string.

## Audit behaviour

- `.chd` is classified as a disc container by extension, and `MComprHD` is
  also recognised by the header sniff.
- DAT `<disk>` entries are parsed into `Game::disks` for both Logiqx XML and
  ClrMamePro text.
- A CHD file is matched by its header SHA1. Statuses in `discs.chd[]` are
  `matched`, `misnamed`, `mismatched`, `unmatched`, `unsupported_version`,
  `not_chd`, `truncated` or `io_error`.
- A disk-only game is omitted from the cartridge stats table; it appears in
  the CHD report instead.
- CHD files never enter content groups, dedup, fix, repack or rename paths.

## Out of scope

- CHD decompression, hunk and track extraction.
- chdman/nintool invocation.
- CHD writing or rebuilding.
- v1-v3 headers and future CHD versions beyond a clear unsupported-version
  report.

## Fixtures

`tests/fixtures/chd/sample.chd` is a synthetic 124-byte v5 header with a known
SHA1. It contains no copyrighted disc data. `tests/test_chd.cpp` also builds
v4, bad-magic, truncated and unsupported-version headers at runtime.
