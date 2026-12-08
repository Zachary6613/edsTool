/*
 * eds_query.c - lookups, value conversion helpers and name tables.
 */
#include "eds_internal.h"

#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* Status strings                                                      */
/* ------------------------------------------------------------------ */
const char *eds_strerror(eds_status_t code)
{
    switch (code) {
    case EDS_OK:
        return "success";
    case EDS_ERR_NOMEM:
        return "out of memory";
    case EDS_ERR_SYNTAX:
        return "syntax error";
    case EDS_ERR_NO_SECTION:
        return "key/value outside of any section";
    case EDS_ERR_BAD_INDEX:
        return "invalid object index";
    case EDS_ERR_BAD_SUBINDEX:
        return "invalid sub-index";
    case EDS_ERR_IO:
        return "I/O error";
    case EDS_ERR_EMPTY:
        return "empty input";
    case EDS_ERR_TOO_LARGE:
        return "input too large";
    default:
        return "unknown error";
    }
}

/* ------------------------------------------------------------------ */
/* Value helpers                                                       */
/* ------------------------------------------------------------------ */
int eds_value_as_i64(const eds_value_t *v, int64_t *out)
{
    if (v == NULL || out == NULL) {
        return 0;
    }
    switch (v->kind) {
    case EDS_VAL_INT:
        *out = v->i64;
        return 1;
    case EDS_VAL_UINT:
        if (v->u64 > (uint64_t)INT64_MAX) {
            return 0;
        }
        *out = (int64_t)v->u64;
        return 1;
    case EDS_VAL_FLOAT:
        *out = (int64_t)v->f64;
        return 1;
    case EDS_VAL_STRING:
        return eds_parse_i64(v->str, out);
    default:
        return 0;
    }
}

int eds_value_as_u64(const eds_value_t *v, uint64_t *out)
{
    if (v == NULL || out == NULL) {
        return 0;
    }
    switch (v->kind) {
    case EDS_VAL_UINT:
        *out = v->u64;
        return 1;
    case EDS_VAL_INT:
        if (v->i64 < 0) {
            return 0;
        }
        *out = (uint64_t)v->i64;
        return 1;
    case EDS_VAL_FLOAT:
        if (v->f64 < 0.0) {
            return 0;
        }
        *out = (uint64_t)v->f64;
        return 1;
    case EDS_VAL_STRING:
        return eds_parse_u64(v->str, out);
    default:
        return 0;
    }
}

int eds_value_as_double(const eds_value_t *v, double *out)
{
    if (v == NULL || out == NULL) {
        return 0;
    }
    switch (v->kind) {
    case EDS_VAL_FLOAT:
        *out = v->f64;
        return 1;
    case EDS_VAL_INT:
        *out = (double)v->i64;
        return 1;
    case EDS_VAL_UINT:
        *out = (double)v->u64;
        return 1;
    case EDS_VAL_STRING:
        return eds_parse_f64(v->str, out);
    default:
        return 0;
    }
}

int eds_value_resolve_u64(const eds_value_t *v, uint16_t nodeid, uint64_t *out)
{
    if (v == NULL || out == NULL) {
        return 0;
    }
    if (v->kind == EDS_VAL_EXPR) {
        uint64_t base = v->expr_uses_nodeid ? (uint64_t)nodeid : 0u;
        *out = base + v->expr_offset;
        return 1;
    }
    return eds_value_as_u64(v, out);
}

/* ------------------------------------------------------------------ */
/* Entry list lookups                                                  */
/* ------------------------------------------------------------------ */
const eds_entry_t *eds_entry_list_get(const eds_entry_list_t *list,
                                      const char *key)
{
    size_t i;

    if (list == NULL || key == NULL) {
        return NULL;
    }
    for (i = 0; i < list->count; ++i) {
        if (eds_str_ieq(list->items[i].key, key)) {
            return &list->items[i];
        }
    }
    return NULL;
}

const char *eds_entry_list_get_str(const eds_entry_list_t *list,
                                   const char *key)
{
    const eds_entry_t *e = eds_entry_list_get(list, key);
    return e != NULL ? e->value : NULL;
}

int eds_entry_list_get_int(const eds_entry_list_t *list, const char *key,
                           int64_t *out)
{
    const eds_entry_t *e = eds_entry_list_get(list, key);
    if (e == NULL) {
        return 0;
    }
    return eds_value_as_i64(&e->parsed, out);
}

/* ------------------------------------------------------------------ */
/* Object lookups                                                      */
/* ------------------------------------------------------------------ */
const eds_object_t *eds_find_object(const eds_document_t *doc, uint16_t index)
{
    size_t lo;
    size_t hi;

    if (doc == NULL || doc->objects == NULL) {
        return NULL;
    }
    /* Objects are sorted by index after parsing: binary search. */
    lo = 0;
    hi = doc->object_count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (doc->objects[mid].index == index) {
            return &doc->objects[mid];
        }
        if (doc->objects[mid].index < index) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return NULL;
}

const eds_subobject_t *eds_find_subobject(const eds_object_t *obj, uint8_t sub)
{
    size_t lo;
    size_t hi;

    if (obj == NULL || obj->subs == NULL) {
        return NULL;
    }
    lo = 0;
    hi = obj->sub_count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (obj->subs[mid].subindex == sub) {
            return &obj->subs[mid];
        }
        if (obj->subs[mid].subindex < sub) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return NULL;
}

const eds_subobject_t *eds_find_subobject_by_index(const eds_document_t *doc,
                                                   uint16_t index, uint8_t sub)
{
    return eds_find_subobject(eds_find_object(doc, index), sub);
}

/* ------------------------------------------------------------------ */
/* Name tables                                                         */
/* ------------------------------------------------------------------ */
const char *eds_object_type_name(int object_type)
{
    switch (object_type) {
    case EDS_OBJ_VAR:
        return "VAR";
    case EDS_OBJ_ARRAY:
        return "ARRAY";
    case EDS_OBJ_RECORD:
        return "RECORD";
    default:
        return "UNKNOWN";
    }
}

const char *eds_data_type_name(int data_type)
{
    switch (data_type) {
    case 0x0001:
        return "BOOLEAN";
    case 0x0002:
        return "INTEGER8";
    case 0x0003:
        return "INTEGER16";
    case 0x0004:
        return "INTEGER32";
    case 0x0005:
        return "UNSIGNED8";
    case 0x0006:
        return "UNSIGNED16";
    case 0x0007:
        return "UNSIGNED32";
    case 0x0008:
        return "REAL32";
    case 0x0009:
        return "VISIBLE_STRING";
    case 0x000A:
        return "OCTET_STRING";
    case 0x000B:
        return "UNICODE_STRING";
    case 0x000C:
        return "TIME_OF_DAY";
    case 0x000D:
        return "TIME_DIFFERENCE";
    case 0x000F:
        return "DOMAIN";
    case 0x0010:
        return "INTEGER24";
    case 0x0011:
        return "REAL64";
    case 0x0012:
        return "INTEGER40";
    case 0x0013:
        return "INTEGER48";
    case 0x0014:
        return "INTEGER56";
    case 0x0015:
        return "INTEGER64";
    case 0x0016:
        return "UNSIGNED24";
    case 0x0018:
        return "UNSIGNED40";
    case 0x0019:
        return "UNSIGNED48";
    case 0x001A:
        return "UNSIGNED56";
    case 0x001B:
        return "UNSIGNED64";
    default:
        return "UNKNOWN";
    }
}

const char *eds_access_type_name(eds_access_t access)
{
    switch (access) {
    case EDS_ACCESS_RO:
        return "ro";
    case EDS_ACCESS_WO:
        return "wo";
    case EDS_ACCESS_RW:
        return "rw";
    case EDS_ACCESS_CONST:
        return "const";
    case EDS_ACCESS_RWR:
        return "rwr";
    case EDS_ACCESS_RWW:
        return "rww";
    default:
        return "unknown";
    }
}

const char *eds_value_kind_name(eds_value_kind_t kind)
{
    switch (kind) {
    case EDS_VAL_INT:
        return "int";
    case EDS_VAL_UINT:
        return "uint";
    case EDS_VAL_FLOAT:
        return "float";
    case EDS_VAL_STRING:
        return "string";
    case EDS_VAL_EXPR:
        return "expr";
    default:
        return "none";
    }
}
