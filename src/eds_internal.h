/*
 * eds_internal.h - internal helpers shared by the parser implementation.
 * Not part of the public API.
 */
#ifndef EDS_INTERNAL_H
#define EDS_INTERNAL_H

#include "eds.h"

#include <stddef.h>
#include <stdint.h>

/* ------------------------------------------------------------------ */
/* Memory                                                              */
/* ------------------------------------------------------------------ */
void *eds_xmalloc(size_t n);
void *eds_xcalloc(size_t n, size_t sz);
void *eds_xrealloc(void *p, size_t n);
char *eds_xstrdup(const char *s);
char *eds_xstrndup(const char *s, size_t n);

/* Grow a dynamic array. Returns 1 on success, 0 on OOM.
 * `elem_size` is the size of one element, `need` the required count. */
int eds_grow(void **arr, size_t *cap, size_t need, size_t elem_size);

/* ------------------------------------------------------------------ */
/* Strings                                                             */
/* ------------------------------------------------------------------ */
int   eds_str_ieq(const char *a, const char *b);      /* case-insensitive */
int   eds_str_ieq_n(const char *a, const char *b, size_t n);
char *eds_str_trim(char *s);                          /* in place */
void  eds_str_upper(char *s);                         /* in place */
int   eds_is_space(int c);
int   eds_is_hex(int c);
int   eds_hex_val(int c);

/* ------------------------------------------------------------------ */
/* Numbers                                                             */
/* ------------------------------------------------------------------ */
/* Parse a signed decimal integer. Returns 1 on success. */
int eds_parse_i64(const char *s, int64_t *out);
/* Parse an unsigned integer, accepting 0x/0X hex and decimal. */
int eds_parse_u64(const char *s, uint64_t *out);
/* Parse a double. Returns 1 on success. */
int eds_parse_f64(const char *s, double *out);

/* ------------------------------------------------------------------ */
/* Value parsing                                                       */
/* ------------------------------------------------------------------ */
/* Parse raw text into an eds_value_t. Always succeeds (falls back to
 * EDS_VAL_STRING). Returns 1 on success, 0 on OOM. */
int eds_value_parse(const char *text, eds_value_t *out);
void eds_value_clear(eds_value_t *v);
int  eds_value_copy(eds_value_t *dst, const eds_value_t *src);

/* ------------------------------------------------------------------ */
/* Entry lists                                                         */
/* ------------------------------------------------------------------ */
int  eds_entry_list_push(eds_entry_list_t *list, const char *key,
                         const char *value);
void eds_entry_list_free(eds_entry_list_t *list);

/* ------------------------------------------------------------------ */
/* Section name classification                                         */
/* ------------------------------------------------------------------ */
typedef enum {
    EDS_SEC_UNKNOWN = 0,
    EDS_SEC_FILE_INFO,
    EDS_SEC_DEVICE_INFO,
    EDS_SEC_DUMMY_USAGE,
    EDS_SEC_COMMENTS,
    EDS_SEC_MANDATORY,
    EDS_SEC_OPTIONAL,
    EDS_SEC_MANUFACTURER,
    EDS_SEC_OBJECT,      /* [1000]      */
    EDS_SEC_SUBOBJECT    /* [1000sub1]  */
} eds_section_kind_t;

typedef struct {
    eds_section_kind_t kind;
    uint16_t           index;     /* valid for OBJECT / SUBOBJECT */
    uint8_t            subindex;  /* valid for SUBOBJECT          */
} eds_section_id_t;

/* Classify a section name (without brackets). */
void eds_classify_section(const char *name, eds_section_id_t *out);

#endif /* EDS_INTERNAL_H */
