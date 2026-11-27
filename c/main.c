/* nexuz-office: builds Word, Excel and PowerPoint files from plain text.
 *
 *   nexoffice docx|xlsx|pptx  < input.txt  > output.docx
 *   nexoffice --version
 *
 * Exit codes: 0 done | 2 wrong usage | 3 input too large | 4 nothing to write | 5 out of memory or internal error
 * Messages for people go to stderr; stdout only ever carries the finished file. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

#include "buf.h"
#include "office.h"
#include "zip.h"

#define MAX_INPUT ((size_t)16 * 1024 * 1024)

static int read_all(FILE *f, Buf *in) {
    unsigned char chunk[65536];
    size_t got;
    while ((got = fread(chunk, 1, sizeof chunk, f)) > 0) {
        if (in->len + got > MAX_INPUT) return 3;
        buf_put(in, chunk, got);
        if (in->failed) return 5;
    }
    return ferror(f) ? 5 : 0;
}

int main(int argc, char **argv) {
    if (argc == 2 && strcmp(argv[1], "--version") == 0) { printf("nexoffice " NX_VERSION "\n"); return 0; }
    if (argc != 2 || (strcmp(argv[1], "docx") && strcmp(argv[1], "xlsx") && strcmp(argv[1], "pptx"))) {
        fprintf(stderr, "usage: nexoffice docx|xlsx|pptx < input.txt > output\n");
        return 2;
    }
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    Buf in;
    buf_init(&in);
    int status = read_all(stdin, &in);
    if (status == 3) fprintf(stderr, "input is larger than %zu MB\n", MAX_INPUT / 1024 / 1024);

    Zip zip;
    zip_init(&zip);
    if (status == 0) {
        const char *text = in.len ? (const char *)in.data : "";
        if (!strcmp(argv[1], "docx")) status = build_docx(text, in.len, &zip);
        else if (!strcmp(argv[1], "xlsx")) status = build_xlsx(text, in.len, &zip);
        else status = build_pptx(text, in.len, &zip);
        if (status == 4) fprintf(stderr, "nothing to write: the input is empty\n");
        if (status == 0) {
            zip_finish(&zip);
            if (zip.failed) status = 5;
        }
        if (status == 5) fprintf(stderr, "out of memory or file too big\n");
    }
    if (status == 0) {
        if (fwrite(zip.out.data, 1, zip.out.len, stdout) != zip.out.len || fflush(stdout) != 0) status = 5;
    }
    zip_free(&zip);
    buf_free(&in);
    return status;
}
