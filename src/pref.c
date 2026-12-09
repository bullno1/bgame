#include <bgame/pref.h>
#include <bgame/reloadable.h>
#include <bgame/allocator.h>
#include <bfmt_log.h>
#include <cute_json.h>
#include <cute_file_system.h>
#include <cute_string.h>
#include <limits.h>
#include <string.h>
#include "internal.h"

#ifdef __EMSCRIPTEN__
#include <emscripten.h>

EM_JS(void, bgame_pref_persist, (void), {
	if (Module.persistUserDir) { Module.persistUserDir(); }
})
#endif

typedef struct {
	CF_JDoc doc;
	char* path;
	bool dirty;
	bool write_failed;
} bgame_pref_state_t;

AUTOLIST_DEFINE(bgame__pref_section_list)

BGAME_PRIVATE_VAR(bgame_pref, bgame_pref_state_t, pref_state)

static const char*
bgame_pref_type_name(bgame_pref_type_t type) {
	switch (type) {
		case BGAME_PREF_BOOL: return "a boolean";
		case BGAME_PREF_INT: return "an integer";
		case BGAME_PREF_UINT: return "a non-negative integer";
		case BGAME_PREF_FLOAT: return "a number";
		case BGAME_PREF_STRING: return "a string";
		case BGAME_PREF_GROUP: return "an object";
	}
	return "";
}

static void
bgame_pref_refuse(const char* parent, const bgame_pref_key_t* key, const char* reason) {
	BFMT_WARN("Preference ", key->name, " in ", parent, " ignored: ", reason);
}

static void
bgame_pref_load_group(CF_JVal obj, const char* parent, const bgame_pref_key_t* keys, char* value) {
	for (const bgame_pref_key_t* key = keys; key->name != NULL; ++key) {
		CF_JVal jvalue = cf_json_get(obj, key->name);
		if (jvalue.id == 0) { continue; }

		char* field = value + key->offset;
		switch (key->type) {
			case BGAME_PREF_BOOL:
				if (!cf_json_is_bool(jvalue)) {
					bgame_pref_refuse(parent, key, "expected a boolean");
				} else {
					*(bool*)field = cf_json_get_bool(jvalue);
				}
				break;
			case BGAME_PREF_INT: {
				int64_t number = cf_json_get_i64(jvalue);
				if (!cf_json_is_int(jvalue)) {
					bgame_pref_refuse(parent, key, "expected an integer");
				} else if (number < INT_MIN || number > INT_MAX) {
					bgame_pref_refuse(parent, key, "out of the range of an int");
				} else {
					*(int*)field = (int)number;
				}
			} break;
			case BGAME_PREF_UINT: {
				int64_t number = cf_json_get_i64(jvalue);
				if (!cf_json_is_int(jvalue)) {
					bgame_pref_refuse(parent, key, "expected an integer");
				} else if (number < 0 || number > UINT_MAX) {
					bgame_pref_refuse(parent, key, "out of the range of an unsigned int");
				} else {
					*(unsigned*)field = (unsigned)number;
				}
			} break;
			case BGAME_PREF_FLOAT:
				if (!cf_json_is_float(jvalue) && !cf_json_is_int(jvalue)) {
					bgame_pref_refuse(parent, key, "expected a number");
				} else {
					*(float*)field = cf_json_get_float(jvalue);
				}
				break;
			case BGAME_PREF_STRING: {
				const char* string = cf_json_get_string(jvalue);
				if (!cf_json_is_string(jvalue)) {
					bgame_pref_refuse(parent, key, "expected a string");
				} else if (strlen(string) >= key->size) {
					bgame_pref_refuse(parent, key, "too long");
				} else {
					strcpy(field, string);
				}
			} break;
			case BGAME_PREF_GROUP:
				if (!cf_json_is_object(jvalue)) {
					bgame_pref_refuse(parent, key, "expected an object");
				} else {
					bgame_pref_load_group(jvalue, key->name, key->keys, field);
				}
				break;
		}
	}
}

static void
bgame_pref_load_sections(void) {
	CF_JVal root = cf_json_get_root(pref_state.doc);
	BGAME_FOREACH_PREF_SECTION(section) {
		CF_JVal jsection = cf_json_get(root, section->name);
		if (jsection.id != 0 && !cf_json_is_object(jsection)) {
			BFMT_WARN("Preference section ", section->name, " ignored: expected an object");
		} else if (jsection.id != 0) {
			bgame_pref_load_group(jsection, section->name, section->keys, section->committed);
		}
		memcpy(section->value, section->committed, section->size);
	}
}

static bool
bgame_pref_equal(const bgame_pref_key_t* key, const char* a, const char* b) {
	switch (key->type) {
		case BGAME_PREF_BOOL: return *(const bool*)a == *(const bool*)b;
		case BGAME_PREF_INT: return *(const int*)a == *(const int*)b;
		case BGAME_PREF_UINT: return *(const unsigned*)a == *(const unsigned*)b;
		case BGAME_PREF_FLOAT: return *(const float*)a == *(const float*)b;
		case BGAME_PREF_STRING: return strcmp(a, b) == 0;
		case BGAME_PREF_GROUP:
			for (const bgame_pref_key_t* child = key->keys; child->name != NULL; ++child) {
				if (!bgame_pref_equal(child, a + child->offset, b + child->offset)) {
					return false;
				}
			}
			return true;
	}
	return true;
}

static bool
bgame_pref_matches(const bgame_pref_key_t* key, CF_JVal jvalue, const char* field) {
	switch (key->type) {
		case BGAME_PREF_BOOL:
			return cf_json_is_bool(jvalue) && cf_json_get_bool(jvalue) == *(const bool*)field;
		case BGAME_PREF_INT:
			return cf_json_is_int(jvalue) && cf_json_get_i64(jvalue) == *(const int*)field;
		case BGAME_PREF_UINT:
			return cf_json_is_int(jvalue) && cf_json_get_i64(jvalue) == *(const unsigned*)field;
		case BGAME_PREF_FLOAT:
			return cf_json_is_float(jvalue) && cf_json_get_float(jvalue) == *(const float*)field;
		case BGAME_PREF_STRING:
			return cf_json_is_string(jvalue) && strcmp(cf_json_get_string(jvalue), field) == 0;
		case BGAME_PREF_GROUP:
			return false;
	}
	return false;
}

static void
bgame_pref_set(CF_JVal jvalue, const bgame_pref_key_t* key, const char* field) {
	switch (key->type) {
		case BGAME_PREF_BOOL: cf_json_set_bool(jvalue, *(const bool*)field); break;
		case BGAME_PREF_INT: cf_json_set_int(jvalue, *(const int*)field); break;
		case BGAME_PREF_UINT: cf_json_set_i64(jvalue, *(const unsigned*)field); break;
		case BGAME_PREF_FLOAT: cf_json_set_float(jvalue, *(const float*)field); break;
		case BGAME_PREF_STRING: cf_json_set_string(jvalue, field); break;
		case BGAME_PREF_GROUP: break;
	}
}

static bool
bgame_pref_sync_group(CF_JVal obj, const bgame_pref_key_t* keys, const char* value, const char* defaults);

static bool
bgame_pref_sync_key(CF_JVal obj, const bgame_pref_key_t* key, const char* field, const char* default_field) {
	CF_JDoc doc = pref_state.doc;
	CF_JVal jvalue = cf_json_get(obj, key->name);
	bool is_default = bgame_pref_equal(key, field, default_field);

	if (key->type == BGAME_PREF_GROUP) {
		if (jvalue.id != 0 && cf_json_is_object(jvalue)) {
			bool changed = bgame_pref_sync_group(jvalue, key->keys, field, default_field);
			if (cf_json_get_len(jvalue) == 0) {
				cf_json_object_remove_key(obj, key->name);
				changed = true;
			}
			return changed;
		}

		if (jvalue.id != 0) { cf_json_object_remove_key(obj, key->name); }
		if (is_default) { return jvalue.id != 0; }

		CF_JVal child = cf_json_object(doc);
		cf_json_object_add(doc, obj, key->name, child);
		bgame_pref_sync_group(child, key->keys, field, default_field);
		return true;
	}

	if (is_default) {
		if (jvalue.id == 0) { return false; }
		cf_json_object_remove_key(obj, key->name);
		return true;
	}

	if (jvalue.id != 0 && bgame_pref_matches(key, jvalue, field)) { return false; }

	if (jvalue.id == 0) {
		jvalue = cf_json_from_null(doc);
		cf_json_object_add(doc, obj, key->name, jvalue);
	}
	bgame_pref_set(jvalue, key, field);
	return true;
}

static bool
bgame_pref_sync_group(CF_JVal obj, const bgame_pref_key_t* keys, const char* value, const char* defaults) {
	bool changed = false;
	for (const bgame_pref_key_t* key = keys; key->name != NULL; ++key) {
		changed |= bgame_pref_sync_key(obj, key, value + key->offset, defaults + key->offset);
	}
	return changed;
}

static bool
bgame_pref_sync_sections(void) {
	CF_JVal root = cf_json_get_root(pref_state.doc);
	bool changed = false;
	BGAME_FOREACH_PREF_SECTION(section) {
		bgame_pref_key_t key = {
			.name = section->name,
			.type = BGAME_PREF_GROUP,
			.keys = section->keys,
		};
		changed |= bgame_pref_sync_key(root, &key, section->committed, section->defaults);
	}
	return changed;
}

static CF_JDoc
bgame_pref_empty_doc(void) {
	CF_JDoc doc = cf_make_json(NULL, 0);
	cf_json_set_root(doc, cf_json_object(doc));
	return doc;
}

void
bgame_pref_open(const char* path) {
	bgame_pref_close();

	size_t path_len = strlen(path);
	pref_state.path = bgame_malloc(path_len + 1, bgame_default_allocator);
	memcpy(pref_state.path, path, path_len + 1);

	if (cf_fs_file_exists(path)) {
		pref_state.doc = cf_make_json_from_file(path);
		if (pref_state.doc.id == 0 || !cf_json_is_object(cf_json_get_root(pref_state.doc))) {
			BFMT_ERROR("Could not read the preferences in ", path, ", using the defaults");
			cf_destroy_json(pref_state.doc);
			pref_state.doc = bgame_pref_empty_doc();
		} else {
			BFMT_INFO("Loaded preferences from ", path);
		}
	} else {
		pref_state.doc = bgame_pref_empty_doc();
	}

	bgame_pref_load_sections();
}

void
bgame_pref_flush(void) {
	if (pref_state.path == NULL) { return; }

	char* text = NULL;
	if (bgame_pref_sync_sections()) {
		text = cf_json_to_string(pref_state.doc);
		cf_destroy_json(pref_state.doc);
		pref_state.doc = cf_make_json(text, (size_t)slen(text));
		pref_state.dirty = true;
	}

	if (!pref_state.dirty) { return; }

	if (text == NULL) { text = cf_json_to_string(pref_state.doc); }
	CF_Result result = cf_fs_write_string_to_file(pref_state.path, text);
	sfree(text);

	if (result.code != CF_RESULT_SUCCESS) {
		if (!pref_state.write_failed) {
			BFMT_ERROR("Could not write the preferences to ", pref_state.path, ": ", result.details);
			pref_state.write_failed = true;
		}
		return;
	}

	pref_state.dirty = false;
	pref_state.write_failed = false;
#ifdef __EMSCRIPTEN__
	bgame_pref_persist();
#endif
}

bool
bgame_pref_section_changed(const bgame_pref_section_t* section) {
	bgame_pref_key_t key = {
		.type = BGAME_PREF_GROUP,
		.keys = section->keys,
	};
	return !bgame_pref_equal(&key, section->value, section->committed);
}

void
bgame_pref_section_discard(const bgame_pref_section_t* section) {
	memcpy(section->value, section->committed, section->size);
}

void
bgame_pref_section_reset(const bgame_pref_section_t* section) {
	memcpy(section->value, section->defaults, section->size);
}

void
bgame_pref_section_commit(const bgame_pref_section_t* section) {
	memcpy(section->committed, section->value, section->size);
}

void
bgame_pref_close(void) {
	if (pref_state.path == NULL) { return; }

	bgame_pref_flush();
	cf_destroy_json(pref_state.doc);
	bgame_free(pref_state.path, bgame_default_allocator);
	pref_state = (bgame_pref_state_t){ 0 };
}

BGAME_BEFORE_RELOAD(bgame_pref) {
	bgame_pref_flush();
}

BGAME_AFTER_RELOAD(bgame_pref) {
	if (pref_state.path == NULL) { return; }
	bgame_pref_load_sections();
}
