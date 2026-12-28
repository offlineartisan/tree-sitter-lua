#ifndef TREE_SITTER_LUA_RATTLE_H
#define TREE_SITTER_LUA_RATTLE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Preconditions: buf_ptr != NULL && buf_len >= 2. Writes {ending, level}, returns 2. */
size_t ts_lua_rattle_serialize_base(uint8_t ending, uint8_t level, uint8_t *buf_ptr, size_t buf_len);
size_t ts_lua_rattle_serialize_opt(uint8_t ending, uint8_t level, uint8_t *buf_ptr, size_t buf_len);

/* Preconditions: buf_ptr != NULL when buf_len > 0. Returns ending | (level << 8). */
uint16_t ts_lua_rattle_deserialize_base(uint16_t prior, const uint8_t *buf_ptr, size_t buf_len);
uint16_t ts_lua_rattle_deserialize_opt(uint16_t prior, const uint8_t *buf_ptr, size_t buf_len);

/* Returns (level << 8) with ending_char cleared to 0. */
uint16_t ts_lua_rattle_open_block_base(uint16_t prior, uint8_t level);
uint16_t ts_lua_rattle_open_block_opt(uint16_t prior, uint8_t level);

/* Returns 1 iff ending == 0 && level == seen, else 0. */
uint8_t ts_lua_rattle_block_end_matches_base(uint8_t ending, uint8_t level, uint8_t seen);
uint8_t ts_lua_rattle_block_end_matches_opt(uint16_t packed_state, uint8_t seen);

#ifdef __cplusplus
}
#endif

#endif /* TREE_SITTER_LUA_RATTLE_H */
