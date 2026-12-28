# Target Sheet: `tjdevries/tree-sitter-lua`

## 1. Repository & upstream policy

- **Upstream:** `https://github.com/tjdevries/tree-sitter-lua` (default branch: `master`, head at audit: `4932594a24f04e4ccf046919bc354272841b0077`)
- **Fork:** `https://github.com/offlineartisan/tree-sitter-lua`
- **License audit:**
  - `Cargo.toml`: `license = "MIT"`, `pyproject.toml`: `license.text = "MIT"`, `package.json`: `"license": "ISC"`, `tree-sitter.json`: `"license": "ISC"`. No root `LICENSE` file.
  - Per-file headers in `src/scanner.c`, `src/tree_sitter/parser.h`, `src/tree_sitter/alloc.h`, `lua/tests/`: zero copyleft headers (no GPL/LGPL/AGPL/MPL). All declared licenses (MIT and ISC) are permissive.
  - Effective license: **Permissive (MIT/ISC)** — standard `rattlecage` workflow applies; `rattle-opt` may be pushed publicly to fork.
- **Policy & tooling:**
  - No `CONTRIBUTING.md`, no AI-policy restriction, no PR template.
  - `.github/workflows/ci.yml` runs `tree-sitter test` and `PlenaryBustedDirectory lua/tests/`.
  - `.stylua.toml` configures Lua formatting (2-space indent, 120 col width).
  - `src/scanner.c` uses C99/C11 with 2-space indentation.
- **Work in flight (open PRs):**
  - `#15` (`fix: multiline emmy`, old `src/scanner.cc`), `#19` (`Function body`), `#43` (`Makefile enhancements`), `#50` (dependabot), `#51` (`fix incorrect line numbers in start_point`, touches `grammar.js` / `parser.c` / `parser.h`), `#61` (`Add CMake support`).
  - **Conflict avoidance:** None of the open PRs modify `src/scanner.c`. Restrict our fix strictly to `src/scanner.c` and a new regression spec `lua/tests/scanner_state_spec.lua`.

## 2. Intended execution environments & build matrix

| Target / Preset | Hot-Path Backend | Compiler / Arch | Default FP Contraction | Stack Constraints | Verification Method |
|---|---|---|---|---|---|
| `tree-sitter test` (CLI 0.26.9) | `src/parser.c` + `src/scanner.c` | Host `cc` (GCC 16.2.1), x86-64 Linux | N/A (integer/byte) | Standard thread stack | **Native (run)** |
| `make dist` + Neovim `vim.treesitter` + Plenary | `cc -shared -Os -fPIC src/parser.c src/scanner.c` | GCC 16.2.1, Neovim 0.12.6, x86-64 Linux | N/A | Standard thread stack | **Native (run)** |
| Direct C scanner harness (`gcc -O3`, `clang -O3`) | `src/scanner.c` | GCC 16.2.1 / Clang 23.1.5, x86-64 Linux | N/A | Standard thread stack | **Native (run)** |
| ASan + UBSan (`clang -O1 -fsanitize=address,undefined`) | `src/scanner.c` | Clang 23.1.5, x86-64 Linux | N/A | Standard thread stack | **Native (run)** |
| ARM64 Linux (`zig cc -target aarch64-linux-musl -O3`) | `src/scanner.c` | Zig/Clang 0.17.1, aarch64 | Checked default & `-ffp-contract=off` (no FP) | Standard thread stack | **Emulated (`qemu-aarch64-static`, run)** |
| WebAssembly (`zig cc -target wasm32-wasi -O3`) | `src/scanner.c` | Zig/Clang 0.17.1, wasm32 | N/A | Small WASM stack (< 4 KB) | **Compiled only** |
| Apple Silicon macOS | `src/scanner.c` | Apple Clang, arm64 | N/A | Standard thread stack | **Not tested** (linked Mac unreachable) |

## 3. Configuration options

| Option | Default | Effect on output | Effect on speed or memory | Upstream tests that build it |
|---|---|---|---|---|
| `TREE_SITTER_REUSE_ALLOCATOR` | Undefined (`calloc`/`free`) | None | Uses Tree-sitter's `ts_calloc`/`ts_free` hooks when defined | `src/tree_sitter/alloc.h` |
| `make dist` (`-Os -fPIC`) | Shared library `./parser/lua.so` | None | Used by Neovim docgen & tests | `Makefile` |

## 4. Shipped-build impact truth table

- **Executed by all shipped builds:** `src/scanner.c` is the external scanner linked into every `tree-sitter-lua` parser (CLI, Neovim, C/Go/Node/Python/Swift bindings).
- **Defects addressed:**
  1. `tree_sitter_lua_external_scanner_create()` returned `NULL` and scanner state (`ending_char`, `level_count`) lived in file-scope mutable globals, causing cross-parser corruption and data races when multiple parsers coexist.
  2. `tree_sitter_lua_external_scanner_deserialize()` returned early on `length == 0` (and `length == 1`) without resetting `ending_char` and `level_count`, violating the Tree-sitter external scanner contract. After any parse ending in an unterminated string (`local x = "unterminated`), subsequent parses of `--[[ hello ]]` fail with `(program (ERROR))`.
  3. `scan_block_start()` set `level_count` without clearing `ending_char = 0`.

## 5. Numerical & cross-backend API contract

- **Regime A (Exact state-machine & byte contract, 0 drift):**
  - Per-instance `Scanner` struct (`char ending_char; uint8_t level_count;`) allocated via `ts_calloc(1, sizeof(Scanner))` and freed via `ts_free(payload)`.
  - `deserialize(payload, buf, len)` ALWAYS resets `{0, 0}` first, then loads `buf[0]` if `len >= 1` and `(uint8_t)buf[1]` if `len >= 2`.
  - `serialize(payload, buf)` writes `{ending_char, level_count}` and returns `2` (or `0` if `payload == NULL`).
  - All 99 existing `tree-sitter test` corpus cases remain unchanged; previously broken post-unterminated-string block-comment parses now parse cleanly as `(program (comment))`.

## 6. Stack frame budget

Baseline `cc -O3 -Isrc -fstack-usage -c src/scanner.c` frames:
- `tree_sitter_lua_external_scanner_scan`: `48 B`
- `scan_block_content`: `32 B`
- `create` / `destroy` / `serialize` / `deserialize`: `8 B` each
- Budget: keep all frames `<= 256 B` (well under 4 KB WASM/wrapper limit).

## 7. Role of Rattle on each target

- **x86-64 Linux (`rattle-opt` branch only):** Proved Rattle kernels (`#![total]`, `proved = True`, 0 axioms) verifying the scanner state codec & transition invariants:
  - `serialize_state` / `deserialize_state` exact round-trip across all `256 × 256` states,
  - unconditional reset to `(0, 0)` on `length == 0` and `level_count == 0` on `length == 1` regardless of prior state,
  - `open_block_state` unconditionally clearing `ending_char = 0`,
  - `block_end_matches` exact guard (`ending_char == 0 && level == level_count`).
- **All shipped targets:** Clean C99 fix in `src/scanner.c` with zero Rattle dependencies.
