# Flow Ledger: `tjdevries/tree-sitter-lua`

## 1. Policy & License Gate

- **Effective license:** MIT / ISC (`Cargo.toml:9`, `pyproject.toml:18`, `package.json:14`, `tree-sitter.json:18`; zero copyleft headers in `src/scanner.c` or `src/tree_sitter/`). `rattle-opt` may be pushed publicly to `offlineartisan/tree-sitter-lua`.
- **AI policy:** None stated.
- **Issue-first rule:** None stated.
- **Base branch & template:** `master` (`4932594a24f04e4ccf046919bc354272841b0077`), no PR template.
- **Open PRs:** `#15`, `#19`, `#43`, `#50`, `#51`, `#61` — none touch `src/scanner.c`.

## 2. Reproducible Upstream RED Defect Evidence

On unmodified upstream `4932594a24f04e4ccf046919bc354272841b0077`:
- **Direct C scanner reproducer:**
  - Parse 1: `STRING_START` on `"unterminated` -> sets global `ending_char = '"'`.
  - Reset: `tree_sitter_lua_external_scanner_deserialize(s, NULL, 0)` -> returns early WITHOUT resetting! `serialize` still emits `[34 ('"'), 0]`.
  - Parse 2: `BLOCK_COMMENT_START` on `--[[ hello ]]` succeeds (`pos=4`), then `BLOCK_COMMENT_CONTENT` fails (`ok=0`, expected `1`) because stale `ending_char == '"'`.
- **End-to-end Neovim `vim.treesitter` reproducer (`./parser/lua.so`):**
  - Parse 1 (`local x = "unterminated`): `(program (variable_declaration (local) name: (variable_declarator (identifier)) value: (string end: (MISSING "string_end"))))`
  - Parse 2 (`--[[ hello ]]`): **`(program (ERROR))` (`has_error: true`)** — whereas after a clean string it parses as `(program (comment))` (`has_error: false`).

## 3. Proofs, Verification & Cost

*(Populated after Step 2–5 runs.)*
