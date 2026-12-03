#include "hyle-source/hyle_source.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ttypt/stl_json.h>
#include <ttypt/corm.h>
#include <ttypt/lemma.h>
#include <hyle/registry.h>

static stl_json_t *hyle_source_build_string_array(const char *input)
{
	const char *p, *start;

	stl_json_t *ja = stl_json_new_arr();
	if (!ja)
		return NULL;
	if (input && input[0]) {
		p = input;
		start = p;
		while (*p) {
			if (*p == '\n') {
				stl_json_arr_add(
				        ja, stl_json_new_strn(
				                    start, (size_t)(p - start)));
				p++;
				start = p;
			} else {
				p++;
			}
		}
		if (p > start) {
			stl_json_arr_add(
			        ja, stl_json_new_strn(
			                    start, (size_t)(p - start)));
		}
	}
	return ja;
}

static stl_json_t *hyle_source_build_inverse_array(
        const hyle_source_def_t *def, const hyle_source_field_t *field,
        const char *item_id)
{
	if (!field->target_source || !field->inverse_name)
		return stl_json_new_arr();

	const hyle_source_def_t *target = hyle_source_find(field->target_source);
	if (!target || !target->fields_hd)
		return stl_json_new_arr();

	uint32_t pos = corm_pos(def->fields_hd, item_id);
	if (pos == UINT32_MAX)
		return stl_json_new_arr();

	uint32_t inv_buf[256];
	size_t count = corm_inv_get(
	        target->fields_hd, field->inverse_name, pos, inv_buf, 256);

	stl_json_t *ja = stl_json_new_arr();
	if (!ja)
		return NULL;

	for (size_t i = 0; i < count; i++) {
		const char *key = corm_get_key(target->fields_hd, inv_buf[i]);
		if (key)
			stl_json_arr_add(ja, stl_json_new_str(key));
	}
	return ja;
}

int hyle_source_build_item_json(
        const hyle_source_def_t *def, const char *item_id, stl_json_t **out_jo)
{
	stl_json_t *jo = stl_json_new_obj();
	if (!jo)
		return -1;

	stl_json_obj_set_str(jo, "id", item_id);

	for (size_t i = 0; i < def->field_count; i++) {
		const hyle_source_field_t *f = &def->fields[i];
		if (strcmp(f->name, "id") == 0)
			continue;

		const char *val = hyle_field_get_str(def->id, item_id, f->name);
		if (!val)
			val = corm_field_get(def->fields_hd, item_id, f->name);

		switch (f->type) {
		case HYLE_FIELD_STRING:
			if (val)
				stl_json_obj_set_str(jo, f->name, val);
			break;
		case HYLE_FIELD_NULLABLE_STRING:
			if (val && val[0])
				stl_json_obj_set_str(jo, f->name, val);
			break;
		case HYLE_FIELD_INT:
			if (val)
				stl_json_obj_set_int(jo, f->name, atoi(val));
			break;
		case HYLE_FIELD_BOOL:
			if (val)
				stl_json_obj_set_bool(
				        jo, f->name,
				        strcmp(val, "1") == 0 ||
				        strcmp(val, "true") == 0);
			break;
		case HYLE_FIELD_REFERENCE:
			if (val)
				stl_json_obj_set_str(jo, f->name, val);
			break;
		case HYLE_FIELD_MULTI_REFERENCE: {
			stl_json_t *arr = hyle_source_build_string_array(val);
			stl_json_obj_set(
			        jo, f->name,
			        arr ? arr : stl_json_new_arr());
			break;
		}
		case HYLE_FIELD_INVERSE: {
			stl_json_t *arr = hyle_source_build_inverse_array(
			        def, f, item_id);
			stl_json_obj_set(
			        jo, f->name,
			        arr ? arr : stl_json_new_arr());
			break;
		}
		case HYLE_FIELD_DERIVED:
		default:
			break;
		}
	}

	*out_jo = jo;
	return 0;
}

static void hyle_source_resolve_ref_display(
        stl_json_t *jo, const hyle_source_def_t *def,
        const hyle_source_field_t *f, const char *item_id)
{
	char result[4096] = { 0 };

	if (hyle_source_resolve_ref_display_str(
	            def->id, item_id, f->name, result, sizeof(result)) != 0)
		return;
	if (!result[0])
		return;

	stl_json_obj_set_str(jo, f->name, result);
}

int hyle_source_build_state_json(
        const char *dataset_id, const char *item_id,
        const hyle_source_state_field_t *specs, stl_json_t **out)
{
	const hyle_source_def_t *def;
	stl_json_t *jo;

	if (out)
		*out = NULL;

	def = hyle_source_find(dataset_id);
	if (!def || !item_id || !item_id[0])
		return -1;

	if (!corm_get(def->source_hd, item_id)) {
		if (hyle_source_refresh_row(0, dataset_id, item_id) != 0)
			return -1;
	}

	if (hyle_source_build_item_json(def, item_id, &jo) != 0)
		return -1;

	for (const hyle_source_state_field_t *s = specs; s && s->name; s++) {
		switch (s->kind) {
		case HYLE_SF_EXCLUDE:
			stl_json_obj_del(jo, s->name);
			break;
		case HYLE_SF_REF_DISPLAY: {
			const hyle_source_field_t *f = NULL;
			for (size_t i = 0; i < def->field_count; i++) {
				if (strcmp(def->fields[i].name, s->name) == 0) {
					f = &def->fields[i];
					break;
				}
			}
			if (f && (f->type == HYLE_FIELD_MULTI_REFERENCE ||
			          f->type == HYLE_FIELD_REFERENCE) &&
			    f->target_source)
				hyle_source_resolve_ref_display(jo, def, f, item_id);
			break;
		}
		default:
			break;
		}
	}

	*out = jo;
	return 0;
}

int hyle_source_state_overlay(stl_json_t *jo, const hyle_source_state_kv_t *kvs)
{
	if (!jo || !kvs)
		return 0;
	for (const hyle_source_state_kv_t *kv = kvs; kv->key; kv++) {
		if (kv->is_int)
			stl_json_obj_set_int(jo, kv->key, kv->int_val);
		else
			stl_json_obj_set_str(
			        jo, kv->key, kv->str_val ? kv->str_val : "");
	}
	return 0;
}

int hyle_source_overlay_from_desc(
        stl_json_t *jo,
        const void *state,
        const hyle_source_desc_t *fields,
        int int_kind,
        int str_kind)
{
	hyle_source_state_kv_t kvs[32];
	int n = 0;
	for (const hyle_source_desc_t *f = fields; f->key && n < 31; f++) {
		if (f->kind == int_kind) {
			kvs[n].key = f->key;
			kvs[n].is_int = 1;
			kvs[n].int_val =
			        *(int *)((const char *)state + f->offset);
			kvs[n].str_val = NULL;
			n++;
		} else if (f->kind == str_kind) {
			kvs[n].key = f->key;
			kvs[n].is_int = 0;
			kvs[n].int_val = 0;
			kvs[n].str_val =
			        (const char *)((const char *)state + f->offset);
			n++;
		}
	}
	kvs[n].key = NULL;
	hyle_source_state_overlay(jo, kvs);
	return 0;
}

stl_json_t *hyle_source_overlay_array(
        const void *items, int count, size_t elem_size,
        const hyle_source_desc_t *fields,
        int int_kind, int str_kind)
{
	stl_json_t *ja = stl_json_new_arr();
	if (!ja)
		return NULL;
	for (int i = 0; i < count; i++) {
		const void *item = (const char *)items + (size_t)i * elem_size;
		stl_json_t *jo = stl_json_new_obj();
		if (!jo)
			continue;
		hyle_source_overlay_from_desc(
		        jo, item, fields, int_kind, str_kind);
		stl_json_arr_add(ja, jo);
	}
	return ja;
}
