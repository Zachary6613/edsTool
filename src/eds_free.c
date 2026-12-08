/*
 * eds_free.c - release a parsed document.
 */
#include "eds_internal.h"

#include <stdlib.h>
#include <string.h>

static void subobject_free(eds_subobject_t *s)
{
    if (s == NULL) {
        return;
    }
    free(s->parameter_name);
    eds_value_clear(&s->default_value);
    eds_value_clear(&s->low_limit);
    eds_value_clear(&s->high_limit);
    eds_entry_list_free(&s->entries);
    memset(s, 0, sizeof(*s));
}

static void object_free(eds_object_t *o)
{
    size_t i;

    if (o == NULL) {
        return;
    }
    free(o->parameter_name);
    eds_value_clear(&o->default_value);
    eds_value_clear(&o->low_limit);
    eds_value_clear(&o->high_limit);
    eds_entry_list_free(&o->entries);
    for (i = 0; i < o->sub_count; ++i) {
        subobject_free(&o->subs[i]);
    }
    free(o->subs);
    memset(o, 0, sizeof(*o));
}

void eds_document_free(eds_document_t *doc)
{
    size_t i;

    if (doc == NULL) {
        return;
    }

    eds_entry_list_free(&doc->file_info);
    eds_entry_list_free(&doc->device_info);
    eds_entry_list_free(&doc->dummy_usage);
    eds_entry_list_free(&doc->comments);
    eds_entry_list_free(&doc->mandatory_objects);
    eds_entry_list_free(&doc->optional_objects);
    eds_entry_list_free(&doc->manufacturer_objects);

    for (i = 0; i < doc->comment_line_count; ++i) {
        free(doc->comment_lines[i]);
    }
    free(doc->comment_lines);

    free(doc->mandatory_indices);
    free(doc->optional_indices);
    free(doc->manufacturer_indices);

    for (i = 0; i < doc->object_count; ++i) {
        object_free(&doc->objects[i]);
    }
    free(doc->objects);

    for (i = 0; i < doc->extra_count; ++i) {
        free(doc->extra_sections[i].name);
        eds_entry_list_free(&doc->extra_sections[i].entries);
    }
    free(doc->extra_sections);

    free(doc);
}
