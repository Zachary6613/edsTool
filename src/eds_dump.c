/*
 * eds_dump.c - text and JSON exporters.
 */
#include "eds_internal.h"

#include <inttypes.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* Shared helpers                                                      */
/* ------------------------------------------------------------------ */
static void print_value_text(const eds_value_t *v, FILE *fp)
{
    switch (v->kind) {
    case EDS_VAL_INT:
        fprintf(fp, "%" PRId64, v->i64);
        break;
    case EDS_VAL_UINT:
        fprintf(fp, "%" PRIu64, v->u64);
        break;
    case EDS_VAL_FLOAT:
        fprintf(fp, "%g", v->f64);
        break;
    case EDS_VAL_STRING:
        fputs(v->str != NULL ? v->str : "", fp);
        break;
    case EDS_VAL_EXPR:
        if (v->expr_uses_nodeid) {
            fprintf(fp, "$NODEID+0x%" PRIX64, v->expr_offset);
        } else {
            fprintf(fp, "0x%" PRIX64, v->expr_offset);
        }
        break;
    default:
        break;
    }
}

static void json_escape(const char *s, FILE *fp)
{
    const unsigned char *p = (const unsigned char *)s;

    fputc('"', fp);
    if (p != NULL) {
        for (; *p != '\0'; ++p) {
            switch (*p) {
            case '"':
                fputs("\\\"", fp);
                break;
            case '\\':
                fputs("\\\\", fp);
                break;
            case '\b':
                fputs("\\b", fp);
                break;
            case '\f':
                fputs("\\f", fp);
                break;
            case '\n':
                fputs("\\n", fp);
                break;
            case '\r':
                fputs("\\r", fp);
                break;
            case '\t':
                fputs("\\t", fp);
                break;
            default:
                if (*p < 0x20) {
                    fprintf(fp, "\\u%04x", (unsigned)*p);
                } else {
                    fputc((int)*p, fp);
                }
                break;
            }
        }
    }
    fputc('"', fp);
}

static void json_value(const eds_value_t *v, FILE *fp)
{
    switch (v->kind) {
    case EDS_VAL_INT:
        fprintf(fp, "%" PRId64, v->i64);
        break;
    case EDS_VAL_UINT:
        fprintf(fp, "%" PRIu64, v->u64);
        break;
    case EDS_VAL_FLOAT:
        fprintf(fp, "%.17g", v->f64);
        break;
    case EDS_VAL_STRING:
        json_escape(v->str != NULL ? v->str : "", fp);
        break;
    case EDS_VAL_EXPR:
        fputc('{', fp);
        fputs("\"kind\":\"expr\",\"uses_nodeid\":", fp);
        fputs(v->expr_uses_nodeid ? "true" : "false", fp);
        fprintf(fp, ",\"offset\":%" PRIu64, v->expr_offset);
        fputc('}', fp);
        break;
    default:
        fputs("null", fp);
        break;
    }
}

/* ------------------------------------------------------------------ */
/* Text dump                                                           */
/* ------------------------------------------------------------------ */
static void dump_entries_text(const eds_entry_list_t *list, FILE *fp)
{
    size_t i;

    for (i = 0; i < list->count; ++i) {
        fprintf(fp, "  %s = %s\n", list->items[i].key, list->items[i].value);
    }
}

static void dump_section_text(const char *name, const eds_entry_list_t *list,
                              FILE *fp)
{
    if (list->count == 0) {
        return;
    }
    fprintf(fp, "[%s]\n", name);
    dump_entries_text(list, fp);
    fputc('\n', fp);
}

static void dump_sub_text(const eds_subobject_t *s, FILE *fp)
{
    fprintf(fp, "  sub%u:\n", (unsigned)s->subindex);
    if (s->parameter_name != NULL) {
        fprintf(fp, "    name        = %s\n", s->parameter_name);
    }
    fprintf(fp, "    object_type = %s (0x%X)\n",
            eds_object_type_name(s->object_type), (unsigned)s->object_type);
    fprintf(fp, "    data_type   = %s (0x%04X)\n",
            eds_data_type_name(s->data_type), (unsigned)s->data_type);
    fprintf(fp, "    access      = %s\n", eds_access_type_name(s->access_type));
    if (s->default_value.kind != EDS_VAL_NONE) {
        fputs("    default     = ", fp);
        print_value_text(&s->default_value, fp);
        fputc('\n', fp);
    }
    if (s->has_pdo_mapping) {
        fprintf(fp, "    pdo_mapping = %d\n", s->pdo_mapping);
    }
    if (s->has_low_limit) {
        fputs("    low_limit   = ", fp);
        print_value_text(&s->low_limit, fp);
        fputc('\n', fp);
    }
    if (s->has_high_limit) {
        fputs("    high_limit  = ", fp);
        print_value_text(&s->high_limit, fp);
        fputc('\n', fp);
    }
}

void eds_dump_text(const eds_document_t *doc, FILE *fp)
{
    size_t i;

    if (doc == NULL || fp == NULL) {
        return;
    }

    dump_section_text("FileInfo", &doc->file_info, fp);
    dump_section_text("DeviceInfo", &doc->device_info, fp);
    dump_section_text("DummyUsage", &doc->dummy_usage, fp);
    dump_section_text("Comments", &doc->comments, fp);
    dump_section_text("MandatoryObjects", &doc->mandatory_objects, fp);
    dump_section_text("OptionalObjects", &doc->optional_objects, fp);
    dump_section_text("ManufacturerObjects", &doc->manufacturer_objects, fp);

    fprintf(fp, "== %u objects ==\n\n", (unsigned)doc->object_count);
    for (i = 0; i < doc->object_count; ++i) {
        const eds_object_t *o = &doc->objects[i];
        size_t              j;

        fprintf(fp, "[%04X] %s\n", (unsigned)o->index,
                o->parameter_name != NULL ? o->parameter_name : "");
        fprintf(fp, "  object_type = %s (0x%X)\n",
                eds_object_type_name(o->object_type), (unsigned)o->object_type);
        if (o->data_type != 0) {
            fprintf(fp, "  data_type   = %s (0x%04X)\n",
                    eds_data_type_name(o->data_type), (unsigned)o->data_type);
        }
        if (o->access_type != EDS_ACCESS_UNKNOWN) {
            fprintf(fp, "  access      = %s\n",
                    eds_access_type_name(o->access_type));
        }
        if (o->default_value.kind != EDS_VAL_NONE) {
            fputs("  default     = ", fp);
            print_value_text(&o->default_value, fp);
            fputc('\n', fp);
        }
        if (o->has_pdo_mapping) {
            fprintf(fp, "  pdo_mapping = %d\n", o->pdo_mapping);
        }
        if (o->has_sub_number) {
            fprintf(fp, "  sub_number  = %d\n", o->sub_number);
        }
        if (o->has_low_limit) {
            fputs("  low_limit   = ", fp);
            print_value_text(&o->low_limit, fp);
            fputc('\n', fp);
        }
        if (o->has_high_limit) {
            fputs("  high_limit  = ", fp);
            print_value_text(&o->high_limit, fp);
            fputc('\n', fp);
        }
        for (j = 0; j < o->sub_count; ++j) {
            dump_sub_text(&o->subs[j], fp);
        }
        fputc('\n', fp);
    }

    for (i = 0; i < doc->extra_count; ++i) {
        dump_section_text(doc->extra_sections[i].name,
                          &doc->extra_sections[i].entries, fp);
    }
}

/* ------------------------------------------------------------------ */
/* JSON dump                                                           */
/* ------------------------------------------------------------------ */
static void json_entries(const eds_entry_list_t *list, FILE *fp,
                         const char *indent)
{
    size_t i;

    fputs("{\n", fp);
    for (i = 0; i < list->count; ++i) {
        const eds_entry_t *e = &list->items[i];
        fprintf(fp, "%s  ", indent);
        json_escape(e->key, fp);
        fputs(": {\"raw\": ", fp);
        json_escape(e->value, fp);
        fputs(", \"parsed\": ", fp);
        json_value(&e->parsed, fp);
        fputs("}", fp);
        if (i + 1 < list->count) {
            fputc(',', fp);
        }
        fputc('\n', fp);
    }
    fprintf(fp, "%s}", indent);
}

static void json_entries_flat(const eds_entry_list_t *list, FILE *fp,
                              const char *indent)
{
    size_t i;

    fputs("{\n", fp);
    for (i = 0; i < list->count; ++i) {
        const eds_entry_t *e = &list->items[i];
        fprintf(fp, "%s  ", indent);
        json_escape(e->key, fp);
        fputs(": ", fp);
        json_escape(e->value, fp);
        if (i + 1 < list->count) {
            fputc(',', fp);
        }
        fputc('\n', fp);
    }
    fprintf(fp, "%s}", indent);
}

static void json_index_array(const uint16_t *arr, size_t count, FILE *fp,
                             const char *indent)
{
    size_t i;

    fputs("[", fp);
    for (i = 0; i < count; ++i) {
        if (i != 0) {
            fputs(", ", fp);
        }
        fprintf(fp, "\"0x%04X\"", (unsigned)arr[i]);
    }
    fputs("]", fp);
    (void)indent;
}

static void json_sub(const eds_subobject_t *s, FILE *fp, const char *indent)
{
    fprintf(fp, "%s{\n", indent);
    fprintf(fp, "%s  \"subindex\": %u,\n", indent, (unsigned)s->subindex);
    fprintf(fp, "%s  \"parameter_name\": ", indent);
    json_escape(s->parameter_name != NULL ? s->parameter_name : "", fp);
    fprintf(fp, ",\n%s  \"object_type\": %d,\n", indent, s->object_type);
    fprintf(fp, "%s  \"object_type_name\": ", indent);
    json_escape(eds_object_type_name(s->object_type), fp);
    fprintf(fp, ",\n%s  \"data_type\": %d,\n", indent, s->data_type);
    fprintf(fp, "%s  \"data_type_name\": ", indent);
    json_escape(eds_data_type_name(s->data_type), fp);
    fprintf(fp, ",\n%s  \"access_type\": ", indent);
    json_escape(eds_access_type_name(s->access_type), fp);
    fprintf(fp, ",\n%s  \"default_value\": ", indent);
    json_value(&s->default_value, fp);
    fprintf(fp, ",\n%s  \"pdo_mapping\": ", indent);
    if (s->has_pdo_mapping) {
        fprintf(fp, "%d", s->pdo_mapping);
    } else {
        fputs("null", fp);
    }
    fprintf(fp, ",\n%s  \"low_limit\": ", indent);
    if (s->has_low_limit) {
        json_value(&s->low_limit, fp);
    } else {
        fputs("null", fp);
    }
    fprintf(fp, ",\n%s  \"high_limit\": ", indent);
    if (s->has_high_limit) {
        json_value(&s->high_limit, fp);
    } else {
        fputs("null", fp);
    }
    fprintf(fp, ",\n%s  \"entries\": ", indent);
    json_entries(&s->entries, fp, indent);
    fprintf(fp, "\n%s}", indent);
}

void eds_dump_json(const eds_document_t *doc, FILE *fp)
{
    size_t i;

    if (doc == NULL || fp == NULL) {
        return;
    }

    fputs("{\n", fp);

    fputs("  \"file_info\": ", fp);
    json_entries_flat(&doc->file_info, fp, "  ");
    fputs(",\n  \"device_info\": ", fp);
    json_entries_flat(&doc->device_info, fp, "  ");
    fputs(",\n  \"dummy_usage\": ", fp);
    json_entries_flat(&doc->dummy_usage, fp, "  ");

    fputs(",\n  \"comments\": {\n    \"entries\": ", fp);
    json_entries_flat(&doc->comments, fp, "    ");
    fputs(",\n    \"lines\": [", fp);
    for (i = 0; i < doc->comment_line_count; ++i) {
        if (i != 0) {
            fputs(", ", fp);
        }
        json_escape(doc->comment_lines[i], fp);
    }
    fputs("]\n  }", fp);

    fputs(",\n  \"mandatory_objects\": ", fp);
    json_index_array(doc->mandatory_indices, doc->mandatory_count, fp, "  ");
    fputs(",\n  \"optional_objects\": ", fp);
    json_index_array(doc->optional_indices, doc->optional_count, fp, "  ");
    fputs(",\n  \"manufacturer_objects\": ", fp);
    json_index_array(doc->manufacturer_indices, doc->manufacturer_count, fp,
                     "  ");

    fputs(",\n  \"objects\": [\n", fp);
    for (i = 0; i < doc->object_count; ++i) {
        const eds_object_t *o = &doc->objects[i];
        size_t              j;

        fputs("    {\n", fp);
        fprintf(fp, "      \"index\": \"0x%04X\",\n", (unsigned)o->index);
        fprintf(fp, "      \"parameter_name\": ");
        json_escape(o->parameter_name != NULL ? o->parameter_name : "", fp);
        fprintf(fp, ",\n      \"object_type\": %d,\n", o->object_type);
        fprintf(fp, "      \"object_type_name\": ");
        json_escape(eds_object_type_name(o->object_type), fp);
        fprintf(fp, ",\n      \"data_type\": %d,\n", o->data_type);
        fprintf(fp, "      \"data_type_name\": ");
        json_escape(eds_data_type_name(o->data_type), fp);
        fprintf(fp, ",\n      \"access_type\": ");
        json_escape(eds_access_type_name(o->access_type), fp);
        fprintf(fp, ",\n      \"default_value\": ");
        json_value(&o->default_value, fp);
        fprintf(fp, ",\n      \"pdo_mapping\": ");
        if (o->has_pdo_mapping) {
            fprintf(fp, "%d", o->pdo_mapping);
        } else {
            fputs("null", fp);
        }
        fprintf(fp, ",\n      \"sub_number\": ");
        if (o->has_sub_number) {
            fprintf(fp, "%d", o->sub_number);
        } else {
            fputs("null", fp);
        }
        fprintf(fp, ",\n      \"low_limit\": ");
        if (o->has_low_limit) {
            json_value(&o->low_limit, fp);
        } else {
            fputs("null", fp);
        }
        fprintf(fp, ",\n      \"high_limit\": ");
        if (o->has_high_limit) {
            json_value(&o->high_limit, fp);
        } else {
            fputs("null", fp);
        }
        fprintf(fp, ",\n      \"entries\": ");
        json_entries(&o->entries, fp, "      ");
        fputs(",\n      \"subobjects\": [", fp);
        if (o->sub_count > 0) {
            fputc('\n', fp);
        }
        for (j = 0; j < o->sub_count; ++j) {
            json_sub(&o->subs[j], fp, "        ");
            if (j + 1 < o->sub_count) {
                fputc(',', fp);
            }
            fputc('\n', fp);
        }
        fputs("      ]\n    }", fp);
        if (i + 1 < doc->object_count) {
            fputc(',', fp);
        }
        fputc('\n', fp);
    }
    fputs("  ]", fp);

    if (doc->extra_count > 0) {
        fputs(",\n  \"extra_sections\": {\n", fp);
        for (i = 0; i < doc->extra_count; ++i) {
            fputs("    ", fp);
            json_escape(doc->extra_sections[i].name, fp);
            fputs(": ", fp);
            json_entries_flat(&doc->extra_sections[i].entries, fp, "    ");
            if (i + 1 < doc->extra_count) {
                fputc(',', fp);
            }
            fputc('\n', fp);
        }
        fputs("  }", fp);
    }

    fputs("\n}\n", fp);
}
