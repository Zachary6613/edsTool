/*
 * eds_util.c - memory, string, numeric and value helpers.
 */
#include "eds_internal.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* Memory                                                              */
/* ------------------------------------------------------------------ */
void *eds_xmalloc(size_t n)
{
    if (n == 0) {
        n = 1;
    }
    return malloc(n);
}

void *eds_xcalloc(size_t n, size_t sz)
{
    if (n == 0 || sz == 0) {
        n = 1;
        sz = 1;
    }
    return calloc(n, sz);
}

void *eds_xrealloc(void *p, size_t n)
{
    if (n == 0) {
        n = 1;
    }
    return realloc(p, n);
}

char *eds_xstrdup(const char *s)
{
    size_t n;
    char  *p;

    if (s == NULL) {
        return NULL;
    }
    n = strlen(s);
    p = (char *)eds_xmalloc(n + 1);
    if (p != NULL) {
        memcpy(p, s, n + 1);
    }
    return p;
}

char *eds_xstrndup(const char *s, size_t n)
{
    char *p;

    if (s == NULL) {
        return NULL;
    }
    p = (char *)eds_xmalloc(n + 1);
    if (p != NULL) {
        memcpy(p, s, n);
        p[n] = '\0';
    }
    return p;
}

int eds_grow(void **arr, size_t *cap, size_t need, size_t elem_size)
{
    size_t newcap;
    void  *p;

    if (need <= *cap) {
        return 1;
    }
    newcap = (*cap == 0) ? 8u : *cap;
    while (newcap < need) {
        if (newcap > (SIZE_MAX / 2u)) {
            return 0;
        }
        newcap *= 2u;
    }
    if (elem_size != 0 && newcap > (SIZE_MAX / elem_size)) {
        return 0;
    }
    p = eds_xrealloc(*arr, newcap * elem_size);
    if (p == NULL) {
        return 0;
    }
    *arr = p;
    *cap = newcap;
    return 1;
}

/* ------------------------------------------------------------------ */
/* Strings                                                             */
/* ------------------------------------------------------------------ */
int eds_is_space(int c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f' ||
           c == '\v';
}

int eds_is_hex(int c)
{
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
           (c >= 'A' && c <= 'F');
}

int eds_hex_val(int c)
{
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

static int eds_lower(int c)
{
    if (c >= 'A' && c <= 'Z') {
        return c - 'A' + 'a';
    }
    return c;
}

int eds_str_ieq(const char *a, const char *b)
{
    if (a == NULL || b == NULL) {
        return a == b;
    }
    while (*a != '\0' && *b != '\0') {
        if (eds_lower((unsigned char)*a) != eds_lower((unsigned char)*b)) {
            return 0;
        }
        ++a;
        ++b;
    }
    return *a == '\0' && *b == '\0';
}

int eds_str_ieq_n(const char *a, const char *b, size_t n)
{
    size_t i;

    if (a == NULL || b == NULL) {
        return 0;
    }
    for (i = 0; i < n; ++i) {
        if (a[i] == '\0' || b[i] == '\0') {
            return a[i] == b[i];
        }
        if (eds_lower((unsigned char)a[i]) != eds_lower((unsigned char)b[i])) {
            return 0;
        }
    }
    return 1;
}

char *eds_str_trim(char *s)
{
    char *end;

    if (s == NULL) {
        return NULL;
    }
    while (*s != '\0' && eds_is_space((unsigned char)*s)) {
        ++s;
    }
    end = s + strlen(s);
    while (end > s && eds_is_space((unsigned char)end[-1])) {
        --end;
    }
    *end = '\0';
    return s;
}

void eds_str_upper(char *s)
{
    if (s == NULL) {
        return;
    }
    for (; *s != '\0'; ++s) {
        if (*s >= 'a' && *s <= 'z') {
            *s = (char)(*s - 'a' + 'A');
        }
    }
}

/* ------------------------------------------------------------------ */
/* Numbers                                                             */
/* ------------------------------------------------------------------ */
int eds_parse_i64(const char *s, int64_t *out)
{
    char     *end = NULL;
    long long v;

    if (s == NULL || *s == '\0') {
        return 0;
    }
    errno = 0;
    v = strtoll(s, &end, 10);
    if (errno != 0 || end == s) {
        return 0;
    }
    while (*end != '\0' && eds_is_space((unsigned char)*end)) {
        ++end;
    }
    if (*end != '\0') {
        return 0;
    }
    *out = (int64_t)v;
    return 1;
}

int eds_parse_u64(const char *s, uint64_t *out)
{
    char          *end = NULL;
    unsigned long long v;
    int            base = 10;

    if (s == NULL || *s == '\0') {
        return 0;
    }
    if (s[0] == '-') {
        return 0;
    }
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        base = 16;
    }
    errno = 0;
    v = strtoull(s, &end, base);
    if (errno != 0 || end == s) {
        return 0;
    }
    while (*end != '\0' && eds_is_space((unsigned char)*end)) {
        ++end;
    }
    if (*end != '\0') {
        return 0;
    }
    *out = (uint64_t)v;
    return 1;
}

int eds_parse_f64(const char *s, double *out)
{
    char  *end = NULL;
    double v;

    if (s == NULL || *s == '\0') {
        return 0;
    }
    errno = 0;
    v = strtod(s, &end);
    if (errno != 0 || end == s) {
        return 0;
    }
    while (*end != '\0' && eds_is_space((unsigned char)*end)) {
        ++end;
    }
    if (*end != '\0') {
        return 0;
    }
    *out = v;
    return 1;
}

/* ------------------------------------------------------------------ */
/* Value parsing                                                       */
/* ------------------------------------------------------------------ */
void eds_value_clear(eds_value_t *v)
{
    if (v == NULL) {
        return;
    }
    free(v->str);
    memset(v, 0, sizeof(*v));
    v->kind = EDS_VAL_NONE;
}

int eds_value_copy(eds_value_t *dst, const eds_value_t *src)
{
    if (dst == NULL || src == NULL) {
        return 0;
    }
    *dst = *src;
    dst->str = NULL;
    if (src->str != NULL) {
        dst->str = eds_xstrdup(src->str);
        if (dst->str == NULL) {
            return 0;
        }
    }
    return 1;
}

/*
 * Parse "$NODEID+0x80000200" / "$NODEID+0x80" / "$NODEID" / "$NODEID-0x10".
 * The constant part is stored in expr_offset (two's complement for negative
 * offsets, so callers can simply add it to the node id).
 */
static int eds_parse_expr(const char *s, eds_value_t *out)
{
    const char *p = s;
    int         negative = 0;
    uint64_t    offset = 0;

    out->kind = EDS_VAL_EXPR;
    out->expr_uses_nodeid = 0;
    out->expr_offset = 0;

    if (*p == '$') {
        ++p;
    }
    if (eds_str_ieq_n(p, "NODEID", 6)) {
        out->expr_uses_nodeid = 1;
        p += 6;
    } else {
        /* Unknown token: keep as string for fidelity. */
        out->kind = EDS_VAL_STRING;
        out->str = eds_xstrdup(s);
        return out->str != NULL;
    }

    while (*p != '\0' && eds_is_space((unsigned char)*p)) {
        ++p;
    }
    if (*p == '\0') {
        return 1;
    }
    if (*p == '+') {
        ++p;
    } else if (*p == '-') {
        negative = 1;
        ++p;
    } else {
        out->kind = EDS_VAL_STRING;
        out->str = eds_xstrdup(s);
        return out->str != NULL;
    }
    while (*p != '\0' && eds_is_space((unsigned char)*p)) {
        ++p;
    }
    if (!eds_parse_u64(p, &offset)) {
        out->kind = EDS_VAL_STRING;
        out->str = eds_xstrdup(s);
        return out->str != NULL;
    }
    out->expr_offset = negative ? (uint64_t)(0u - offset) : offset;
    return 1;
}

int eds_value_parse(const char *text, eds_value_t *out)
{
    int64_t  i64;
    uint64_t u64;
    double   f64;

    if (out == NULL) {
        return 0;
    }
    memset(out, 0, sizeof(*out));
    out->kind = EDS_VAL_NONE;

    if (text == NULL) {
        return 1;
    }
    while (*text != '\0' && eds_is_space((unsigned char)*text)) {
        ++text;
    }
    if (*text == '\0') {
        return 1;
    }

    if (*text == '$') {
        return eds_parse_expr(text, out);
    }

    /* Signed decimal (leading '-' or '+'). */
    if (*text == '-' || *text == '+') {
        if (eds_parse_i64(text, &i64)) {
            out->kind = EDS_VAL_INT;
            out->i64 = i64;
            return 1;
        }
    } else if (text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) {
        if (eds_parse_u64(text, &u64)) {
            out->kind = EDS_VAL_UINT;
            out->u64 = u64;
            return 1;
        }
    } else {
        if (eds_parse_i64(text, &i64)) {
            out->kind = EDS_VAL_INT;
            out->i64 = i64;
            return 1;
        }
        if (eds_parse_u64(text, &u64)) {
            out->kind = EDS_VAL_UINT;
            out->u64 = u64;
            return 1;
        }
        if (eds_parse_f64(text, &f64)) {
            out->kind = EDS_VAL_FLOAT;
            out->f64 = f64;
            return 1;
        }
    }

    out->kind = EDS_VAL_STRING;
    out->str = eds_xstrdup(text);
    return out->str != NULL;
}

/* ------------------------------------------------------------------ */
/* Entry lists                                                         */
/* ------------------------------------------------------------------ */
int eds_entry_list_push(eds_entry_list_t *list, const char *key,
                        const char *value)
{
    eds_entry_t *e;

    if (list == NULL || key == NULL) {
        return 0;
    }
    if (!eds_grow((void **)&list->items, &list->cap, list->count + 1,
                  sizeof(*list->items))) {
        return 0;
    }
    e = &list->items[list->count];
    memset(e, 0, sizeof(*e));
    e->key = eds_xstrdup(key);
    e->value = eds_xstrdup(value != NULL ? value : "");
    if (e->key == NULL || e->value == NULL) {
        free(e->key);
        free(e->value);
        memset(e, 0, sizeof(*e));
        return 0;
    }
    if (!eds_value_parse(e->value, &e->parsed)) {
        free(e->key);
        free(e->value);
        memset(e, 0, sizeof(*e));
        return 0;
    }
    list->count++;
    return 1;
}

void eds_entry_list_free(eds_entry_list_t *list)
{
    size_t i;

    if (list == NULL) {
        return;
    }
    for (i = 0; i < list->count; ++i) {
        free(list->items[i].key);
        free(list->items[i].value);
        eds_value_clear(&list->items[i].parsed);
    }
    free(list->items);
    list->items = NULL;
    list->count = 0;
    list->cap = 0;
}

/* ------------------------------------------------------------------ */
/* Section classification                                              */
/* ------------------------------------------------------------------ */
static int eds_parse_hex_word(const char *s, size_t n, uint16_t *out)
{
    uint32_t v = 0;
    size_t   i;

    if (n == 0 || n > 4) {
        return 0;
    }
    for (i = 0; i < n; ++i) {
        int h = eds_hex_val((unsigned char)s[i]);
        if (h < 0) {
            return 0;
        }
        v = (v << 4) | (uint32_t)h;
    }
    *out = (uint16_t)v;
    return 1;
}

void eds_classify_section(const char *name, eds_section_id_t *out)
{
    size_t n;

    if (out == NULL) {
        return;
    }
    memset(out, 0, sizeof(*out));
    out->kind = EDS_SEC_UNKNOWN;

    if (name == NULL) {
        return;
    }
    n = strlen(name);

    if (eds_str_ieq(name, "FileInfo")) {
        out->kind = EDS_SEC_FILE_INFO;
        return;
    }
    if (eds_str_ieq(name, "DeviceInfo")) {
        out->kind = EDS_SEC_DEVICE_INFO;
        return;
    }
    if (eds_str_ieq(name, "DummyUsage")) {
        out->kind = EDS_SEC_DUMMY_USAGE;
        return;
    }
    if (eds_str_ieq(name, "Comments")) {
        out->kind = EDS_SEC_COMMENTS;
        return;
    }
    if (eds_str_ieq(name, "MandatoryObjects")) {
        out->kind = EDS_SEC_MANDATORY;
        return;
    }
    if (eds_str_ieq(name, "OptionalObjects")) {
        out->kind = EDS_SEC_OPTIONAL;
        return;
    }
    if (eds_str_ieq(name, "ManufacturerObjects")) {
        out->kind = EDS_SEC_MANUFACTURER;
        return;
    }

    /* [1000] : exactly four hex digits. */
    if (n == 4 && eds_parse_hex_word(name, 4, &out->index)) {
        out->kind = EDS_SEC_OBJECT;
        return;
    }

    /*
     * [1000sub1] / [1000SUB1] / [1003subA] :
     * four hex digits + "sub" + one or two hex digits.
     * The sub-index is hexadecimal in EDS files (subA == 10).
     */
    if (n > 7 && eds_str_ieq_n(name + 4, "sub", 3)) {
        uint16_t idx;
        if (eds_parse_hex_word(name, 4, &idx)) {
            const char *p = name + 7;
            size_t      digits = n - 7;
            uint32_t    v = 0;
            size_t      i;
            int         ok = (digits > 0 && digits <= 2);

            for (i = 0; ok && i < digits; ++i) {
                int h = eds_hex_val((unsigned char)p[i]);
                if (h < 0) {
                    ok = 0;
                    break;
                }
                v = (v << 4) | (uint32_t)h;
            }
            if (ok) {
                out->kind = EDS_SEC_SUBOBJECT;
                out->index = idx;
                out->subindex = (uint8_t)v;
                return;
            }
        }
    }
}
