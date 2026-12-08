/*
 * eds_dump - command line front end for the EDS parser.
 *
 * Usage: eds_dump [-j] [-q] <file.eds>
 *   -j  emit JSON instead of the human readable text dump
 *   -q  quiet: only print a one line summary
 */
#include "eds.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void usage(const char *argv0)
{
    fprintf(stderr, "usage: %s [-j] [-q] <file.eds>\n", argv0);
}

int main(int argc, char **argv)
{
    const char   *path = NULL;
    int           json = 0;
    int           quiet = 0;
    int           i;
    eds_document_t *doc = NULL;
    eds_error_t    err;

    for (i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "-j") == 0 || strcmp(argv[i], "--json") == 0) {
            json = 1;
        } else if (strcmp(argv[i], "-q") == 0 ||
                   strcmp(argv[i], "--quiet") == 0) {
            quiet = 1;
        } else if (strcmp(argv[i], "-h") == 0 ||
                   strcmp(argv[i], "--help") == 0) {
            usage(argv[0]);
            return 0;
        } else if (argv[i][0] == '-') {
            fprintf(stderr, "unknown option: %s\n", argv[i]);
            usage(argv[0]);
            return 2;
        } else {
            path = argv[i];
        }
    }

    if (path == NULL) {
        usage(argv[0]);
        return 2;
    }

    if (eds_parse_file(path, &doc, &err) != EDS_OK) {
        fprintf(stderr, "%s:%zu: %s (%s)\n", path, err.line,
                eds_strerror(err.code), err.message);
        return 1;
    }

    if (quiet) {
        printf("%s: %u objects, %u mandatory, %u optional, %u manufacturer\n",
               path, (unsigned)doc->object_count,
               (unsigned)doc->mandatory_count, (unsigned)doc->optional_count,
               (unsigned)doc->manufacturer_count);
    } else if (json) {
        eds_dump_json(doc, stdout);
    } else {
        eds_dump_text(doc, stdout);
    }

    eds_document_free(doc);
    return 0;
}
