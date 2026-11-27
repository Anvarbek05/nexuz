/* Excel (.xlsx). Input: one line = one row, cells separated by TAB.
 *   "@@ Name"  starts a new sheet called Name (rows before the first @@ go to "Sheet1")
 * A line that starts with a backslash is a plain row: the backslash is dropped (so a row that really begins with
 * "@@" is written as "\@@..."; a first cell that starts with a backslash is written as two).
 * A cell that is a plain number (like 12, -3.5, 0.25) becomes a number cell; everything else is text.
 * Text is stored as text always (a cell like =1+1 stays text), so a file can never run a formula. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "office.h"
#include "xml.h"

#define XML_HEAD "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
#define NS_MAIN "xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\""
#define NS_REL "xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\""

#define MAX_SHEETS 100
#define MAX_ROWS 1048576
#define MAX_COLS 16384
#define MAX_CELL_CHARS 32767
#define MAX_SHEET_NAME 31

typedef struct {
    char name[MAX_SHEET_NAME * 4 + 1];
    Buf rows;                       /* the <row> elements */
    int widths[MAX_COLS];           /* longest text per column, in characters */
    int max_col;
    unsigned long row_count;
    unsigned long cell_count;
} Sheet;

/* "A", "B", ... "Z", "AA", ... "XFD" for column index 0.. */
static void col_name(int col, char out[4]) {
    char tmp[4];
    int n = 0;
    col++;
    while (col > 0 && n < 3) { tmp[n++] = (char)('A' + (col - 1) % 26); col = (col - 1) / 26; }
    for (int i = 0; i < n; i++) out[i] = tmp[n - 1 - i];
    out[n] = 0;
}

/* Is the whole cell a number Excel can store safely? "007" and numbers with more than 15 digits stay text
 * (Excel would lose the leading zeros or the last digits). */
static int is_number(const char *s, size_t n) {
    size_t i = 0, digits = 0;
    if (n == 0 || n > 24) return 0;
    if (s[i] == '-') i++;
    size_t int_start = i;
    while (i < n && s[i] >= '0' && s[i] <= '9') { i++; digits++; }
    if (digits == 0) return 0;
    if (s[int_start] == '0' && digits > 1) return 0;           /* leading zeros */
    if (i < n && s[i] == '.') {
        i++;
        size_t frac = 0;
        while (i < n && s[i] >= '0' && s[i] <= '9') { i++; digits++; frac++; }
        if (frac == 0) return 0;
    }
    return i == n && digits <= 15;
}

static void safe_sheet_name(const char *raw, size_t n, char *out, size_t out_size) {
    Buf clean;
    buf_init(&clean);
    for (size_t i = 0; i < n; i++) {
        char c = raw[i];
        if (c == '[' || c == ']' || c == ':' || c == '*' || c == '?' || c == '/' || c == '\\' || (unsigned char)c < 0x20) continue;
        buf_putc(&clean, c);
    }
    const char *s = (const char *)clean.data;
    size_t len = clean.len;
    while (len > 0 && (s[0] == ' ' || s[0] == '\'')) { s++; len--; }
    while (len > 0 && (s[len - 1] == ' ' || s[len - 1] == '\'')) len--;
    len = utf8_prefix(s, len, MAX_SHEET_NAME);               /* cuts between characters, never inside one */
    if (len >= out_size) len = 0;                            /* cannot happen: 31 characters are at most 124 bytes */
    if (len > 0) memcpy(out, s, len);
    out[len] = 0;
    buf_free(&clean);
}

static int same_name(const char *a, const char *b) {            /* sheet names are unique, ignoring A/a */
    while (*a && *b) {
        char x = *a, y = *b;
        if (x >= 'A' && x <= 'Z') x = (char)(x + 32);
        if (y >= 'A' && y <= 'Z') y = (char)(y + 32);
        if (x != y) return 0;
        a++; b++;
    }
    return *a == *b;
}

static Sheet *new_sheet(Sheet **sheets, size_t *count, const char *raw, size_t raw_len) {
    if (*count >= MAX_SHEETS) return NULL;
    Sheet *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    buf_init(&s->rows);
    char name[sizeof s->name];
    safe_sheet_name(raw, raw_len, name, sizeof name);
    if (name[0] == 0 || same_name(name, "History")) snprintf(name, sizeof name, "Sheet%zu", *count + 1);
    for (int attempt = 2;; attempt++) {                          /* make the name unique */
        int clash = 0;
        for (size_t i = 0; i < *count; i++) if (same_name(sheets[i]->name, name)) clash = 1;
        if (!clash) break;
        char suffix[16];
        snprintf(suffix, sizeof suffix, "~%d", attempt);
        safe_sheet_name(raw, raw_len, name, sizeof name);
        if (name[0] == 0) snprintf(name, sizeof name, "Sheet");
        size_t keep = utf8_prefix(name, strlen(name), MAX_SHEET_NAME - strlen(suffix));
        name[keep] = 0;
        strcat(name, suffix);
    }
    memcpy(s->name, name, strlen(name) + 1);
    sheets[(*count)++] = s;
    return s;
}

static void add_row(Sheet *s, const char *p, size_t n) {
    s->row_count++;
    if (n == 0) return;                                          /* an empty row: just skip the number */
    buf_printf(&s->rows, "<row r=\"%lu\">", s->row_count);
    int col = 0;
    size_t start = 0;
    for (size_t i = 0; i <= n; i++) {
        if (i < n && p[i] != '\t') continue;
        size_t len = i - start;
        const char *cell = p + start;
        if (col < MAX_COLS && len > 0) {
            char ref[4];
            col_name(col, ref);
            if (len > MAX_CELL_CHARS * 4) len = MAX_CELL_CHARS * 4;
            size_t chars = utf8_chars(cell, len);
            if (chars > MAX_CELL_CHARS) { len = utf8_prefix(cell, len, MAX_CELL_CHARS); chars = MAX_CELL_CHARS; }
            if (is_number(cell, len)) {
                buf_printf(&s->rows, "<c r=\"%s%lu\"><v>", ref, s->row_count);
                buf_put(&s->rows, cell, len);
                buf_puts(&s->rows, "</v></c>");
            } else {
                buf_printf(&s->rows, "<c r=\"%s%lu\" t=\"inlineStr\"><is><t xml:space=\"preserve\">", ref, s->row_count);
                xml_text(&s->rows, cell, len, 0);
                buf_puts(&s->rows, "</t></is></c>");
            }
            if ((int)chars > s->widths[col]) s->widths[col] = chars > 1000 ? 1000 : (int)chars;
            if (col + 1 > s->max_col) s->max_col = col + 1;
            s->cell_count++;
        }
        col++;
        start = i + 1;
    }
    buf_puts(&s->rows, "</row>");
}

static const char STYLES[] = XML_HEAD
    "<styleSheet " NS_MAIN ">"
    "<fonts count=\"1\"><font><sz val=\"11\"/><name val=\"Calibri\"/></font></fonts>"
    "<fills count=\"2\"><fill><patternFill patternType=\"none\"/></fill><fill><patternFill patternType=\"gray125\"/></fill></fills>"
    "<borders count=\"1\"><border><left/><right/><top/><bottom/><diagonal/></border></borders>"
    "<cellStyleXfs count=\"1\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\"/></cellStyleXfs>"
    "<cellXfs count=\"1\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\"/></cellXfs>"
    "<cellStyles count=\"1\"><cellStyle name=\"Normal\" xfId=\"0\" builtinId=\"0\"/></cellStyles>"
    "</styleSheet>";

static const char ROOT_RELS[] = XML_HEAD
    "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
    "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" Target=\"xl/workbook.xml\"/>"
    "</Relationships>";

int build_xlsx(const char *in, size_t n, Zip *z) {
    Sheet **sheets = calloc(MAX_SHEETS, sizeof *sheets);
    size_t count = 0;
    int status = 0;
    if (!sheets) return 5;

    Sheet *cur_sheet = NULL;
    const char *cur = in, *end = in + n;
    Line line;
    while (next_line(&cur, end, &line)) {
        if (line.n >= 1 && line.p[0] == '\\') {
            line.p++; line.n--;                                  /* plain row */
        } else if (line.n >= 2 && line.p[0] == '@' && line.p[1] == '@') {
            const char *name = line.p + 2;
            size_t len = line.n - 2;
            cur_sheet = new_sheet(sheets, &count, name, len);
            if (!cur_sheet && count >= MAX_SHEETS) break;        /* too many sheets: stop reading */
            continue;
        }
        if (!cur_sheet) cur_sheet = new_sheet(sheets, &count, "Sheet1", 6);
        if (!cur_sheet) { status = 5; break; }
        if (cur_sheet->row_count >= MAX_ROWS) continue;
        add_row(cur_sheet, line.p, line.n);
    }

    unsigned long cells = 0;
    for (size_t i = 0; i < count; i++) cells += sheets[i]->cell_count;
    if (status == 0 && cells == 0) status = 4;

    if (status == 0) {
        Buf types, wb, wb_rels;
        buf_init(&types); buf_init(&wb); buf_init(&wb_rels);
        buf_puts(&types, XML_HEAD "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
            "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
            "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
            "<Override PartName=\"/xl/workbook.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml\"/>"
            "<Override PartName=\"/xl/styles.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.styles+xml\"/>");
        buf_puts(&wb, XML_HEAD "<workbook " NS_MAIN " " NS_REL "><sheets>");
        buf_puts(&wb_rels, XML_HEAD "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">");

        for (size_t i = 0; i < count; i++) {
            buf_printf(&types, "<Override PartName=\"/xl/worksheets/sheet%zu.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml\"/>", i + 1);
            buf_printf(&wb, "<sheet name=\"");
            xml_text(&wb, sheets[i]->name, strlen(sheets[i]->name), 1);
            buf_printf(&wb, "\" sheetId=\"%zu\" r:id=\"rId%zu\"/>", i + 1, i + 1);
            buf_printf(&wb_rels, "<Relationship Id=\"rId%zu\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet\" Target=\"worksheets/sheet%zu.xml\"/>", i + 1, i + 1);
        }
        buf_puts(&types, "</Types>");
        buf_puts(&wb, "</sheets></workbook>");
        buf_printf(&wb_rels, "<Relationship Id=\"rId%zu\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles\" Target=\"styles.xml\"/></Relationships>", count + 1);

        zip_add(z, "[Content_Types].xml", types.data, types.len);
        zip_add(z, "_rels/.rels", ROOT_RELS, strlen(ROOT_RELS));
        zip_add(z, "xl/workbook.xml", wb.data, wb.len);
        zip_add(z, "xl/_rels/workbook.xml.rels", wb_rels.data, wb_rels.len);
        zip_add(z, "xl/styles.xml", STYLES, strlen(STYLES));
        if (types.failed || wb.failed || wb_rels.failed) status = 5;
        buf_free(&types); buf_free(&wb); buf_free(&wb_rels);

        for (size_t i = 0; i < count && status == 0; i++) {
            Sheet *s = sheets[i];
            Buf xml;
            char path[48];
            buf_init(&xml);
            buf_puts(&xml, XML_HEAD "<worksheet " NS_MAIN ">");
            if (s->max_col > 0) {
                buf_puts(&xml, "<cols>");
                for (int c = 0; c < s->max_col; c++) {
                    int w = s->widths[c] < 8 ? 8 : (s->widths[c] > 60 ? 60 : s->widths[c]);
                    buf_printf(&xml, "<col min=\"%d\" max=\"%d\" width=\"%.1f\" customWidth=\"1\"/>", c + 1, c + 1, w * 1.1 + 2);
                }
                buf_puts(&xml, "</cols>");
            }
            buf_puts(&xml, "<sheetData>");
            buf_put(&xml, s->rows.data, s->rows.len);
            buf_puts(&xml, "</sheetData></worksheet>");
            snprintf(path, sizeof path, "xl/worksheets/sheet%zu.xml", i + 1);
            if (xml.failed) status = 5;
            else zip_add(z, path, xml.data, xml.len);
            buf_free(&xml);
        }
    }

    for (size_t i = 0; i < count; i++) { buf_free(&sheets[i]->rows); free(sheets[i]); }
    free(sheets);
    return status;
}
