/*
 * eds_parse.c - EDS byte-stream parser.
 *
 * The parser is a single pass over the input lines.  Every section header
 * ([FileInfo], [1000], [1000sub1], ...) switches the "current sink"; every
 * key=value line is appended to that sink.  A post-processing step then
 * sorts the objects, fills the typed convenience views and builds the
 * index arrays for the Mandatory/Optional/Manufacturer object lists.
 */
#include "eds_internal.h"

#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* Line iteration                                                      */
/* ------------------------------------------------------------------ */
typedef struct {
    const char *p;
    const char *end;
    size_t      lineno;
} line_iter_t;

static int line_next(line_iter_t *it, const char **start, size_t *len)
{
    const char *s;
    const char *e;

    if (it->p >= it->end) {
        return 0;
    }
    s = it->p;
    e = s;
    /* A NUL byte terminates the line as well: it can only come from a
     * caller passing a length that includes the terminator. */
    while (e < it->end && *e != '\n' && *e != '\r' && *e != '\0') {
        ++e;
    }
    *start = s;
    *len = (size_t)(e - s);
    it->lineno++;
    if (e < it->end) {
        if (*e == '\r') {
            ++e;
            if (e < it->end && *e == '\n') {
                ++e;
            }
        } else {
            ++e;
        }
    }
    it->p = e;
    return 1;
}

static void span_trim(const char **s, size_t *n)
{
    while (*n > 0 && eds_is_space((unsigned char)(*s)[0])) {
        ++(*s);
        --(*n);
    }
    while (*n > 0 && eds_is_space((unsigned char)(*s)[*n - 1])) {
        --(*n);
    }
}

/* ------------------------------------------------------------------ */
/* Error helper                                                        */
/* ------------------------------------------------------------------ */
static eds_status_t fail(eds_error_t *err, eds_status_t code, size_t line,
                         const char *msg)
{
    if (err != NULL) {
        err->code = code;
        err->line = line;
        if (msg != NULL) {
            size_t n = strlen(msg);
            if (n >= sizeof(err->message)) {
                n = sizeof(err->message) - 1;
            }
            memcpy(err->message, msg, n);
            err->message[n] = '\0';
        } else {
            err->message[0] = '\0';
        }
    }
    return code;
}

/* ------------------------------------------------------------------ */
/* Typed convenience view                                              */
/* ------------------------------------------------------------------ */
typedef struct {
    char        *parameter_name;
    int          object_type;
    int          data_type;
    eds_access_t access_type;
    eds_value_t  default_value;
    int          pdo_mapping;
    int          has_pdo_mapping;
    int          sub_number;
    int          has_sub_number;
    eds_value_t  low_limit;
    int          has_low_limit;
    eds_value_t  high_limit;
    int          has_high_limit;
} common_t;

static eds_access_t parse_access(const char *s)
{
    if (s == NULL) {
        return EDS_ACCESS_UNKNOWN;
    }
    if (eds_str_ieq(s, "ro")) {
        return EDS_ACCESS_RO;
    }
    if (eds_str_ieq(s, "wo")) {
        return EDS_ACCESS_WO;
    }
    if (eds_str_ieq(s, "rw")) {
        return EDS_ACCESS_RW;
    }
    if (eds_str_ieq(s, "const")) {
        return EDS_ACCESS_CONST;
    }
    if (eds_str_ieq(s, "rwr")) {
        return EDS_ACCESS_RWR;
    }
    if (eds_str_ieq(s, "rww")) {
        return EDS_ACCESS_RWW;
    }
    return EDS_ACCESS_UNKNOWN;
}

static int common_fill(const eds_entry_list_t *list, common_t *c)
{
    const eds_entry_t *e;
    int64_t            iv;

    memset(c, 0, sizeof(*c));
    c->access_type = EDS_ACCESS_UNKNOWN;

    e = eds_entry_list_get(list, "ParameterName");
    if (e != NULL) {
        c->parameter_name = eds_xstrdup(e->value);
        if (c->parameter_name == NULL) {
            return 0;
        }
    }

    e = eds_entry_list_get(list, "ObjectType");
    if (e != NULL && eds_value_as_i64(&e->parsed, &iv)) {
        c->object_type = (int)iv;
    }

    e = eds_entry_list_get(list, "DataType");
    if (e != NULL && eds_value_as_i64(&e->parsed, &iv)) {
        c->data_type = (int)iv;
    }

    e = eds_entry_list_get(list, "AccessType");
    if (e != NULL) {
        c->access_type = parse_access(e->value);
    }

    e = eds_entry_list_get(list, "DefaultValue");
    if (e != NULL) {
        if (!eds_value_copy(&c->default_value, &e->parsed)) {
            return 0;
        }
    }

    e = eds_entry_list_get(list, "PDOMapping");
    if (e != NULL && eds_value_as_i64(&e->parsed, &iv)) {
        c->pdo_mapping = (int)iv;
        c->has_pdo_mapping = 1;
    }

    e = eds_entry_list_get(list, "SubNumber");
    if (e != NULL && eds_value_as_i64(&e->parsed, &iv)) {
        c->sub_number = (int)iv;
        c->has_sub_number = 1;
    }

    e = eds_entry_list_get(list, "LowLimit");
    if (e != NULL) {
        if (!eds_value_copy(&c->low_limit, &e->parsed)) {
            return 0;
        }
        c->has_low_limit = 1;
    }

    e = eds_entry_list_get(list, "HighLimit");
    if (e != NULL) {
        if (!eds_value_copy(&c->high_limit, &e->parsed)) {
            return 0;
        }
        c->has_high_limit = 1;
    }

    return 1;
}

static void common_clear(common_t *c)
{
    free(c->parameter_name);
    eds_value_clear(&c->default_value);
    eds_value_clear(&c->low_limit);
    eds_value_clear(&c->high_limit);
    memset(c, 0, sizeof(*c));
}

/* ------------------------------------------------------------------ */
/* Container helpers                                                   */
/* ------------------------------------------------------------------ */
static eds_object_t *find_or_add_object(eds_document_t *doc, uint16_t index)
{
    size_t        i;
    eds_object_t *o;

    for (i = 0; i < doc->object_count; ++i) {
        if (doc->objects[i].index == index) {
            return &doc->objects[i];
        }
    }
    if (!eds_grow((void **)&doc->objects, &doc->object_cap,
                  doc->object_count + 1, sizeof(*doc->objects))) {
        return NULL;
    }
    o = &doc->objects[doc->object_count++];
    memset(o, 0, sizeof(*o));
    o->index = index;
    return o;
}

static eds_subobject_t *find_or_add_sub(eds_object_t *obj, uint8_t sub)
{
    size_t           i;
    eds_subobject_t *s;

    for (i = 0; i < obj->sub_count; ++i) {
        if (obj->subs[i].subindex == sub) {
            return &obj->subs[i];
        }
    }
    if (!eds_grow((void **)&obj->subs, &obj->sub_cap, obj->sub_count + 1,
                  sizeof(*obj->subs))) {
        return NULL;
    }
    s = &obj->subs[obj->sub_count++];
    memset(s, 0, sizeof(*s));
    s->subindex = sub;
    return s;
}

static eds_extra_section_t *find_or_add_extra(eds_document_t *doc,
                                              const char      *name)
{
    size_t               i;
    eds_extra_section_t *x;

    for (i = 0; i < doc->extra_count; ++i) {
        if (eds_str_ieq(doc->extra_sections[i].name, name)) {
            return &doc->extra_sections[i];
        }
    }
    if (!eds_grow((void **)&doc->extra_sections, &doc->extra_cap,
                  doc->extra_count + 1, sizeof(*doc->extra_sections))) {
        return NULL;
    }
    x = &doc->extra_sections[doc->extra_count++];
    memset(x, 0, sizeof(*x));
    x->name = eds_xstrdup(name);
    if (x->name == NULL) {
        doc->extra_count--;
        return NULL;
    }
    return x;
}

/* Append a continuation line to the previous entry's value. */
static int entry_append_continuation(eds_entry_list_t *list, const char *text)
{
    eds_entry_t *e;
    size_t       oldlen;
    size_t       addlen;
    char        *nv;

    if (list == NULL || list->count == 0 || text == NULL) {
        return 0;
    }
    e = &list->items[list->count - 1];
    oldlen = strlen(e->value);
    addlen = strlen(text);
    nv = (char *)eds_xmalloc(oldlen + 1 + addlen + 1);
    if (nv == NULL) {
        return 0;
    }
    memcpy(nv, e->value, oldlen);
    nv[oldlen] = ' ';
    memcpy(nv + oldlen + 1, text, addlen + 1);
    free(e->value);
    e->value = nv;
    eds_value_clear(&e->parsed);
    return eds_value_parse(e->value, &e->parsed);
}

/* ------------------------------------------------------------------ */
/* Post-processing                                                     */
/* ------------------------------------------------------------------ */
static int cmp_object(const void *a, const void *b)
{
    const eds_object_t *x = (const eds_object_t *)a;
    const eds_object_t *y = (const eds_object_t *)b;

    if (x->index < y->index) {
        return -1;
    }
    if (x->index > y->index) {
        return 1;
    }
    return 0;
}

static int cmp_sub(const void *a, const void *b)
{
    const eds_subobject_t *x = (const eds_subobject_t *)a;
    const eds_subobject_t *y = (const eds_subobject_t *)b;

    if (x->subindex < y->subindex) {
        return -1;
    }
    if (x->subindex > y->subindex) {
        return 1;
    }
    return 0;
}

static int key_is_number(const char *key)
{
    if (key == NULL || *key == '\0') {
        return 0;
    }
    for (; *key != '\0'; ++key) {
        if (*key < '0' || *key > '9') {
            return 0;
        }
    }
    return 1;
}

static int build_index_array(const eds_entry_list_t *list, uint16_t **out,
                             size_t *out_count)
{
    size_t    i;
    size_t    cap = 0;
    size_t    count = 0;
    uint16_t *arr = NULL;

    for (i = 0; i < list->count; ++i) {
        const eds_entry_t *e = &list->items[i];
        uint64_t           v;

        if (!key_is_number(e->key)) {
            continue;
        }
        if (!eds_value_as_u64(&e->parsed, &v)) {
            continue;
        }
        if (v > 0xFFFFu) {
            continue;
        }
        if (!eds_grow((void **)&arr, &cap, count + 1, sizeof(*arr))) {
            free(arr);
            return 0;
        }
        arr[count++] = (uint16_t)v;
    }
    *out = arr;
    *out_count = count;
    return 1;
}

static int build_comment_lines(eds_document_t *doc)
{
    const eds_entry_t *e;
    int64_t            n = 0;
    size_t             i;
    size_t             count = 0;
    char             **lines;

    e = eds_entry_list_get(&doc->comments, "Lines");
    if (e == NULL || !eds_value_as_i64(&e->parsed, &n) || n <= 0) {
        return 1;
    }
    if (n > 100000) {
        n = 100000;
    }
    lines = (char **)eds_xcalloc((size_t)n, sizeof(*lines));
    if (lines == NULL) {
        return 0;
    }
    for (i = 0; i < (size_t)n; ++i) {
        char key[32];
        int  k = snprintf(key, sizeof(key), "Line%u", (unsigned)(i + 1));
        if (k <= 0) {
            continue;
        }
        e = eds_entry_list_get(&doc->comments, key);
        if (e != NULL) {
            lines[count] = eds_xstrdup(e->value);
            if (lines[count] == NULL) {
                size_t j;
                for (j = 0; j < count; ++j) {
                    free(lines[j]);
                }
                free(lines);
                return 0;
            }
            count++;
        }
    }
    doc->comment_lines = lines;
    doc->comment_line_count = count;
    return 1;
}

static int post_process(eds_document_t *doc)
{
    size_t i;

    if (doc->object_count > 1) {
        qsort(doc->objects, doc->object_count, sizeof(*doc->objects),
              cmp_object);
    }

    for (i = 0; i < doc->object_count; ++i) {
        eds_object_t *o = &doc->objects[i];
        common_t      c;
        size_t        j;

        if (o->sub_count > 1) {
            qsort(o->subs, o->sub_count, sizeof(*o->subs), cmp_sub);
        }
        if (!common_fill(&o->entries, &c)) {
            common_clear(&c);
            return 0;
        }
        o->parameter_name = c.parameter_name;
        o->object_type = c.object_type;
        o->data_type = c.data_type;
        o->access_type = c.access_type;
        o->default_value = c.default_value;
        o->pdo_mapping = c.pdo_mapping;
        o->has_pdo_mapping = c.has_pdo_mapping;
        o->sub_number = c.sub_number;
        o->has_sub_number = c.has_sub_number;
        o->low_limit = c.low_limit;
        o->has_low_limit = c.has_low_limit;
        o->high_limit = c.high_limit;
        o->has_high_limit = c.has_high_limit;

        for (j = 0; j < o->sub_count; ++j) {
            eds_subobject_t *s = &o->subs[j];
            common_t         sc;

            if (!common_fill(&s->entries, &sc)) {
                common_clear(&sc);
                return 0;
            }
            s->parameter_name = sc.parameter_name;
            s->object_type = sc.object_type;
            s->data_type = sc.data_type;
            s->access_type = sc.access_type;
            s->default_value = sc.default_value;
            s->pdo_mapping = sc.pdo_mapping;
            s->has_pdo_mapping = sc.has_pdo_mapping;
            s->low_limit = sc.low_limit;
            s->has_low_limit = sc.has_low_limit;
            s->high_limit = sc.high_limit;
            s->has_high_limit = sc.has_high_limit;
        }
    }

    if (!build_index_array(&doc->mandatory_objects, &doc->mandatory_indices,
                           &doc->mandatory_count)) {
        return 0;
    }
    if (!build_index_array(&doc->optional_objects, &doc->optional_indices,
                           &doc->optional_count)) {
        return 0;
    }
    if (!build_index_array(&doc->manufacturer_objects,
                           &doc->manufacturer_indices,
                           &doc->manufacturer_count)) {
        return 0;
    }
    if (!build_comment_lines(doc)) {
        return 0;
    }
    return 1;
}

/* ------------------------------------------------------------------ */
/* Public entry points                                                 */
/* ------------------------------------------------------------------ */
eds_status_t eds_parse(const void *data, size_t len, eds_document_t **out,
                       eds_error_t *err)
{
    const char             *base;
    line_iter_t             it;
    eds_document_t         *doc;
    eds_entry_list_t       *cur_list = NULL;
    eds_object_t           *cur_obj = NULL;
    eds_subobject_t        *cur_sub = NULL;
    eds_extra_section_t    *cur_extra = NULL;
    size_t                  sections_seen = 0;
    eds_status_t            st = EDS_OK;

    if (err != NULL) {
        memset(err, 0, sizeof(*err));
    }
    if (out != NULL) {
        *out = NULL;
    }
    if (data == NULL || len == 0) {
        return fail(err, EDS_ERR_EMPTY, 0, "empty input");
    }

    doc = (eds_document_t *)eds_xcalloc(1, sizeof(*doc));
    if (doc == NULL) {
        return fail(err, EDS_ERR_NOMEM, 0, "out of memory");
    }

    base = (const char *)data;
    /* Skip a UTF-8 BOM if present. */
    if (len >= 3 && (unsigned char)base[0] == 0xEF &&
        (unsigned char)base[1] == 0xBB && (unsigned char)base[2] == 0xBF) {
        base += 3;
        len -= 3;
    }

    it.p = base;
    it.end = base + len;
    it.lineno = 0;

    for (;;) {
        const char *s;
        size_t      n;
        const char *eq;

        if (!line_next(&it, &s, &n)) {
            break;
        }
        span_trim(&s, &n);
        if (n == 0) {
            continue;
        }
        if (s[0] == ';') {
            continue; /* whole-line comment */
        }

        if (s[0] == '[' && s[n - 1] == ']') {
            char            *name;
            eds_section_id_t id;

            name = eds_xstrndup(s + 1, n - 2);
            if (name == NULL) {
                st = fail(err, EDS_ERR_NOMEM, it.lineno, "out of memory");
                goto done;
            }
            eds_classify_section(name, &id);
            sections_seen++;

            cur_obj = NULL;
            cur_sub = NULL;
            cur_extra = NULL;

            switch (id.kind) {
            case EDS_SEC_FILE_INFO:
                cur_list = &doc->file_info;
                break;
            case EDS_SEC_DEVICE_INFO:
                cur_list = &doc->device_info;
                break;
            case EDS_SEC_DUMMY_USAGE:
                cur_list = &doc->dummy_usage;
                break;
            case EDS_SEC_COMMENTS:
                cur_list = &doc->comments;
                break;
            case EDS_SEC_MANDATORY:
                cur_list = &doc->mandatory_objects;
                break;
            case EDS_SEC_OPTIONAL:
                cur_list = &doc->optional_objects;
                break;
            case EDS_SEC_MANUFACTURER:
                cur_list = &doc->manufacturer_objects;
                break;
            case EDS_SEC_OBJECT:
                cur_obj = find_or_add_object(doc, id.index);
                if (cur_obj == NULL) {
                    free(name);
                    st = fail(err, EDS_ERR_NOMEM, it.lineno, "out of memory");
                    goto done;
                }
                cur_list = &cur_obj->entries;
                break;
            case EDS_SEC_SUBOBJECT:
                cur_obj = find_or_add_object(doc, id.index);
                if (cur_obj == NULL) {
                    free(name);
                    st = fail(err, EDS_ERR_NOMEM, it.lineno, "out of memory");
                    goto done;
                }
                cur_sub = find_or_add_sub(cur_obj, id.subindex);
                if (cur_sub == NULL) {
                    free(name);
                    st = fail(err, EDS_ERR_NOMEM, it.lineno, "out of memory");
                    goto done;
                }
                cur_list = &cur_sub->entries;
                break;
            default:
                cur_extra = find_or_add_extra(doc, name);
                if (cur_extra == NULL) {
                    free(name);
                    st = fail(err, EDS_ERR_NOMEM, it.lineno, "out of memory");
                    goto done;
                }
                cur_list = &cur_extra->entries;
                break;
            }
            free(name);
            continue;
        }

        eq = (const char *)memchr(s, '=', n);
        if (eq == NULL) {
            /* Continuation of the previous value. */
            char *text = eds_xstrndup(s, n);
            int   ok;

            if (text == NULL) {
                st = fail(err, EDS_ERR_NOMEM, it.lineno, "out of memory");
                goto done;
            }
            ok = entry_append_continuation(cur_list, text);
            free(text);
            if (!ok) {
                st = fail(err, EDS_ERR_SYNTAX, it.lineno,
                          "line is neither a section, a key/value pair nor a "
                          "continuation");
                goto done;
            }
            continue;
        }

        if (cur_list == NULL) {
            st = fail(err, EDS_ERR_NO_SECTION, it.lineno,
                      "key/value pair outside of any section");
            goto done;
        }

        {
            size_t klen = (size_t)(eq - s);
            size_t vlen = n - klen - 1;
            char  *kraw = eds_xstrndup(s, klen);
            char  *vraw = eds_xstrndup(eq + 1, vlen);
            char  *k;
            char  *v;
            int    ok;

            if (kraw == NULL || vraw == NULL) {
                free(kraw);
                free(vraw);
                st = fail(err, EDS_ERR_NOMEM, it.lineno, "out of memory");
                goto done;
            }
            k = eds_str_trim(kraw);
            v = eds_str_trim(vraw);
            if (*k == '\0') {
                free(kraw);
                free(vraw);
                st = fail(err, EDS_ERR_SYNTAX, it.lineno, "empty key");
                goto done;
            }
            ok = eds_entry_list_push(cur_list, k, v);
            free(kraw);
            free(vraw);
            if (!ok) {
                st = fail(err, EDS_ERR_NOMEM, it.lineno, "out of memory");
                goto done;
            }
        }
    }

    if (sections_seen == 0) {
        st = fail(err, EDS_ERR_EMPTY, 0, "no sections found");
        goto done;
    }

    if (!post_process(doc)) {
        st = fail(err, EDS_ERR_NOMEM, 0, "out of memory");
        goto done;
    }

    if (out != NULL) {
        *out = doc;
        doc = NULL;
    }

done:
    if (doc != NULL) {
        eds_document_free(doc);
    }
    return st;
}

eds_status_t eds_parse_file(const char *path, eds_document_t **out,
                            eds_error_t *err)
{
    FILE        *fp;
    long         sz;
    char        *buf;
    size_t       got;
    eds_status_t st;

    if (out != NULL) {
        *out = NULL;
    }
    if (path == NULL) {
        return fail(err, EDS_ERR_IO, 0, "null path");
    }
    fp = fopen(path, "rb");
    if (fp == NULL) {
        return fail(err, EDS_ERR_IO, 0, "cannot open file");
    }
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return fail(err, EDS_ERR_IO, 0, "cannot seek file");
    }
    sz = ftell(fp);
    if (sz < 0) {
        fclose(fp);
        return fail(err, EDS_ERR_IO, 0, "cannot determine file size");
    }
    if (fseek(fp, 0, SEEK_SET) != 0) {
        fclose(fp);
        return fail(err, EDS_ERR_IO, 0, "cannot rewind file");
    }
    buf = (char *)eds_xmalloc((size_t)sz + 1);
    if (buf == NULL) {
        fclose(fp);
        return fail(err, EDS_ERR_NOMEM, 0, "out of memory");
    }
    got = fread(buf, 1, (size_t)sz, fp);
    fclose(fp);
    if (got != (size_t)sz) {
        free(buf);
        return fail(err, EDS_ERR_IO, 0, "short read");
    }
    st = eds_parse(buf, got, out, err);
    free(buf);
    return st;
}
