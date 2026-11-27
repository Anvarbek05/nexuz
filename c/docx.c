/* Word (.docx). Input: one line = one paragraph.
 *   "#1 text" "#2 text" "#3 text"   headings          a line with only a form feed (\f)   page break
 *   an empty line                   empty paragraph    a TAB inside a line                  a Word tab stop
 *   a line that starts with a backslash is plain text: the backslash is dropped and nothing after it is a command
 *   (so a paragraph that really begins with "#1 " is written as "\#1 ..."). */
#include <string.h>

#include "office.h"
#include "xml.h"

#define NS_W "xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\""
#define XML_HEAD "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"

static const char CONTENT_TYPES[] = XML_HEAD
    "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
    "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
    "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
    "<Override PartName=\"/word/document.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml\"/>"
    "<Override PartName=\"/word/styles.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.styles+xml\"/>"
    "</Types>";

static const char ROOT_RELS[] = XML_HEAD
    "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
    "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" Target=\"word/document.xml\"/>"
    "</Relationships>";

static const char DOC_RELS[] = XML_HEAD
    "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
    "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles\" Target=\"styles.xml\"/>"
    "</Relationships>";

static const char STYLES[] = XML_HEAD
    "<w:styles " NS_W ">"
    "<w:docDefaults>"
    "<w:rPrDefault><w:rPr><w:rFonts w:ascii=\"Calibri\" w:hAnsi=\"Calibri\" w:eastAsia=\"Calibri\" w:cs=\"Calibri\"/>"
    "<w:sz w:val=\"22\"/><w:szCs w:val=\"22\"/></w:rPr></w:rPrDefault>"
    "<w:pPrDefault><w:pPr><w:spacing w:after=\"120\" w:line=\"264\" w:lineRule=\"auto\"/></w:pPr></w:pPrDefault>"
    "</w:docDefaults>"
    "<w:style w:type=\"paragraph\" w:default=\"1\" w:styleId=\"Normal\"><w:name w:val=\"Normal\"/><w:qFormat/></w:style>"
    "<w:style w:type=\"paragraph\" w:styleId=\"Heading1\"><w:name w:val=\"heading 1\"/><w:basedOn w:val=\"Normal\"/><w:next w:val=\"Normal\"/><w:qFormat/>"
    "<w:pPr><w:keepNext/><w:spacing w:before=\"360\" w:after=\"120\"/><w:outlineLvl w:val=\"0\"/></w:pPr><w:rPr><w:b/><w:sz w:val=\"36\"/><w:szCs w:val=\"36\"/></w:rPr></w:style>"
    "<w:style w:type=\"paragraph\" w:styleId=\"Heading2\"><w:name w:val=\"heading 2\"/><w:basedOn w:val=\"Normal\"/><w:next w:val=\"Normal\"/><w:qFormat/>"
    "<w:pPr><w:keepNext/><w:spacing w:before=\"240\" w:after=\"100\"/><w:outlineLvl w:val=\"1\"/></w:pPr><w:rPr><w:b/><w:sz w:val=\"30\"/><w:szCs w:val=\"30\"/></w:rPr></w:style>"
    "<w:style w:type=\"paragraph\" w:styleId=\"Heading3\"><w:name w:val=\"heading 3\"/><w:basedOn w:val=\"Normal\"/><w:next w:val=\"Normal\"/><w:qFormat/>"
    "<w:pPr><w:keepNext/><w:spacing w:before=\"200\" w:after=\"80\"/><w:outlineLvl w:val=\"2\"/></w:pPr><w:rPr><w:b/><w:sz w:val=\"26\"/><w:szCs w:val=\"26\"/></w:rPr></w:style>"
    "</w:styles>";

/* The text of one paragraph: runs separated by Word tab stops. */
static void put_runs(Buf *out, const char *s, size_t n) {
    size_t start = 0;
    for (size_t i = 0; i <= n; i++) {
        if (i == n || s[i] == '\t') {
            if (i > start) {
                buf_puts(out, "<w:r><w:t xml:space=\"preserve\">");
                xml_text(out, s + start, i - start, 0);
                buf_puts(out, "</w:t></w:r>");
            }
            if (i < n) buf_puts(out, "<w:r><w:tab/></w:r>");
            start = i + 1;
        }
    }
}

int build_docx(const char *in, size_t n, Zip *z) {
    Buf doc;
    buf_init(&doc);
    buf_puts(&doc, XML_HEAD "<w:document " NS_W "><w:body>");

    size_t paragraphs = 0;
    const char *cur = in, *end = in + n;
    Line line;
    while (next_line(&cur, end, &line)) {
        if (is_page_break(&line)) {
            buf_puts(&doc, "<w:p><w:r><w:br w:type=\"page\"/></w:r></w:p>");
            continue;
        }
        const char *text = line.p;
        size_t len = line.n;
        int level = 0;
        if (len >= 1 && text[0] == '\\') {
            text++; len--;
        } else if (len >= 3 && text[0] == '#' && text[1] >= '1' && text[1] <= '3' && text[2] == ' ') {
            level = text[1] - '0';
            text += 3; len -= 3;
        }
        buf_puts(&doc, "<w:p>");
        if (level) buf_printf(&doc, "<w:pPr><w:pStyle w:val=\"Heading%d\"/></w:pPr>", level);
        put_runs(&doc, text, len);
        buf_puts(&doc, "</w:p>");
        if (len > 0) paragraphs++;
    }
    if (paragraphs == 0) { buf_free(&doc); return 4; }

    /* A4 page with 2 cm margins */
    buf_puts(&doc, "<w:sectPr><w:pgSz w:w=\"11906\" w:h=\"16838\"/>"
                   "<w:pgMar w:top=\"1134\" w:right=\"1134\" w:bottom=\"1134\" w:left=\"1134\" w:header=\"708\" w:footer=\"708\" w:gutter=\"0\"/>"
                   "</w:sectPr></w:body></w:document>");
    if (doc.failed) { buf_free(&doc); return 5; }

    zip_add(z, "[Content_Types].xml", CONTENT_TYPES, strlen(CONTENT_TYPES));
    zip_add(z, "_rels/.rels", ROOT_RELS, strlen(ROOT_RELS));
    zip_add(z, "word/document.xml", doc.data, doc.len);
    zip_add(z, "word/styles.xml", STYLES, strlen(STYLES));
    zip_add(z, "word/_rels/document.xml.rels", DOC_RELS, strlen(DOC_RELS));
    buf_free(&doc);
    return 0;
}
