/*
 * test_eds.c - unit tests for the EDS parser.
 *
 * The tests are self contained: they build small EDS documents in memory and
 * additionally validate the bundled slave_X060P.eds sample when it is
 * available.
 */
#include "eds.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond)                                                            \
    do {                                                                       \
        ++g_checks;                                                            \
        if (!(cond)) {                                                         \
            ++g_failures;                                                      \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);    \
        }                                                                      \
    } while (0)

#define CHECK_STR(a, b)                                                        \
    do {                                                                       \
        const char *va_ = (a);                                                 \
        const char *vb_ = (b);                                                 \
        ++g_checks;                                                            \
        if (va_ == NULL || vb_ == NULL || strcmp(va_, vb_) != 0) {             \
            ++g_failures;                                                      \
            fprintf(stderr, "FAIL %s:%d: \"%s\" != \"%s\"\n", __FILE__,        \
                    __LINE__, va_ != NULL ? va_ : "(null)",                    \
                    vb_ != NULL ? vb_ : "(null)");                             \
        }                                                                      \
    } while (0)

/* ------------------------------------------------------------------ */
static void test_minimal(void)
{
    static const char text[] = "[FileInfo]\n"
                               "FileName=test.eds\n"
                               "FileVersion=1\n"
                               "\n"
                               "[DeviceInfo]\n"
                               "VendorName=ACME\n"
                               "VendorNumber=42\n"
                               "\n"
                               "[1000]\n"
                               "ParameterName=Device Type\n"
                               "ObjectType=0x7\n"
                               "DataType=0x0007\n"
                               "AccessType=ro\n"
                               "DefaultValue=0x00000191\n"
                               "PDOMapping=0\n";
    eds_document_t *doc = NULL;
    eds_error_t     err;
    const eds_object_t *o;
    int64_t         iv = 0;

    CHECK(eds_parse(text, sizeof(text) - 1, &doc, &err) == EDS_OK);
    CHECK(doc != NULL);
    if (doc == NULL) {
        return;
    }

    CHECK_STR(eds_entry_list_get_str(&doc->file_info, "FileName"), "test.eds");
    CHECK(eds_entry_list_get_int(&doc->file_info, "FileVersion", &iv) == 1);
    CHECK(iv == 1);
    CHECK_STR(eds_entry_list_get_str(&doc->device_info, "VendorName"), "ACME");

    CHECK(doc->object_count == 1);
    o = eds_find_object(doc, 0x1000);
    CHECK(o != NULL);
    if (o != NULL) {
        CHECK_STR(o->parameter_name, "Device Type");
        CHECK(o->object_type == EDS_OBJ_VAR);
        CHECK(o->data_type == 0x0007);
        CHECK(o->access_type == EDS_ACCESS_RO);
        CHECK(o->default_value.kind == EDS_VAL_UINT);
        CHECK(o->default_value.u64 == 0x191u);
        CHECK(o->has_pdo_mapping && o->pdo_mapping == 0);
        CHECK(o->sub_count == 0);
    }

    eds_document_free(doc);
}

/* ------------------------------------------------------------------ */
static void test_record_and_expr(void)
{
    static const char text[] =
        "[1018]\n"
        "ParameterName=Identity\n"
        "ObjectType=0x9\n"
        "SubNumber=2\n"
        "\n"
        "[1018sub0]\n"
        "ParameterName=Number of Entries\n"
        "ObjectType=0x7\n"
        "DataType=0x0005\n"
        "AccessType=ro\n"
        "DefaultValue=1\n"
        "PDOMapping=0\n"
        "\n"
        "[1018sub1]\n"
        "ParameterName=Vendor ID\n"
        "ObjectType=0x7\n"
        "DataType=0x0007\n"
        "AccessType=ro\n"
        "DefaultValue=$NODEID+0x80\n"
        "PDOMapping=0\n"
        "LowLimit=-1000\n"
        "HighLimit=0x7FFFFFFF\n";
    eds_document_t     *doc = NULL;
    eds_error_t         err;
    const eds_object_t *o;
    const eds_subobject_t *s;
    uint64_t            u = 0;
    int64_t             i = 0;

    CHECK(eds_parse(text, sizeof(text) - 1, &doc, &err) == EDS_OK);
    if (doc == NULL) {
        return;
    }

    o = eds_find_object(doc, 0x1018);
    CHECK(o != NULL);
    if (o == NULL) {
        eds_document_free(doc);
        return;
    }
    CHECK(o->object_type == EDS_OBJ_RECORD);
    CHECK(o->has_sub_number && o->sub_number == 2);
    CHECK(o->sub_count == 2);

    s = eds_find_subobject(o, 0);
    CHECK(s != NULL);
    if (s != NULL) {
        CHECK_STR(s->parameter_name, "Number of Entries");
        CHECK(s->data_type == 0x0005);
    }

    s = eds_find_subobject(o, 1);
    CHECK(s != NULL);
    if (s != NULL) {
        CHECK_STR(s->parameter_name, "Vendor ID");
        CHECK(s->default_value.kind == EDS_VAL_EXPR);
        CHECK(s->default_value.expr_uses_nodeid == 1);
        CHECK(eds_value_resolve_u64(&s->default_value, 5, &u) == 1);
        CHECK(u == 0x85u);
        CHECK(s->has_low_limit);
        CHECK(eds_value_as_i64(&s->low_limit, &i) == 1 && i == -1000);
        CHECK(s->has_high_limit);
        CHECK(eds_value_as_u64(&s->high_limit, &u) == 1 && u == 0x7FFFFFFFu);
    }

    /* Direct (index, sub) lookup. */
    CHECK(eds_find_subobject_by_index(doc, 0x1018, 1) != NULL);
    CHECK(eds_find_subobject_by_index(doc, 0x1018, 9) == NULL);
    CHECK(eds_find_object(doc, 0x9999) == NULL);

    eds_document_free(doc);
}

/* ------------------------------------------------------------------ */
static void test_hex_subindex_and_lists(void)
{
    static const char text[] =
        "[MandatoryObjects]\n"
        "SupportedObjects=2\n"
        "1=0x1000\n"
        "2=0x1001\n"
        "\n"
        "[OptionalObjects]\n"
        "SupportedObjects=1\n"
        "1=0x1003\n"
        "\n"
        "[1003]\n"
        "ParameterName=Pre-defined Error Field\n"
        "ObjectType=0x9\n"
        "SubNumber=11\n"
        "\n"
        "[1003subA]\n"
        "ParameterName=slave_obj1003[9]\n"
        "ObjectType=0x7\n"
        "DataType=0x0007\n"
        "AccessType=ro\n"
        "DefaultValue=0\n"
        "PDOMapping=0\n";
    eds_document_t *doc = NULL;
    eds_error_t     err;
    const eds_subobject_t *s;

    CHECK(eds_parse(text, sizeof(text) - 1, &doc, &err) == EDS_OK);
    if (doc == NULL) {
        return;
    }

    CHECK(doc->mandatory_count == 2);
    CHECK(doc->mandatory_indices[0] == 0x1000);
    CHECK(doc->mandatory_indices[1] == 0x1001);
    CHECK(doc->optional_count == 1);
    CHECK(doc->optional_indices[0] == 0x1003);

    /* [1003subA] must be parsed as sub-index 10. */
    s = eds_find_subobject_by_index(doc, 0x1003, 10);
    CHECK(s != NULL);
    if (s != NULL) {
        CHECK_STR(s->parameter_name, "slave_obj1003[9]");
    }

    eds_document_free(doc);
}

/* ------------------------------------------------------------------ */
static void test_comments_and_continuation(void)
{
    static const char text[] = "[Comments]\n"
                               "Lines=2\n"
                               "Line1=first line\n"
                               "Line2=second line that is\n"
                               "wrapped onto the next physical line\n";
    eds_document_t *doc = NULL;
    eds_error_t     err;

    CHECK(eds_parse(text, sizeof(text) - 1, &doc, &err) == EDS_OK);
    if (doc == NULL) {
        return;
    }
    CHECK(doc->comment_line_count == 2);
    if (doc->comment_line_count == 2) {
        CHECK_STR(doc->comment_lines[0], "first line");
        CHECK_STR(doc->comment_lines[1],
                  "second line that is wrapped onto the next physical line");
    }
    eds_document_free(doc);
}

/* ------------------------------------------------------------------ */
static void test_crlf_and_bom(void)
{
    static const char text[] = "\xEF\xBB\xBF[FileInfo]\r\n"
                               "FileName=crlf.eds\r\n"
                               "\r\n"
                               "[1000]\r\n"
                               "ParameterName=Device Type\r\n"
                               "ObjectType=0x7\r\n";
    eds_document_t *doc = NULL;
    eds_error_t     err;

    CHECK(eds_parse(text, sizeof(text) - 1, &doc, &err) == EDS_OK);
    if (doc == NULL) {
        return;
    }
    CHECK_STR(eds_entry_list_get_str(&doc->file_info, "FileName"), "crlf.eds");
    CHECK(doc->object_count == 1);
    CHECK(eds_find_object(doc, 0x1000) != NULL);
    eds_document_free(doc);
}

/* ------------------------------------------------------------------ */
static void test_errors(void)
{
    eds_document_t *doc = NULL;
    eds_error_t     err;

    CHECK(eds_parse("", 0, &doc, &err) == EDS_ERR_EMPTY);
    CHECK(doc == NULL);

    CHECK(eds_parse("Key=Value\n", 10, &doc, &err) == EDS_ERR_NO_SECTION);
    CHECK(doc == NULL);

    CHECK(eds_parse("[FileInfo]\n", 11, &doc, &err) == EDS_OK);
    eds_document_free(doc);
    doc = NULL;

    /* Unknown sections are preserved verbatim. */
    CHECK(eds_parse("[VendorSpecific]\nFoo=Bar\n", 25, &doc, &err) == EDS_OK);
    if (doc != NULL) {
        CHECK(doc->extra_count == 1);
        if (doc->extra_count == 1) {
            CHECK_STR(doc->extra_sections[0].name, "VendorSpecific");
            CHECK_STR(eds_entry_list_get_str(&doc->extra_sections[0].entries,
                                             "Foo"),
                      "Bar");
        }
        eds_document_free(doc);
    }
}

/* ------------------------------------------------------------------ */
static void test_sample_file(const char *path)
{
    eds_document_t *doc = NULL;
    eds_error_t     err;
    const eds_object_t *o;
    const eds_subobject_t *s;
    uint64_t        u = 0;

    if (eds_parse_file(path, &doc, &err) != EDS_OK) {
        fprintf(stderr, "note: sample file %s not parsed: %s\n", path,
                eds_strerror(err.code));
        return;
    }

    CHECK(doc->object_count == 108);
    CHECK(doc->mandatory_count == 3);
    CHECK(doc->optional_count == 88);
    CHECK(doc->manufacturer_count == 17);
    CHECK(doc->comment_line_count == 5);

    CHECK_STR(eds_entry_list_get_str(&doc->file_info, "FileName"),
              "slave_X060P.eds");
    CHECK_STR(eds_entry_list_get_str(&doc->device_info, "ProductName"),
              "Sanhua X060P");

    o = eds_find_object(doc, 0x1000);
    CHECK(o != NULL);
    if (o != NULL) {
        CHECK_STR(o->parameter_name, "Device Type");
        CHECK(o->data_type == 0x0007);
    }

    o = eds_find_object(doc, 0x1003);
    CHECK(o != NULL);
    if (o != NULL) {
        CHECK(o->object_type == EDS_OBJ_RECORD);
        CHECK(o->sub_count == 11);
        s = eds_find_subobject(o, 10); /* [1003subA] */
        CHECK(s != NULL);
        if (s != NULL) {
            CHECK_STR(s->parameter_name, "slave_obj1003[9]");
        }
    }

    o = eds_find_object(doc, 0x1018);
    CHECK(o != NULL);
    if (o != NULL) {
        CHECK(o->sub_count == 5);
        s = eds_find_subobject(o, 1);
        CHECK(s != NULL);
        if (s != NULL) {
            CHECK_STR(s->parameter_name, "Vendor ID");
            CHECK(eds_value_as_u64(&s->default_value, &u) == 1);
            CHECK(u == 1157922u);
        }
    }

    /* $NODEID expression resolution. */
    s = eds_find_subobject_by_index(doc, 0x1400, 1);
    CHECK(s != NULL);
    if (s != NULL) {
        CHECK(s->default_value.kind == EDS_VAL_EXPR);
        CHECK(eds_value_resolve_u64(&s->default_value, 1, &u) == 1);
        CHECK(u == 0x80000201u);
    }

    /* Negative default value. */
    s = eds_find_subobject_by_index(doc, 0x607D, 1);
    CHECK(s != NULL);
    if (s != NULL) {
        int64_t i = 0;
        CHECK(eds_value_as_i64(&s->default_value, &i) == 1);
        CHECK(i == -2147483647);
    }

    /* String default value. */
    o = eds_find_object(doc, 0x1008);
    CHECK(o != NULL);
    if (o != NULL) {
        CHECK(o->default_value.kind == EDS_VAL_STRING);
        CHECK_STR(o->default_value.str, "Sanhua-RJM");
    }

    eds_document_free(doc);
}

/* ------------------------------------------------------------------ */
int main(int argc, char **argv)
{
    test_minimal();
    test_record_and_expr();
    test_hex_subindex_and_lists();
    test_comments_and_continuation();
    test_crlf_and_bom();
    test_errors();

    if (argc > 1) {
        test_sample_file(argv[1]);
    } else {
        test_sample_file("slave_X060P.eds");
    }

    printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
