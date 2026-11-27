/* The three file builders. Each reads the simple text format described in README.md and adds the parts of
 * the finished file to a Zip. They return 0 when done, or 4 when the input has nothing to write. */
#ifndef NX_OFFICE_H
#define NX_OFFICE_H
#include <stddef.h>
#include "zip.h"

#define NX_VERSION "1.0.0"

int build_docx(const char *in, size_t n, Zip *z);
int build_xlsx(const char *in, size_t n, Zip *z);
int build_pptx(const char *in, size_t n, Zip *z);

/* Walk through the input line by line. Lines end with \n; a \r before it is dropped. */
typedef struct { const char *p; size_t n; } Line;

static inline int next_line(const char **cur, const char *end, Line *line) {
    if (*cur >= end) return 0;
    const char *start = *cur, *q = start;
    while (q < end && *q != '\n') q++;
    line->p = start;
    line->n = (size_t)(q - start);
    if (line->n > 0 && line->p[line->n - 1] == '\r') line->n--;
    *cur = q < end ? q + 1 : end;
    return 1;
}

static inline int is_page_break(const Line *l) { return l->n == 1 && l->p[0] == '\f'; }

#endif
