/*
 * eds.h - Pure C99 parser for CANopen EDS (Electronic Data Sheet) files.
 *
 * Input : a byte stream (const void *data, size_t len)
 * Output: a fully populated eds_document_t tree describing every section,
 *         object, sub-object and key/value pair found in the file.
 *
 * The library never modifies the input buffer and owns all memory it
 * allocates; release everything with a single eds_document_free() call.
 *
 * License: MIT
 */
#ifndef EDS_H
#define EDS_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

#define EDS_VERSION_MAJOR 1
#define EDS_VERSION_MINOR 0
#define EDS_VERSION_PATCH 0

/* ------------------------------------------------------------------ */
/* Error codes                                                         */
/* ------------------------------------------------------------------ */
typedef enum {
    EDS_OK = 0,
    EDS_ERR_NOMEM = 1,        /* out of memory                        */
    EDS_ERR_SYNTAX = 2,       /* malformed line / section             */
    EDS_ERR_NO_SECTION = 3,   /* key/value outside of any section     */
    EDS_ERR_BAD_INDEX = 4,    /* object index is not a valid hex word */
    EDS_ERR_BAD_SUBINDEX = 5, /* sub-index is not a valid number      */
    EDS_ERR_IO = 6,           /* file could not be read               */
    EDS_ERR_EMPTY = 7,        /* input contained no sections          */
    EDS_ERR_TOO_LARGE = 8     /* input exceeds internal limits        */
} eds_status_t;

typedef struct {
    eds_status_t code;
    size_t       line;      /* 1-based line number, 0 if unknown */
    char         message[256];
} eds_error_t;

/* ------------------------------------------------------------------ */
/* Values                                                              */
/* ------------------------------------------------------------------ */
typedef enum {
    EDS_VAL_NONE = 0,  /* key present but value empty            */
    EDS_VAL_INT,       /* signed decimal, e.g. -1000             */
    EDS_VAL_UINT,      /* unsigned decimal or 0x hex             */
    EDS_VAL_FLOAT,     /* floating point, e.g. 1.5               */
    EDS_VAL_STRING,    /* anything else, e.g. TSWV, x, /         */
    EDS_VAL_EXPR       /* $NODEID+0x80000200 style expression    */
} eds_value_kind_t;

typedef struct {
    eds_value_kind_t kind;
    int64_t          i64;   /* valid when kind == EDS_VAL_INT          */
    uint64_t         u64;   /* valid when kind == EDS_VAL_UINT         */
    double           f64;   /* valid when kind == EDS_VAL_FLOAT        */
    char            *str;   /* owned; valid when kind == EDS_VAL_STRING*/
    int              expr_uses_nodeid; /* EDS_VAL_EXPR: has $NODEID   */
    uint64_t         expr_offset;      /* EDS_VAL_EXPR: constant part */
} eds_value_t;

/* ------------------------------------------------------------------ */
/* Generic key/value entry (full fidelity, order preserved)            */
/* ------------------------------------------------------------------ */
typedef struct {
    char       *key;    /* owned */
    char       *value;  /* owned, raw text as written in the file */
    eds_value_t parsed; /* parsed representation of `value`       */
} eds_entry_t;

typedef struct {
    eds_entry_t *items;
    size_t       count;
    size_t       cap;
} eds_entry_list_t;

/* ------------------------------------------------------------------ */
/* Access / object / data type enumerations                            */
/* ------------------------------------------------------------------ */
typedef enum {
    EDS_ACCESS_UNKNOWN = 0,
    EDS_ACCESS_RO,     /* ro    */
    EDS_ACCESS_WO,     /* wo    */
    EDS_ACCESS_RW,     /* rw    */
    EDS_ACCESS_CONST,  /* const */
    EDS_ACCESS_RWR,    /* rwr   */
    EDS_ACCESS_RWW     /* rww   */
} eds_access_t;

typedef enum {
    EDS_OBJ_UNKNOWN = 0,
    EDS_OBJ_VAR     = 0x7,
    EDS_OBJ_ARRAY   = 0x8,
    EDS_OBJ_RECORD  = 0x9
} eds_object_type_t;

/* ------------------------------------------------------------------ */
/* Sub-object                                                          */
/* ------------------------------------------------------------------ */
typedef struct {
    uint8_t         subindex;
    eds_entry_list_t entries;   /* every key/value of this section */

    /* Convenience typed views (mirrors of the entries above) */
    char       *parameter_name;
    int         object_type;
    int         data_type;
    eds_access_t access_type;
    eds_value_t default_value;
    int         pdo_mapping;
    int         has_pdo_mapping;
    eds_value_t low_limit;
    int         has_low_limit;
    eds_value_t high_limit;
    int         has_high_limit;
} eds_subobject_t;

/* ------------------------------------------------------------------ */
/* Object                                                              */
/* ------------------------------------------------------------------ */
typedef struct {
    uint16_t         index;
    eds_entry_list_t entries;   /* every key/value of this section */

    char       *parameter_name;
    int         object_type;
    int         data_type;
    eds_access_t access_type;
    eds_value_t default_value;
    int         pdo_mapping;
    int         has_pdo_mapping;
    int         sub_number;
    int         has_sub_number;
    eds_value_t low_limit;
    int         has_low_limit;
    eds_value_t high_limit;
    int         has_high_limit;

    eds_subobject_t *subs;
    size_t           sub_count;
    size_t           sub_cap;
} eds_object_t;

/* ------------------------------------------------------------------ */
/* Unrecognised section (kept verbatim so nothing is lost)             */
/* ------------------------------------------------------------------ */
typedef struct {
    char            *name;    /* owned */
    eds_entry_list_t entries;
} eds_extra_section_t;

/* ------------------------------------------------------------------ */
/* Document                                                            */
/* ------------------------------------------------------------------ */
typedef struct {
    /* [FileInfo] */
    eds_entry_list_t file_info;

    /* [DeviceInfo] */
    eds_entry_list_t device_info;

    /* [DummyUsage] */
    eds_entry_list_t dummy_usage;

    /* [Comments] */
    eds_entry_list_t comments;
    char           **comment_lines;   /* owned array of owned strings */
    size_t           comment_line_count;

    /* [MandatoryObjects] / [OptionalObjects] / [ManufacturerObjects] */
    eds_entry_list_t mandatory_objects;
    eds_entry_list_t optional_objects;
    eds_entry_list_t manufacturer_objects;

    uint16_t *mandatory_indices;
    size_t    mandatory_count;
    uint16_t *optional_indices;
    size_t    optional_count;
    uint16_t *manufacturer_indices;
    size_t    manufacturer_count;

    /* All [xxxx] / [xxxxsubN] sections, sorted by index then sub-index */
    eds_object_t *objects;
    size_t        object_count;
    size_t        object_cap;

    /* Anything else, preserved verbatim */
    eds_extra_section_t *extra_sections;
    size_t               extra_count;
    size_t               extra_cap;
} eds_document_t;

/* ------------------------------------------------------------------ */
/* Parsing                                                             */
/* ------------------------------------------------------------------ */

/*
 * Parse an EDS byte stream.
 *
 * On success returns EDS_OK and stores a newly allocated document in *out.
 * On failure returns a non-zero status, stores details in *err (if not NULL)
 * and leaves *out untouched.
 */
eds_status_t eds_parse(const void *data, size_t len,
                       eds_document_t **out, eds_error_t *err);

/* Convenience wrapper that reads the whole file into memory first. */
eds_status_t eds_parse_file(const char *path,
                            eds_document_t **out, eds_error_t *err);

/* Release a document and everything it owns. NULL is accepted. */
void eds_document_free(eds_document_t *doc);

/* Human readable description of a status code. */
const char *eds_strerror(eds_status_t code);

/* ------------------------------------------------------------------ */
/* Queries                                                             */
/* ------------------------------------------------------------------ */

/* Find an object by its 16-bit index. Returns NULL when absent. */
const eds_object_t *eds_find_object(const eds_document_t *doc, uint16_t index);

/* Find a sub-object by sub-index. Returns NULL when absent. */
const eds_subobject_t *eds_find_subobject(const eds_object_t *obj, uint8_t sub);

/* Find a sub-object directly by (index, sub-index). */
const eds_subobject_t *eds_find_subobject_by_index(const eds_document_t *doc,
                                                   uint16_t index, uint8_t sub);

/* Look up a key inside an entry list (case-insensitive). */
const eds_entry_t *eds_entry_list_get(const eds_entry_list_t *list,
                                      const char *key);

/* Look up a key and return its raw string value (or NULL). */
const char *eds_entry_list_get_str(const eds_entry_list_t *list,
                                   const char *key);

/* Look up a key and convert it to a signed integer. */
int eds_entry_list_get_int(const eds_entry_list_t *list,
                           const char *key, int64_t *out);

/* ------------------------------------------------------------------ */
/* Value helpers                                                       */
/* ------------------------------------------------------------------ */

/* Convert a value to int64. Returns 1 on success, 0 otherwise. */
int eds_value_as_i64(const eds_value_t *v, int64_t *out);

/* Convert a value to uint64. Returns 1 on success, 0 otherwise. */
int eds_value_as_u64(const eds_value_t *v, uint64_t *out);

/* Convert a value to double. Returns 1 on success, 0 otherwise. */
int eds_value_as_double(const eds_value_t *v, double *out);

/*
 * Resolve a value to an unsigned integer, substituting `nodeid` for the
 * $NODEID token in expressions. Returns 1 on success, 0 otherwise.
 */
int eds_value_resolve_u64(const eds_value_t *v, uint16_t nodeid, uint64_t *out);

/* ------------------------------------------------------------------ */
/* Names                                                               */
/* ------------------------------------------------------------------ */
const char *eds_object_type_name(int object_type);
const char *eds_data_type_name(int data_type);
const char *eds_access_type_name(eds_access_t access);
const char *eds_value_kind_name(eds_value_kind_t kind);

/* ------------------------------------------------------------------ */
/* Export                                                              */
/* ------------------------------------------------------------------ */

/* Human readable, round-trip friendly text dump. */
void eds_dump_text(const eds_document_t *doc, FILE *fp);

/* Machine readable JSON dump (UTF-8, no external dependencies). */
void eds_dump_json(const eds_document_t *doc, FILE *fp);

#ifdef __cplusplus
}
#endif

#endif /* EDS_H */
