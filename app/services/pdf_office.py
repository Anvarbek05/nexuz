"""PDF to Word, Excel and PowerPoint.

PyMuPDF reads the PDF (text, font sizes, tables). The C program nexoffice (see c/) writes the new file.
What is kept: the text and its reading order, headings (guessed from big letters), and tables. What is not kept:
pictures, colours, exact positions. A scanned PDF (only pictures of pages) has no text to convert.
"""
import re
from collections import Counter
from dataclasses import dataclass

import pymupdf

from app.services import office
from app.services.pdf_tools import PdfToolError, open_pdf

MAX_PAGES = {"docx": 300, "xlsx": 60, "pptx": 150}     # table search is slow, so Excel allows fewer pages
BULLET_CHARS = 350                                    # one PowerPoint bullet; longer paragraphs are cut at a sentence or word
SLIDE_BULLETS = 8
SLIDE_CHARS = 1100

_NOT_TEXT = re.compile(r"[\x00-\x1f\x7f-\x9f\u2028\u2029\ufeff]")      # tab, new line, form feed and other control characters


def clean(text: str) -> str:
    """One line of plain text: control characters become spaces and runs of spaces become one."""
    return " ".join(_NOT_TEXT.sub(" ", text or "").split())


@dataclass
class Block:
    text: str
    size: float
    lines: int


def read_blocks(page) -> list[Block]:
    """The text blocks of a page in reading order."""
    blocks = []
    for raw in page.get_text("dict", sort=True)["blocks"]:
        if raw.get("type") != 0:                 # 0 = text, 1 = picture
            continue
        parts, size = [], 0.0
        for line in raw["lines"]:
            parts.append("".join(span["text"] for span in line["spans"]))
            size = max([size] + [span["size"] for span in line["spans"] if span["text"].strip()])
        text = clean(" ".join(parts))
        if text:
            blocks.append(Block(text, size, len(raw["lines"])))
    return blocks


def body_size(pages: list[list[Block]]) -> float:
    """The letter size most of the text uses."""
    weight = Counter()
    for blocks in pages:
        for b in blocks:
            weight[round(b.size, 1)] += len(b.text)
    return weight.most_common(1)[0][0] if weight else 11.0


def heading_level(block: Block, body: float) -> int:
    """1 or 2 for a short block with clearly bigger letters than the body text, else 0."""
    if block.lines > 2 or len(block.text) > 160 or body <= 0:
        return 0
    ratio = block.size / body
    return 1 if ratio >= 1.5 else 2 if ratio >= 1.2 else 0


def _open(data: bytes, kind: str):
    doc = open_pdf(data)
    limit = MAX_PAGES[kind]
    if len(doc) > limit:
        raise PdfToolError(f"This tool supports up to {limit} pages. This PDF has {len(doc)}", "too_many_pages",
                           max=limit, total=len(doc))
    return doc


def _no_text() -> PdfToolError:
    return PdfToolError("This PDF has no text to convert (it may be a scan)", "office_no_text")


# ---------------------------------------------------------------- Word
def pdf_to_word(data: bytes) -> bytes:
    doc = _open(data, "docx")
    pages = [read_blocks(page) for page in doc]
    body = body_size(pages)
    lines, count = [], 0
    for number, blocks in enumerate(pages):
        if number:
            lines.append("\f")                                  # a new page in Word for every page of the PDF
        for b in blocks:
            level = heading_level(b, body)
            text = b.text
            if re.match(r"(#[1-3] |\\)", text):                 # text that looks like a command is written as plain text
                text = "\\" + text
            lines.append(f"#{level} {text}" if level else text)
            count += 1
    if count == 0:
        raise _no_text()
    return office.build("docx", "\n".join(lines))


# ---------------------------------------------------------------- Excel
def table_cells(page, table) -> list[list[str]]:
    """The text of every cell. Each cell is read with the page's normal text reader (the same one that reads the page
    text), because table.extract() can split a word like "12.5" into pieces."""
    rows = []
    for row in table.rows:
        rows.append([clean(page.get_textbox(pymupdf.Rect(cell))) if cell else "" for cell in row.cells])
    return rows


def pdf_to_excel(data: bytes, page_label: str = "Page {n}") -> bytes:
    doc = _open(data, "xlsx")
    lines, tables = [], 0
    for number, page in enumerate(doc, 1):
        rows = []
        for table in page.find_tables().tables:
            cells = table_cells(page, table)
            if len(cells) < 2 or max((len(r) for r in cells), default=0) < 2:
                continue                                        # a single row or column is a box, not a table
            if rows:
                rows.append("")                                 # one empty row between two tables
            for r in cells:
                row = "\t".join(r)
                rows.append("\\" + row if row.startswith(("@@", "\\")) else row)
            tables += 1
        if rows:
            lines.append("@@ " + page_label.replace("{n}", str(number)))
            lines.extend(rows)
    if tables == 0:
        raise PdfToolError("No tables were found in this PDF", "pdf_no_tables")
    return office.build("xlsx", "\n".join(lines))


# ---------------------------------------------------------------- PowerPoint
def split_text(text: str, limit: int = BULLET_CHARS) -> list[str]:
    """Cut a long paragraph into pieces of at most `limit` characters, at a sentence end or a space if possible."""
    pieces = []
    while len(text) > limit:
        cut = max(text.rfind(". ", 0, limit), text.rfind("? ", 0, limit), text.rfind("! ", 0, limit)) + 1
        if cut < limit // 2:
            cut = text.rfind(" ", 0, limit)
        if cut < limit // 2:
            cut = limit
        pieces.append(text[:cut].strip())
        text = text[cut:].strip()
    if text:
        pieces.append(text)
    return pieces


def pdf_to_powerpoint(data: bytes, page_label: str = "Page {n}") -> bytes:
    doc = _open(data, "pptx")
    pages = [read_blocks(page) for page in doc]
    body = body_size(pages)
    lines, texts = [], 0
    for number, blocks in enumerate(pages, 1):
        title = None
        if blocks and (heading_level(blocks[0], body) or len(blocks[0].text) <= 90):
            title = split_text(blocks[0].text, 90)[0]
            blocks = blocks[1:]
        title = title or page_label.replace("{n}", str(number))
        bullets = [piece for b in blocks for piece in split_text(b.text)]
        texts += len(bullets) + (title != page_label.replace("{n}", str(number)))
        groups, current, chars = [], [], 0
        for bullet in bullets:                                   # a page with a lot of text becomes several slides
            if current and (len(current) >= SLIDE_BULLETS or chars + len(bullet) > SLIDE_CHARS):
                groups.append(current)
                current, chars = [], 0
            current.append(bullet)
            chars += len(bullet)
        groups.append(current)
        for k, group in enumerate(groups, 1):
            lines.append(title if k == 1 else f"{title} ({k})")
            lines.extend(group)
            lines.append("\f")
    if texts == 0:
        raise _no_text()
    return office.build("pptx", "\n".join(lines))
