#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "tree_sitter/parser.h"
#include "tree_sitter_lua_rattle.h"

void *tree_sitter_lua_external_scanner_create(void);
void tree_sitter_lua_external_scanner_destroy(void *payload);
unsigned tree_sitter_lua_external_scanner_serialize(void *payload, char *buffer);
void tree_sitter_lua_external_scanner_deserialize(void *payload, const char *buffer, unsigned length);
bool tree_sitter_lua_external_scanner_scan(void *payload, TSLexer *lexer, const bool *valid_symbols);

typedef struct {
  TSLexer base;
  const char *input;
  size_t len;
  size_t pos;
  size_t mark;
} FakeLexer;

static void fake_advance(TSLexer *self, bool skip) {
  (void)skip;
  FakeLexer *f = (FakeLexer *)self;
  if (f->pos < f->len) f->pos++;
  f->base.lookahead = (f->pos < f->len) ? (unsigned char)f->input[f->pos] : 0;
}
static void fake_mark_end(TSLexer *self) {
  FakeLexer *f = (FakeLexer *)self;
  f->mark = f->pos;
}
static uint32_t fake_get_col(TSLexer *self) { return (uint32_t)((FakeLexer *)self)->pos; }
static bool fake_is_at(const TSLexer *self) { (void)self; return false; }
static bool fake_eof(const TSLexer *self) {
  const FakeLexer *f = (const FakeLexer *)self;
  return f->pos >= f->len;
}

static void init_lexer(FakeLexer *f, const char *s) {
  memset(f, 0, sizeof(*f));
  f->input = s;
  f->len = strlen(s);
  f->pos = 0;
  f->mark = 0;
  f->base.lookahead = f->len ? (unsigned char)s[0] : 0;
  f->base.advance = fake_advance;
  f->base.mark_end = fake_mark_end;
  f->base.get_column = fake_get_col;
  f->base.is_at_included_range_start = fake_is_at;
  f->base.eof = fake_eof;
}

int main(void) {
  // 1. Direct Rattle base vs opt FFI parity
  uint8_t dummy = 0;
  for (unsigned e = 0; e < 256; e += 17) {
    for (unsigned l = 0; l < 256; l += 17) {
      uint16_t prior = (uint16_t)(((e ^ 0x55U) & 0xFFU) | (((l ^ 0xAAU) & 0xFFU) << 8));
      uint8_t b1[2] = {0, 0}, b2[2] = {0, 0};
      size_t n1 = ts_lua_rattle_serialize_base((uint8_t)e, (uint8_t)l, b1, 2);
      size_t n2 = ts_lua_rattle_serialize_opt((uint8_t)e, (uint8_t)l, b2, 2);
      assert(n1 == 2 && n2 == 2 && b1[0] == b2[0] && b1[1] == b2[1]);

      uint16_t r1 = ts_lua_rattle_deserialize_base(prior, b1, 2);
      uint16_t r2 = ts_lua_rattle_deserialize_opt(prior, b2, 2);
      assert(r1 == r2 && r1 == (uint16_t)(e | (l << 8)));

      uint16_t z1 = ts_lua_rattle_deserialize_base(prior, &dummy, 0);
      uint16_t z2 = ts_lua_rattle_deserialize_opt(prior, &dummy, 0);
      assert(z1 == 0 && z2 == 0);

      uint16_t p1 = ts_lua_rattle_deserialize_base(prior, b1, 1);
      uint16_t p2 = ts_lua_rattle_deserialize_opt(prior, b2, 1);
      assert(p1 == p2 && p1 == (uint16_t)e);

      uint16_t ob1 = ts_lua_rattle_open_block_base(prior, (uint8_t)l);
      uint16_t ob2 = ts_lua_rattle_open_block_opt(prior, (uint8_t)l);
      assert(ob1 == ob2 && ob1 == (uint16_t)(l << 8));

      uint8_t m1 = ts_lua_rattle_block_end_matches_base((uint8_t)e, (uint8_t)l, (uint8_t)l);
      uint8_t m2 = ts_lua_rattle_block_end_matches_opt((uint16_t)(e | (l << 8)), (uint8_t)l);
      assert(m1 == m2 && m1 == (e == 0 ? 1 : 0));
    }
  }

  // 2. Live C scanner checks against proved Rattle oracle
  void *s1 = tree_sitter_lua_external_scanner_create();
  void *s2 = tree_sitter_lua_external_scanner_create();
#ifdef CHECK_FIXED_SCANNER
  assert(s1 != NULL && s2 != NULL && s1 != s2);

  // Check roundtrip + empty/partial deserialize parity with Rattle oracle
  char cbuf[4] = {0};
  uint8_t rbuf[2] = {0, 0};
  uint16_t stale = (uint16_t)('"' | (3U << 8));
  {
    char init[2] = {'"', 3};
    tree_sitter_lua_external_scanner_deserialize(s1, init, 2);
    // Reset with length == 0
    tree_sitter_lua_external_scanner_deserialize(s1, NULL, 0);
    unsigned cn = tree_sitter_lua_external_scanner_serialize(s1, cbuf);
    uint16_t want = ts_lua_rattle_deserialize_opt(stale, rbuf, 0);
    assert(cn == 2);
    assert((uint8_t)cbuf[0] == (want & 0xFFU));
    assert((uint8_t)cbuf[1] == ((want >> 8) & 0xFFU));

    // Partial deserialize with length == 1 must clear level_count
    tree_sitter_lua_external_scanner_deserialize(s1, init, 2);
    char one[1] = {'\''};
    tree_sitter_lua_external_scanner_deserialize(s1, one, 1);
    cn = tree_sitter_lua_external_scanner_serialize(s1, cbuf);
    uint8_t one_u8[1] = {'\''};
    want = ts_lua_rattle_deserialize_opt(stale, one_u8, 1);
    assert(cn == 2);
    assert((uint8_t)cbuf[0] == (want & 0xFFU));
    assert((uint8_t)cbuf[1] == ((want >> 8) & 0xFFU));
  }

  // Reproducer: unterminated string in s1 must NOT corrupt s2 or reset s1!
  bool valid[6] = {0};
  FakeLexer lex1;
  init_lexer(&lex1, "\"unterminated");
  valid[3] = true; // STRING_START
  assert(tree_sitter_lua_external_scanner_scan(s1, &lex1.base, valid));

  // Independent scanner s2 must still be clean and parse --[[ hello ]]
  FakeLexer lex_s2;
  init_lexer(&lex_s2, "--[[ hello ]]");
  memset(valid, 0, sizeof(valid));
  valid[0] = true; // BLOCK_COMMENT_START
  assert(tree_sitter_lua_external_scanner_scan(s2, &lex_s2.base, valid));
  memset(valid, 0, sizeof(valid));
  valid[1] = true; // BLOCK_COMMENT_CONTENT
  assert(tree_sitter_lua_external_scanner_scan(s2, &lex_s2.base, valid));
  memset(valid, 0, sizeof(valid));
  lex_s2.pos = lex_s2.mark; lex_s2.base.lookahead = (unsigned char)lex_s2.input[lex_s2.pos];
  valid[2] = true; // BLOCK_COMMENT_END
  assert(tree_sitter_lua_external_scanner_scan(s2, &lex_s2.base, valid));

  // Reset s1 via deserialize(s1, NULL, 0) and parse --[[ hello ]] cleanly
  tree_sitter_lua_external_scanner_deserialize(s1, NULL, 0);
  FakeLexer lex2;
  init_lexer(&lex2, "--[[ hello ]]");
  memset(valid, 0, sizeof(valid));
  valid[0] = true;
  assert(tree_sitter_lua_external_scanner_scan(s1, &lex2.base, valid));
  memset(valid, 0, sizeof(valid));
  valid[1] = true;
  assert(tree_sitter_lua_external_scanner_scan(s1, &lex2.base, valid));
  memset(valid, 0, sizeof(valid));
  lex2.pos = lex2.mark; lex2.base.lookahead = (unsigned char)lex2.input[lex2.pos];
  valid[2] = true;
  assert(tree_sitter_lua_external_scanner_scan(s1, &lex2.base, valid));

  printf("PASS: tree-sitter-lua FFI + fixed C scanner parity (0 diffs)\n");
#else
  printf("PASS: tree-sitter-lua Rattle base vs opt FFI parity (0 diffs)\n");
#endif

  tree_sitter_lua_external_scanner_destroy(s1);
  tree_sitter_lua_external_scanner_destroy(s2);
  return 0;
}
