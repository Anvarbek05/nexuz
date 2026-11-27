/* PowerPoint (.pptx). Input: slides are separated by a line with only a form feed (\f).
 * In each slide the first non-empty line is the title and every other non-empty line is a bullet point. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "office.h"
#include "xml.h"

#define XML_HEAD "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
#define NS_A "xmlns:a=\"http://schemas.openxmlformats.org/drawingml/2006/main\""
#define NS_R "xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\""
#define NS_P "xmlns:p=\"http://schemas.openxmlformats.org/presentationml/2006/main\""
#define REL_NS "http://schemas.openxmlformats.org/officeDocument/2006/relationships"
#define MAX_SLIDES 1000
#define MAX_TITLE_CHARS 200
#define MAX_BULLET_CHARS 1200

/* ---------------------------------------------------------------- fixed parts (theme, master, layout) */
static const char ROOT_RELS[] = XML_HEAD
    "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
    "<Relationship Id=\"rId1\" Type=\"" REL_NS "/officeDocument\" Target=\"ppt/presentation.xml\"/>"
    "</Relationships>";

static const char THEME[] = XML_HEAD
    "<a:theme " NS_A " name=\"Nexuz\"><a:themeElements>"
    "<a:clrScheme name=\"Nexuz\">"
    "<a:dk1><a:srgbClr val=\"10243E\"/></a:dk1><a:lt1><a:srgbClr val=\"FFFFFF\"/></a:lt1>"
    "<a:dk2><a:srgbClr val=\"1F3A5F\"/></a:dk2><a:lt2><a:srgbClr val=\"EEF3F7\"/></a:lt2>"
    "<a:accent1><a:srgbClr val=\"0B7A75\"/></a:accent1><a:accent2><a:srgbClr val=\"E8A317\"/></a:accent2>"
    "<a:accent3><a:srgbClr val=\"3B6EA5\"/></a:accent3><a:accent4><a:srgbClr val=\"C0504D\"/></a:accent4>"
    "<a:accent5><a:srgbClr val=\"7F6BB3\"/></a:accent5><a:accent6><a:srgbClr val=\"4F9D69\"/></a:accent6>"
    "<a:hlink><a:srgbClr val=\"0B7A75\"/></a:hlink><a:folHlink><a:srgbClr val=\"7F6BB3\"/></a:folHlink>"
    "</a:clrScheme>"
    "<a:fontScheme name=\"Nexuz\">"
    "<a:majorFont><a:latin typeface=\"Calibri\"/><a:ea typeface=\"\"/><a:cs typeface=\"\"/></a:majorFont>"
    "<a:minorFont><a:latin typeface=\"Calibri\"/><a:ea typeface=\"\"/><a:cs typeface=\"\"/></a:minorFont>"
    "</a:fontScheme>"
    "<a:fmtScheme name=\"Nexuz\">"
    "<a:fillStyleLst>"
    "<a:solidFill><a:schemeClr val=\"phClr\"/></a:solidFill>"
    "<a:solidFill><a:schemeClr val=\"phClr\"/></a:solidFill>"
    "<a:solidFill><a:schemeClr val=\"phClr\"/></a:solidFill>"
    "</a:fillStyleLst>"
    "<a:lnStyleLst>"
    "<a:ln w=\"9525\"><a:solidFill><a:schemeClr val=\"phClr\"/></a:solidFill></a:ln>"
    "<a:ln w=\"25400\"><a:solidFill><a:schemeClr val=\"phClr\"/></a:solidFill></a:ln>"
    "<a:ln w=\"38100\"><a:solidFill><a:schemeClr val=\"phClr\"/></a:solidFill></a:ln>"
    "</a:lnStyleLst>"
    "<a:effectStyleLst><a:effectStyle><a:effectLst/></a:effectStyle><a:effectStyle><a:effectLst/></a:effectStyle><a:effectStyle><a:effectLst/></a:effectStyle></a:effectStyleLst>"
    "<a:bgFillStyleLst>"
    "<a:solidFill><a:schemeClr val=\"phClr\"/></a:solidFill>"
    "<a:solidFill><a:schemeClr val=\"phClr\"/></a:solidFill>"
    "<a:solidFill><a:schemeClr val=\"phClr\"/></a:solidFill>"
    "</a:bgFillStyleLst>"
    "</a:fmtScheme>"
    "</a:themeElements></a:theme>";

/* The title and body placeholders of the master and the layout share these positions (16:9 slide, 12192000 x 6858000 EMU). */
#define TITLE_XFRM "<a:xfrm><a:off x=\"609600\" y=\"365125\"/><a:ext cx=\"10972800\" cy=\"1143000\"/></a:xfrm>"
#define BODY_XFRM  "<a:xfrm><a:off x=\"609600\" y=\"1600200\"/><a:ext cx=\"10972800\" cy=\"4525963\"/></a:xfrm>"

static const char MASTER[] = XML_HEAD
    "<p:sldMaster " NS_A " " NS_R " " NS_P ">"
    "<p:cSld><p:bg><p:bgRef idx=\"1001\"><a:schemeClr val=\"bg1\"/></p:bgRef></p:bg><p:spTree>"
    "<p:nvGrpSpPr><p:cNvPr id=\"1\" name=\"\"/><p:cNvGrpSpPr/><p:nvPr/></p:nvGrpSpPr>"
    "<p:grpSpPr><a:xfrm><a:off x=\"0\" y=\"0\"/><a:ext cx=\"0\" cy=\"0\"/><a:chOff x=\"0\" y=\"0\"/><a:chExt cx=\"0\" cy=\"0\"/></a:xfrm></p:grpSpPr>"
    "<p:sp><p:nvSpPr><p:cNvPr id=\"2\" name=\"Title\"/><p:cNvSpPr><a:spLocks noGrp=\"1\"/></p:cNvSpPr><p:nvPr><p:ph type=\"title\"/></p:nvPr></p:nvSpPr>"
    "<p:spPr>" TITLE_XFRM "<a:prstGeom prst=\"rect\"><a:avLst/></a:prstGeom></p:spPr>"
    "<p:txBody><a:bodyPr anchor=\"ctr\"><a:normAutofit/></a:bodyPr><a:lstStyle/><a:p><a:endParaRPr lang=\"en-US\"/></a:p></p:txBody></p:sp>"
    "<p:sp><p:nvSpPr><p:cNvPr id=\"3\" name=\"Body\"/><p:cNvSpPr><a:spLocks noGrp=\"1\"/></p:cNvSpPr><p:nvPr><p:ph type=\"body\" idx=\"1\"/></p:nvPr></p:nvSpPr>"
    "<p:spPr>" BODY_XFRM "<a:prstGeom prst=\"rect\"><a:avLst/></a:prstGeom></p:spPr>"
    "<p:txBody><a:bodyPr><a:normAutofit/></a:bodyPr><a:lstStyle/><a:p><a:endParaRPr lang=\"en-US\"/></a:p></p:txBody></p:sp>"
    "</p:spTree></p:cSld>"
    "<p:clrMap bg1=\"lt1\" tx1=\"dk1\" bg2=\"lt2\" tx2=\"dk2\" accent1=\"accent1\" accent2=\"accent2\" accent3=\"accent3\" accent4=\"accent4\" accent5=\"accent5\" accent6=\"accent6\" hlink=\"hlink\" folHlink=\"folHlink\"/>"
    "<p:sldLayoutIdLst><p:sldLayoutId id=\"2147483649\" r:id=\"rId1\"/></p:sldLayoutIdLst>"
    "<p:txStyles>"
    "<p:titleStyle><a:lvl1pPr algn=\"l\"><a:defRPr sz=\"3600\" b=\"1\"><a:solidFill><a:schemeClr val=\"tx1\"/></a:solidFill><a:latin typeface=\"+mj-lt\"/></a:defRPr></a:lvl1pPr></p:titleStyle>"
    "<p:bodyStyle><a:lvl1pPr marL=\"342900\" indent=\"-342900\"><a:buFont typeface=\"Arial\"/><a:buChar char=\"&#8226;\"/><a:defRPr sz=\"2000\"><a:solidFill><a:schemeClr val=\"tx1\"/></a:solidFill><a:latin typeface=\"+mn-lt\"/></a:defRPr></a:lvl1pPr></p:bodyStyle>"
    "<p:otherStyle><a:defPPr><a:defRPr lang=\"en-US\"/></a:defPPr></p:otherStyle>"
    "</p:txStyles></p:sldMaster>";

static const char MASTER_RELS[] = XML_HEAD
    "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
    "<Relationship Id=\"rId1\" Type=\"" REL_NS "/slideLayout\" Target=\"../slideLayouts/slideLayout1.xml\"/>"
    "<Relationship Id=\"rId2\" Type=\"" REL_NS "/theme\" Target=\"../theme/theme1.xml\"/>"
    "</Relationships>";

static const char LAYOUT[] = XML_HEAD
    "<p:sldLayout " NS_A " " NS_R " " NS_P " type=\"obj\" preserve=\"1\">"
    "<p:cSld name=\"Title and Content\"><p:spTree>"
    "<p:nvGrpSpPr><p:cNvPr id=\"1\" name=\"\"/><p:cNvGrpSpPr/><p:nvPr/></p:nvGrpSpPr>"
    "<p:grpSpPr><a:xfrm><a:off x=\"0\" y=\"0\"/><a:ext cx=\"0\" cy=\"0\"/><a:chOff x=\"0\" y=\"0\"/><a:chExt cx=\"0\" cy=\"0\"/></a:xfrm></p:grpSpPr>"
    "<p:sp><p:nvSpPr><p:cNvPr id=\"2\" name=\"Title\"/><p:cNvSpPr><a:spLocks noGrp=\"1\"/></p:cNvSpPr><p:nvPr><p:ph type=\"title\"/></p:nvPr></p:nvSpPr><p:spPr/>"
    "<p:txBody><a:bodyPr/><a:lstStyle/><a:p><a:endParaRPr lang=\"en-US\"/></a:p></p:txBody></p:sp>"
    "<p:sp><p:nvSpPr><p:cNvPr id=\"3\" name=\"Content\"/><p:cNvSpPr><a:spLocks noGrp=\"1\"/></p:cNvSpPr><p:nvPr><p:ph idx=\"1\"/></p:nvPr></p:nvSpPr><p:spPr/>"
    "<p:txBody><a:bodyPr/><a:lstStyle/><a:p><a:endParaRPr lang=\"en-US\"/></a:p></p:txBody></p:sp>"
    "</p:spTree></p:cSld><p:clrMapOvr><a:masterClrMapping/></p:clrMapOvr></p:sldLayout>";

static const char LAYOUT_RELS[] = XML_HEAD
    "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
    "<Relationship Id=\"rId1\" Type=\"" REL_NS "/slideMaster\" Target=\"../slideMasters/slideMaster1.xml\"/>"
    "</Relationships>";

static const char SLIDE_RELS[] = XML_HEAD
    "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
    "<Relationship Id=\"rId1\" Type=\"" REL_NS "/slideLayout\" Target=\"../slideLayouts/slideLayout1.xml\"/>"
    "</Relationships>";

/* ---------------------------------------------------------------- one slide */
typedef struct { const char *p; size_t n; } Span;

/* Font size for the body: the more text, the smaller. (PowerPoint's own "shrink text" only works after someone edits the slide.) */
static int body_font_size(size_t chars, size_t bullets) {
    if (chars <= 500 && bullets <= 6) return 2000;
    if (chars <= 900 && bullets <= 9) return 1800;
    if (chars <= 1500 && bullets <= 12) return 1600;
    if (chars <= 2400) return 1400;
    return 1200;
}

static void put_slide(Buf *x, const Span *title, const Span *bullets, size_t bullet_count) {
    size_t chars = 0;
    for (size_t i = 0; i < bullet_count; i++) chars += utf8_chars(bullets[i].p, bullets[i].n);
    int size = body_font_size(chars, bullet_count);

    buf_puts(x, XML_HEAD "<p:sld " NS_A " " NS_R " " NS_P "><p:cSld><p:spTree>"
        "<p:nvGrpSpPr><p:cNvPr id=\"1\" name=\"\"/><p:cNvGrpSpPr/><p:nvPr/></p:nvGrpSpPr>"
        "<p:grpSpPr><a:xfrm><a:off x=\"0\" y=\"0\"/><a:ext cx=\"0\" cy=\"0\"/><a:chOff x=\"0\" y=\"0\"/><a:chExt cx=\"0\" cy=\"0\"/></a:xfrm></p:grpSpPr>"
        "<p:sp><p:nvSpPr><p:cNvPr id=\"2\" name=\"Title\"/><p:cNvSpPr><a:spLocks noGrp=\"1\"/></p:cNvSpPr><p:nvPr><p:ph type=\"title\"/></p:nvPr></p:nvSpPr>"
        "<p:spPr>" TITLE_XFRM "</p:spPr>"
        "<p:txBody><a:bodyPr><a:normAutofit/></a:bodyPr><a:lstStyle/><a:p><a:r><a:rPr lang=\"en-US\" dirty=\"0\"/><a:t>");
    xml_text(x, title->p, title->n, 0);
    buf_puts(x, "</a:t></a:r></a:p></p:txBody></p:sp>");

    if (bullet_count > 0) {
        buf_puts(x, "<p:sp><p:nvSpPr><p:cNvPr id=\"3\" name=\"Content\"/><p:cNvSpPr><a:spLocks noGrp=\"1\"/></p:cNvSpPr><p:nvPr><p:ph idx=\"1\"/></p:nvPr></p:nvSpPr>"
                   "<p:spPr>" BODY_XFRM "</p:spPr><p:txBody><a:bodyPr><a:normAutofit/></a:bodyPr><a:lstStyle/>");
        for (size_t i = 0; i < bullet_count; i++) {
            buf_puts(x, "<a:p><a:pPr marL=\"342900\" indent=\"-342900\"><a:buFont typeface=\"Arial\"/><a:buChar char=\"&#8226;\"/></a:pPr>");
            buf_printf(x, "<a:r><a:rPr lang=\"en-US\" sz=\"%d\" dirty=\"0\"/><a:t>", size);
            xml_text(x, bullets[i].p, bullets[i].n, 0);
            buf_puts(x, "</a:t></a:r></a:p>");
        }
        buf_puts(x, "</p:txBody></p:sp>");
    }
    buf_puts(x, "</p:spTree></p:cSld><p:clrMapOvr><a:masterClrMapping/></p:clrMapOvr></p:sld>");
}

int build_pptx(const char *in, size_t n, Zip *z) {
    Buf types, pres, pres_rels;
    buf_init(&types); buf_init(&pres); buf_init(&pres_rels);

    /* Slide files are written as we go; the lists that mention them are finished at the end. */
    size_t slides = 0;
    Buf *slide_xml = calloc(MAX_SLIDES, sizeof *slide_xml);     /* every slide is kept until the end, so that
                                                                   [Content_Types].xml can be the first file in the zip */
    int status = slide_xml ? 0 : 5;
    Span title = {0, 0};
    Span *bullets = NULL;
    size_t bullet_count = 0, bullet_cap = 0;
    int have_title = 0;

    const char *cur = in, *end = in + n;
    Line line;
    int more = 1;
    while (more && status == 0) {
        more = next_line(&cur, end, &line);
        int flush = !more || is_page_break(&line);
        if (more && !is_page_break(&line) && line.n > 0) {
            /* a line made only of spaces and tabs is empty */
            size_t k = 0;
            while (k < line.n && (line.p[k] == ' ' || line.p[k] == '\t')) k++;
            if (k < line.n) {
                size_t len = line.n;
                const char *p = line.p + k;
                len -= k;
                if (!have_title) {
                    size_t cut = utf8_prefix(p, len, MAX_TITLE_CHARS);
                    title.p = p; title.n = cut; have_title = 1;
                } else {
                    if (bullet_count == bullet_cap) {
                        size_t cap = bullet_cap ? bullet_cap * 2 : 16;
                        Span *b = realloc(bullets, cap * sizeof *b);
                        if (!b) { status = 5; break; }
                        bullets = b; bullet_cap = cap;
                    }
                    bullets[bullet_count].p = p;
                    bullets[bullet_count].n = utf8_prefix(p, len, MAX_BULLET_CHARS);
                    bullet_count++;
                }
            }
        }
        if (flush) {
            if (have_title && slides < MAX_SLIDES) {
                Buf *x = &slide_xml[slides++];
                buf_init(x);
                put_slide(x, &title, bullets, bullet_count);
                if (x->failed) status = 5;
            }
            have_title = 0; bullet_count = 0;
        }
    }
    free(bullets);

    if (status == 0 && slides == 0) status = 4;
    for (size_t i = 0; i < slides && status == 0; i++) if (slide_xml[i].failed) status = 5;
    if (status == 0) {
        buf_puts(&types, XML_HEAD "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
            "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
            "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
            "<Override PartName=\"/ppt/presentation.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.presentationml.presentation.main+xml\"/>"
            "<Override PartName=\"/ppt/slideMasters/slideMaster1.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.presentationml.slideMaster+xml\"/>"
            "<Override PartName=\"/ppt/slideLayouts/slideLayout1.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.presentationml.slideLayout+xml\"/>"
            "<Override PartName=\"/ppt/theme/theme1.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.theme+xml\"/>");
        buf_puts(&pres, XML_HEAD "<p:presentation " NS_A " " NS_R " " NS_P ">"
            "<p:sldMasterIdLst><p:sldMasterId id=\"2147483648\" r:id=\"rId1\"/></p:sldMasterIdLst><p:sldIdLst>");
        buf_puts(&pres_rels, XML_HEAD "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
            "<Relationship Id=\"rId1\" Type=\"" REL_NS "/slideMaster\" Target=\"slideMasters/slideMaster1.xml\"/>");
        for (size_t i = 1; i <= slides; i++) {
            buf_printf(&types, "<Override PartName=\"/ppt/slides/slide%zu.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.presentationml.slide+xml\"/>", i);
            buf_printf(&pres, "<p:sldId id=\"%zu\" r:id=\"rId%zu\"/>", 255 + i, i + 1);
            buf_printf(&pres_rels, "<Relationship Id=\"rId%zu\" Type=\"" REL_NS "/slide\" Target=\"slides/slide%zu.xml\"/>", i + 1, i);
        }
        buf_puts(&types, "</Types>");
        buf_puts(&pres, "</p:sldIdLst><p:sldSz cx=\"12192000\" cy=\"6858000\"/><p:notesSz cx=\"6858000\" cy=\"9144000\"/></p:presentation>");
        buf_printf(&pres_rels, "<Relationship Id=\"rId%zu\" Type=\"" REL_NS "/theme\" Target=\"theme/theme1.xml\"/></Relationships>", slides + 2);

        if (types.failed || pres.failed || pres_rels.failed) status = 5;
        else {
            zip_add(z, "[Content_Types].xml", types.data, types.len);
            zip_add(z, "_rels/.rels", ROOT_RELS, strlen(ROOT_RELS));
            zip_add(z, "ppt/presentation.xml", pres.data, pres.len);
            zip_add(z, "ppt/_rels/presentation.xml.rels", pres_rels.data, pres_rels.len);
            zip_add(z, "ppt/slideMasters/slideMaster1.xml", MASTER, strlen(MASTER));
            zip_add(z, "ppt/slideMasters/_rels/slideMaster1.xml.rels", MASTER_RELS, strlen(MASTER_RELS));
            zip_add(z, "ppt/slideLayouts/slideLayout1.xml", LAYOUT, strlen(LAYOUT));
            zip_add(z, "ppt/slideLayouts/_rels/slideLayout1.xml.rels", LAYOUT_RELS, strlen(LAYOUT_RELS));
            zip_add(z, "ppt/theme/theme1.xml", THEME, strlen(THEME));
            for (size_t i = 0; i < slides; i++) {
                char path[64];
                snprintf(path, sizeof path, "ppt/slides/slide%zu.xml", i + 1);
                zip_add(z, path, slide_xml[i].data, slide_xml[i].len);
                snprintf(path, sizeof path, "ppt/slides/_rels/slide%zu.xml.rels", i + 1);
                zip_add(z, path, SLIDE_RELS, strlen(SLIDE_RELS));
            }
        }
    }
    for (size_t i = 0; i < slides; i++) buf_free(&slide_xml[i]);
    free(slide_xml);
    buf_free(&types); buf_free(&pres); buf_free(&pres_rels);
    return status;
}
