# AGENTS.md

Guidance for AI coding agents (OpenHands, Claude, Jules, Codex, …) working in
the DaTer repository. Read this before changing code or cutting a release.

DaTer is a cross-platform ROM auditor: it reads DAT files, scans a ROM folder
(including ZIP archives), and classifies every set as correct, misnamed, bad or
missing. It is a C++17 library plus CLI, licensed GPL-3.0-only.

---

## 1. Repository architecture

| Path | What it is |
|------|------------|
| `include/dater.h` | Public C ABI. Keep it C-compatible and stable; a future GUI/FFI binds here. |
| `src/xml.{h,cpp}` | Streaming XML scanner (`on_start`/`on_end`/`on_text`) with entity decoding, CDATA, comments, DOCTYPE and processing instructions. |
| `src/hash.{h,cpp}` | Hand-rolled streaming CRC32, MD5 and SHA1. **No external crypto libraries.** |
| `src/zip.{h,cpp}` | ZIP central-directory metadata (`ZipEntryMeta`) and streamed entry hashing, backed by vendored miniz. |
| `src/dat_parser.{h,cpp}` | Shared `Dat`/`Game`/`Rom` model, Logiqx XML parser, ClrMamePro tokenizer/parser, format sniffing and checksum normalisation. |
| `src/auditor.{h,cpp}` | Folder scanning, checksum index, thread pool, classification, rename planner, text/JSON renderers. |
| `src/c_api.cpp` | C ABI implementation (`dater_version`, `dater_audit_json`, …). |
| `src/cli.cpp` | `dater` command-line front end. |
| `third_party/miniz/` | Vendored miniz (zlib license). |
| `third_party/nlohmann/` | Vendored nlohmann/json single header (MIT). |
| `tests/` | Catch2 v2.13.10 tests and fixture DATs/ROMs. |
| `.github/workflows/quality.yml` | Build + test on Linux, Windows and macOS. |

Conventions:

- C++17, no exceptions-as-control-flow, no external runtime dependencies
  beyond vendored miniz and nlohmann/json. Do not add OpenSSL, Botan, pugixml,
  libzip, or a package manager dependency.
- Keep the core headless. The CLI is the only front end today; a GUI/FFI can
  sit on top of `include/dater.h`.
- Warnings are part of the gate: `-Wall -Wextra -Wpedantic` (MSVC `/W4
  /permissive-`). CI configures with `-DDATER_WERROR=ON`.
- Public C symbols use the `dater_` prefix and `DATER_API`.

---

## 2. Local verification / quality gate

Run these before committing. CI runs the same steps.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DDATER_WERROR=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

Acceptance smoke test:

```bash
./build/dater --dat tests/fixtures/sample.dat --folder tests/fixtures/roms --json
```

The first configure fetches the Catch2 v2.13.10 single header via
`FetchContent`, so it needs network access. Everything else builds offline.

---

## 3. Domain & regression guardrails

### Streaming, not DOM

- `xml::scan_file` must keep a bounded sliding window. Never replace it with a
  full-document parser: MAME-sized DATs are the design target.
- `dat_parser` must retain only the current game and header fields, not all
  text nodes.

### ZIP handling

- `zip_list_meta` reads metadata from the central directory; do not extract
  entries just to list them.
- `zip_hash_entries` streams decompression through the hash objects. Do not
  buffer whole entries in memory.
- Treat archive paths as untrusted. Rename targets are reduced to a single
  filename; existing targets are never overwritten. Future extraction code
  must stay Zip-Slip safe.

### Hashing

- CRC32/MD5/SHA1 are hand-written and must match the known vectors in
  `tests/test_hash.cpp`. Keep incremental and one-shot results identical.
- CRC values from DATs are normalised to lowercase 8-hex strings; MD5/SHA1 to
  32/40 lowercase hex characters. Invalid checksums are dropped, not guessed.

### Matching and statuses

- `correct`: all ROMs matched and the set name matches the DAT name.
- `misnamed`: all ROMs matched, name differs.
- `bad`: a same-named unit exists but a checksum differs.
- `missing`: neither checksums nor name matched.
- Size is checked when the DAT provides it. Name matching is case-insensitive.
- A ZIP is one set; a top-level loose file is one set; loose files in a
  subdirectory form one directory-based set. Keep this behaviour covered by
  tests.

### Threading

- Work is distributed through the small `ThreadPool` in `auditor.cpp`, sized to
  `hardware_concurrency()` unless `--threads` is given.
- Tasks write to distinct pre-sized slots. Do not introduce shared mutable
  state without synchronisation; `unknown` tracking uses `std::atomic<bool>`.
- Results must remain deterministic and ordered like the DAT, regardless of
  thread count.

---

## 4. Release & version bump checklist

Every release (`X.Y.Z`) must keep these in sync:

| File | Value / action |
|------|----------------|
| `CMakeLists.txt` | `project(dater VERSION X.Y.Z …)` |
| `include/dater.h` | `#define DATER_VERSION "X.Y.Z"` |
| `README.md` | version line and any changed CLI/JSON documentation |
| `CHANGELOG.md` | new `## [vX.Y.Z] - YYYY-MM-DD` section (Keep a Changelog) |
| Git tag | annotated `vX.Y.Z` on the release commit |

Notes:

- The CLI prints `DATER_VERSION`; no separate `VERSION` file exists yet.
- Update the fixture DATs only if the audit semantics or fixture ROMs change;
  `tests/test_auditor.cpp` and the CTest regexes assert the exact counts.

---

## 5. Agent safety rules

- **Do not merge PRs, close issues, push to `main`, move/delete tags, or run
  release automation without explicit maintainer approval.**
- Do not force-push to `main`. Do not rewrite published history.
- Keep `CHANGELOG.md` current for user-facing changes.
- Do not commit `build/`, `.openhands/`, `.agent_tmp/`, or local cache folders.
- Do not add dependencies without justification; prefer the existing stack.
- Security: never embed secrets; never pipe remote scripts to a shell; keep
  archive handling Zip-Slip safe.
- When in doubt, open a draft PR with a clear description instead of pushing
  directly.

---

## Quick reference

| Task | Command |
|------|---------|
| Configure + build | `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --parallel` |
| Tests | `ctest --test-dir build --output-on-failure` |
| Audit fixtures | `./build/dater --dat tests/fixtures/sample.dat --folder tests/fixtures/roms` |
| JSON audit | `./build/dater --dat tests/fixtures/sample.dat --folder tests/fixtures/roms --json` |
| Rename preview | `./build/dater --dat <dat> --folder <dir> --rename` |
| Apply renames | `./build/dater --dat <dat> --folder <dir> --fix` |
