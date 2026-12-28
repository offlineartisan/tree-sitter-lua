# Flow Ledger: `tjdevries/tree-sitter-lua`

## 1. Policy & License Gate

- **Effective license:** MIT / ISC (`Cargo.toml:9`, `pyproject.toml:18`, `package.json:14`, `tree-sitter.json:18`; zero copyleft headers in `src/scanner.c` or `src/tree_sitter/`). `rattle-opt` may be pushed publicly to `offlineartisan/tree-sitter-lua`.
- **AI policy:** None stated.
- **Issue-first rule:** None stated.
- **Base branch & template:** `master` (`4932594a24f04e4ccf046919bc354272841b0077`), no PR template.
- **Open PRs:** `#15`, `#19`, `#43`, `#50`, `#51`, `#61` — none touch `src/scanner.c`.

## 2. Reproducible Upstream RED Defect Evidence

On unmodified upstream `4932594a24f04e4ccf046919bc354272841b0077`:
- **Plenary regression suite (`lua/tests/scanner_state_spec.lua`, Neovim 0.12.6 with `./parser/lua.so`):** **0 passed, 5 failed** (`Exit: 1`):
  1. `parses a block comment cleanly in a new parser after an unterminated string` -> FAILED (`has_error() == true`, `(program (ERROR))`)
  2. `parses a block string cleanly after an unterminated single-quoted string` -> FAILED (`has_error() == true`)
  3. `parses a level-0 block comment cleanly after an unterminated level-2 block string` -> FAILED (`has_error() == true`)
  4. `recovers a block comment on the next line after an unterminated string` -> FAILED (`(ERROR)` instead of `(comment)`)
  5. `resets scanner state when the same parser reparses a buffer` -> FAILED (`has_error() == true`)
- **Direct C scanner reproducer:**
  - `STRING_START` on `"unterminated` sets global `ending_char = '"'`.
  - `deserialize(NULL, NULL, 0)` returns early without resetting; `serialize` still returns `[34 ('"'), 0]`.
  - Subsequent `BLOCK_COMMENT_CONTENT` on `--[[ hello ]]` returns `false` because `ending_char != 0`.

## 3. Proved Rattle Kernels (`rattle_opt/`)

- All crates `#![targets("x86_64-linux")]`, `#![total]`, `proved = True`, **0 axioms**, **0 `unproved`**:
  - `//base:tree_sitter_lua_base` (`tree_sitter_lua_base_test`: PASSED)
  - `//opt:tree_sitter_lua_opt` (`tree_sitter_lua_opt_test`: PASSED)
  - `//:tree_sitter_lua_bridge` + `//:libtree_sitter_lua_rattle.so`: BUILT
  - `dup_scan.py --min 2 --extra rattle_opt`: **0 duplicates of `dsp_core`**.
- **Properties proved (Regime A, exact state-machine equality):**
  1. `deserialize_state` unconditionally returns `0` (`ending_char = 0, level_count = 0`) on empty buffer (`len == 0`) and clears `level_count = 0` on `len == 1`, regardless of any prior state (`reset_on_empty_opt`).
  2. `roundtrip_state_opt(prior, ending, level) == pack_state(ending, level)` for all `prior: u16, ending: u8, level: u8`.
  3. `open_block_state` unconditionally clears `ending_char = 0` and records `level_count = level`.
  4. `block_end_matches` matches iff `ending_char == 0 && level_count == seen_level`.
- **Planted-bug checks (Rattle prover):**
  1. Returning `prior` on empty deserialize (`len == 0`): **REFUSED**
  2. Preserving `prior` `level_count` on partial deserialize (`len == 1`): **REFUSED**
  3. Preserving `prior` `ending_char` in `open_block_state`: **REFUSED**

## 4. Native Fix & Multi-Target Verification (`fix/scanner-per-instance-state-reset`, commit `f41a665`)

- **Machine & toolchains:** x86-64 Linux, AMD Ryzen 9 7900X3D 12-Core Processor, GCC 16.2.1, Clang 23.1.5, Zig 0.17.1, `tree-sitter 0.26.9`, Neovim 0.12.6 + `plenary.nvim`.
- **Corpus test suite (`tree-sitter test`):** **99/99 PASSED** (0 failures).
- **Regression suite (`lua/tests/scanner_state_spec.lua`):** **5/5 PASSED** (was 0/5 RED on unmodified upstream).
- **Direct C FFI parity (`gcc -O3 -std=c99 -Wall -Wextra -DCHECK_FIXED_SCANNER`):** PASSED, 0 diffs, 0 warnings.
- **ASan + UBSan (`clang -O1 -g -std=c99 -fsanitize=address,undefined -Wall -Wextra`):** PASSED, 0 errors, 0 leaks, 0 warnings.
- **Native planted-bug checks:** all 4 mutations caught (RED):
  1. Removed `reset_state(scanner)` in `deserialize` -> caught by FFI parity
  2. Left stale `level_count` on `length == 1` -> caught by FFI parity
  3. Reverted `create()`/`destroy()` to shared static state -> caught by FFI isolation test
  4. Removed `reset_state` + `ending_char = 0` in `scan_block_start` -> caught by `scanner_state_spec.lua` single-file recovery test
- **ARM64 Linux emulation (`zig cc -target aarch64-linux-musl -O3 -std=c99`, default and `-ffp-contract=off`, run under `qemu-aarch64-static`):** PASSED.
- **WASM32-WASI (`zig cc -target wasm32-wasi -O3 -std=c99`):** Compiled cleanly (`scanner.wasm.o`, 11 KB).
- **Apple Silicon macOS:** Not tested (linked Mac unreachable).

## 5. Pinned CPU-0 Parse Check & Complete Cost

- **Pinned CPU-0 parse benchmark** (AMD Ryzen 9 7900X3D, `flock /tmp/rattlecage-bench-cpu0.lock taskset -c 0`, GCC 16.2.1 `-O3 -shared -fPIC`, 25 interleaved rounds after warm-up, 33,698 B combined Lua from `renderer.lua` + `help.lua` + `rpc.lua`, exact S-expression parity verified):
  - Upstream (`4932594a`): `8.762 ms`
  - Fixed (`f41a665`): `8.596 ms` (`1.02x`, zero regression)
- **Complete cost (minimal linked C binary, `gcc -O3 -std=c99`):**
  - Linked `text` / `data` / `bss` / `dec`: `3,253 / 592 / 8 / 3,853 B` -> `3,747 / 608 / 8 / 4,363 B` (`+510 B`)
  - New undefined runtime helpers (`nm -u`): `calloc`, `free` (via `ts_calloc` / `ts_free` in `src/tree_sitter/alloc.h`)
  - Stack frames (`gcc -O3 -fstack-usage`): `tree_sitter_lua_external_scanner_scan` `48 B` -> `64 B` (`+16 B`); `scan_block_content` `32 B` -> `32 B`; `create`/`destroy`/`serialize`/`deserialize` `8 B` -> `8 B`.
  - Heap allocation per `TSParser` instance: `sizeof(Scanner) = 2 B` allocated once in `create()` and freed in `destroy()`.
