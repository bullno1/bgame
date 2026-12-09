#ifndef BGAME_PREF_H
#define BGAME_PREF_H

#include <stdbool.h>
#include <stddef.h>
#include <bmacro.h>
#include <autolist.h>

typedef enum {
	BGAME_PREF_BOOL,
	BGAME_PREF_INT,
	BGAME_PREF_UINT,
	BGAME_PREF_FLOAT,
	BGAME_PREF_STRING,
	BGAME_PREF_GROUP,
} bgame_pref_type_t;

typedef struct bgame_pref_key_s {
	const char* name;
	bgame_pref_type_t type;
	size_t offset;
	size_t size;
	const struct bgame_pref_key_s* keys;
} bgame_pref_key_t;

typedef struct {
	const char* name;
	const bgame_pref_key_t* keys;
	void* value;
	void* committed;
	const void* defaults;
	size_t size;
} bgame_pref_section_t;

void
bgame_pref_open(const char* path);

void
bgame_pref_flush(void);

void
bgame_pref_close(void);

bool
bgame_pref_section_changed(const bgame_pref_section_t* section);

void
bgame_pref_section_discard(const bgame_pref_section_t* section);

void
bgame_pref_section_reset(const bgame_pref_section_t* section);

void
bgame_pref_section_commit(const bgame_pref_section_t* section);

#define bgame_pref(NAME) (*(const struct BCONCAT(bgame_pref_, NAME)*)&BCONCAT(bgame_pref__value_, NAME))
#define bgame_pref_edit(NAME) (BCONCAT(bgame_pref__value_, NAME))
#define bgame_pref_section(NAME) (&BCONCAT(bgame_pref__section_, NAME))
#define bgame_pref_changed(NAME) bgame_pref_section_changed(bgame_pref_section(NAME))
#define bgame_pref_discard(NAME) bgame_pref_section_discard(bgame_pref_section(NAME))
#define bgame_pref_reset(NAME) bgame_pref_section_reset(bgame_pref_section(NAME))
#define bgame_pref_commit(NAME) bgame_pref_section_commit(bgame_pref_section(NAME))

#define BGAME_DECLARE_PREF_SECTION(NAME, ...) \
	struct BCONCAT(bgame_pref_, NAME) { \
		BGAME_PREF__EXPAND(BGAME_PREF__EACH(BGAME_PREF__FIELD_, BCONCAT(bgame_pref_, NAME), __VA_ARGS__)) \
	}; \
	extern struct BCONCAT(bgame_pref_, NAME) BCONCAT(bgame_pref__value_, NAME); \
	extern const bgame_pref_section_t BCONCAT(bgame_pref__section_, NAME)

#define BGAME_DEFINE_PREF_SECTION(NAME, ...) \
	BGAME_DECLARE_PREF_SECTION(NAME, __VA_ARGS__); \
	static const struct BCONCAT(bgame_pref_, NAME) BCONCAT(bgame_pref__defaults_, NAME) = { \
		BGAME_PREF__EXPAND(BGAME_PREF__EACH(BGAME_PREF__DEFAULT_, , __VA_ARGS__)) \
	}; \
	struct BCONCAT(bgame_pref_, NAME) BCONCAT(bgame_pref__value_, NAME) = { \
		BGAME_PREF__EXPAND(BGAME_PREF__EACH(BGAME_PREF__DEFAULT_, , __VA_ARGS__)) \
	}; \
	static struct BCONCAT(bgame_pref_, NAME) BCONCAT(bgame_pref__committed_, NAME) = { \
		BGAME_PREF__EXPAND(BGAME_PREF__EACH(BGAME_PREF__DEFAULT_, , __VA_ARGS__)) \
	}; \
	static const bgame_pref_key_t BCONCAT(bgame_pref__keys_, NAME)[] = { \
		BGAME_PREF__EXPAND(BGAME_PREF__EACH(BGAME_PREF__KEY_, BCONCAT(bgame_pref_, NAME), __VA_ARGS__)) \
		{ 0 } \
	}; \
	AUTOLIST_ADD_ENTRY(bgame__pref_section_list, NAME, BCONCAT(bgame_pref__section_, NAME)) \
	const bgame_pref_section_t BCONCAT(bgame_pref__section_, NAME) = { \
		.name = BSTRINGIFY(NAME), \
		.keys = BCONCAT(bgame_pref__keys_, NAME), \
		.value = &BCONCAT(bgame_pref__value_, NAME), \
		.committed = &BCONCAT(bgame_pref__committed_, NAME), \
		.defaults = &BCONCAT(bgame_pref__defaults_, NAME), \
		.size = sizeof(struct BCONCAT(bgame_pref_, NAME)), \
	}

#ifndef BGAME_DEFINE_PREFS
#	define BGAME_PREF_SECTION BGAME_DECLARE_PREF_SECTION
#else
#	define BGAME_PREF_SECTION BGAME_DEFINE_PREF_SECTION
#endif

#define BGAME_FOREACH_PREF_SECTION(ITR) \
	AUTOLIST_FOREACH(bgame__pref_section_itr, bgame__pref_section_list) \
		for ( \
			const bgame_pref_section_t* ITR = bgame__pref_section_itr->value_addr; \
			ITR != NULL; \
			ITR = NULL \
		)

#define BGAME_PREF__PARENS ()
#define BGAME_PREF__EXPAND(...) BGAME_PREF__EXPAND3(BGAME_PREF__EXPAND3(BGAME_PREF__EXPAND3(BGAME_PREF__EXPAND3(__VA_ARGS__))))
#define BGAME_PREF__EXPAND3(...) BGAME_PREF__EXPAND2(BGAME_PREF__EXPAND2(BGAME_PREF__EXPAND2(BGAME_PREF__EXPAND2(__VA_ARGS__))))
#define BGAME_PREF__EXPAND2(...) BGAME_PREF__EXPAND1(BGAME_PREF__EXPAND1(BGAME_PREF__EXPAND1(BGAME_PREF__EXPAND1(__VA_ARGS__))))
#define BGAME_PREF__EXPAND1(...) __VA_ARGS__

#define BGAME_PREF__EACH(MACRO, CTX, ...) __VA_OPT__(BGAME_PREF__EACH_HELPER(MACRO, CTX, __VA_ARGS__))
#define BGAME_PREF__EACH_HELPER(MACRO, CTX, ITEM, ...) \
	BGAME_PREF__ITEM(MACRO, CTX, BGAME_PREF__TUPLE_##ITEM) \
	__VA_OPT__(BGAME_PREF__EACH_AGAIN BGAME_PREF__PARENS (MACRO, CTX, __VA_ARGS__))
#define BGAME_PREF__EACH_AGAIN() BGAME_PREF__EACH_HELPER
#define BGAME_PREF__ITEM(MACRO, CTX, ...) BGAME_PREF__ITEM_(MACRO, CTX, __VA_ARGS__)
#define BGAME_PREF__ITEM_(MACRO, CTX, KIND, ...) MACRO##KIND(CTX __VA_OPT__(,) __VA_ARGS__)
#define BGAME_PREF__CHILD(CTX, NAME) BCONCAT(CTX, BCONCAT(_, NAME))

#define BGAME_PREF__TUPLE_ BGAME_PREF__NONE
#define BGAME_PREF__TUPLE_BGAME_PREF_VAR(...) BGAME_PREF_VAR, __VA_ARGS__
#define BGAME_PREF__TUPLE_BGAME_PREF_STR(...) BGAME_PREF_STR, __VA_ARGS__
#define BGAME_PREF__TUPLE_BGAME_PREF_GROUP(...) BGAME_PREF_GROUP, __VA_ARGS__

#define BGAME_PREF__FIELD_BGAME_PREF__NONE(CTX)
#define BGAME_PREF__FIELD_BGAME_PREF_VAR(CTX, TYPE, NAME, DEFAULT) TYPE NAME;
#define BGAME_PREF__FIELD_BGAME_PREF_STR(CTX, NAME, SIZE, DEFAULT) char NAME[SIZE];
#define BGAME_PREF__FIELD_BGAME_PREF_GROUP(CTX, NAME, ...) \
	struct BGAME_PREF__CHILD(CTX, NAME) { \
		BGAME_PREF__EACH_AGAIN BGAME_PREF__PARENS (BGAME_PREF__FIELD_, BGAME_PREF__CHILD(CTX, NAME), __VA_ARGS__) \
	} NAME;

#define BGAME_PREF__DEFAULT_BGAME_PREF__NONE(CTX)
#define BGAME_PREF__DEFAULT_BGAME_PREF_VAR(CTX, TYPE, NAME, DEFAULT) .NAME = DEFAULT,
#define BGAME_PREF__DEFAULT_BGAME_PREF_STR(CTX, NAME, SIZE, DEFAULT) .NAME = DEFAULT,
#define BGAME_PREF__DEFAULT_BGAME_PREF_GROUP(CTX, NAME, ...) \
	.NAME = { BGAME_PREF__EACH_AGAIN BGAME_PREF__PARENS (BGAME_PREF__DEFAULT_, CTX, __VA_ARGS__) },

#define BGAME_PREF__TYPE(TYPE) _Generic((TYPE){ 0 }, \
	bool: BGAME_PREF_BOOL, \
	int: BGAME_PREF_INT, \
	unsigned: BGAME_PREF_UINT, \
	float: BGAME_PREF_FLOAT \
)

#define BGAME_PREF__KEY_BGAME_PREF__NONE(CTX)
#define BGAME_PREF__KEY_BGAME_PREF_VAR(CTX, TYPE, NAME, DEFAULT) { \
	.name = BSTRINGIFY(NAME), \
	.type = BGAME_PREF__TYPE(TYPE), \
	.offset = offsetof(struct CTX, NAME), \
	.size = sizeof(TYPE), \
},
#define BGAME_PREF__KEY_BGAME_PREF_STR(CTX, NAME, SIZE, DEFAULT) { \
	.name = BSTRINGIFY(NAME), \
	.type = BGAME_PREF_STRING, \
	.offset = offsetof(struct CTX, NAME), \
	.size = SIZE, \
},
#define BGAME_PREF__KEY_BGAME_PREF_GROUP(CTX, NAME, ...) { \
	.name = BSTRINGIFY(NAME), \
	.type = BGAME_PREF_GROUP, \
	.offset = offsetof(struct CTX, NAME), \
	.size = sizeof(struct BGAME_PREF__CHILD(CTX, NAME)), \
	.keys = (const bgame_pref_key_t[]){ \
		BGAME_PREF__EACH_AGAIN BGAME_PREF__PARENS (BGAME_PREF__KEY_, BGAME_PREF__CHILD(CTX, NAME), __VA_ARGS__) \
		{ 0 } \
	}, \
},

#endif
