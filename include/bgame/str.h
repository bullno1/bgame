#ifndef BGAME_STR_H
#define BGAME_STR_H

#include <cute_math.h>
#include <stdbool.h>
#include <string.h>
#include <bfmt.h>

#define BGAME_LIT_STR(STR) { .len = sizeof("" STR) - 1, .chars = STR }

typedef struct {
	const char* chars;
	int len;
} bgame_str_t;

static inline bgame_str_t
bgame_str(const char* cstr) {
	return (bgame_str_t){
		.chars = cstr,
		.len = cstr != NULL ? (int)strlen(cstr) : 0,
	};
}

static inline bool
bgame_str_eq(bgame_str_t lhs, bgame_str_t rhs) {
	return lhs.len == rhs.len && (lhs.len == 0 || memcmp(lhs.chars, rhs.chars, (size_t)lhs.len) == 0);
}

static inline int
bgame_str_cmp(bgame_str_t lhs, bgame_str_t rhs) {
	int len = cf_min(lhs.len, rhs.len);
	int cmp = len > 0 ? memcmp(lhs.chars, rhs.chars, (size_t)len) : 0;
	return cmp != 0 ? cmp : (lhs.len > rhs.len) - (lhs.len < rhs.len);
}

static inline bgame_str_t
bgame_str_trim(bgame_str_t str) {
	while (str.len > 0 && (str.chars[0] == ' ' || str.chars[0] == '\t')) {
		++str.chars;
		--str.len;
	}
	while (str.len > 0 && (str.chars[str.len - 1] == ' ' || str.chars[str.len - 1] == '\t')) {
		--str.len;
	}
	return str;
}

bfmt_decl_formatter(bgame_str_t, bgame_fmt_str, bfmt_str_options_t)

#endif
