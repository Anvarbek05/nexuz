"""The C program nexoffice (Word, Excel, PowerPoint files) and the PDF to Word / Excel / PowerPoint tools.

The tests compile c/*.c with the computer's C compiler first. If there is no compiler, they are skipped."""
import io
import random
import re
import shutil
import subprocess
import zipfile
from pathlib import Path

import sys

import pytest
fitz = pytest.importorskip("pymupdf", reason="run: pip install -r requirements-dev.txt")
from fastapi.testclient import TestClient

from app import config
from app.main import app
from app.services import office, pdf_office
from app.services.pdf_tools import PdfToolError

# These three only open the finished files. Without them the whole file is skipped, with a clear reason.
docx = pytest.importorskip("docx", reason="run: pip install -r requirements-dev.txt")
openpyxl = pytest.importorskip("openpyxl", reason="run: pip install -r requirements-dev.txt")
pptx = pytest.importorskip("pptx", reason="run: pip install -r requirements-dev.txt")

WINDOWS = sys.platform == "win32"
C_DIR = Path(__file__).resolve().parent.parent / "c"
SOURCES = [str(p) for p in sorted(C_DIR.glob("*.c"))]
client = TestClient(app)


def compiler():
    return shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")


@pytest.fixture(scope="session")
def engine_path(tmp_path_factory):
    cc = compiler()
    if not cc:
        pytest.skip("no C compiler on this computer")
    exe = tmp_path_factory.mktemp("nexoffice") / ("nexoffice.exe" if WINDOWS else "nexoffice")
    done = subprocess.run([cc, "-O2", "-std=gnu99" if WINDOWS else "-std=c99", "-Wall", "-Wextra", "-D_POSIX_C_SOURCE=200809L", "-o", str(exe), *SOURCES],
                          capture_output=True, text=True)
    assert done.returncode == 0, done.stderr
    return exe


@pytest.fixture(autouse=True)
def use_engine(monkeypatch, engine_path):
    monkeypatch.setenv("NEXOFFICE_BIN", str(engine_path))


def zip_of(data: bytes) -> zipfile.ZipFile:
    z = zipfile.ZipFile(io.BytesIO(data))
    assert z.testzip() is None
    return z


# ---------------------------------------------------------------- the C program: Word
def test_docx_headings_paragraphs_tabs_and_page_breaks():
    data = office.build("docx", "#1 Title\nFirst paragraph.\n\n#2 Sub\nA\tB\n\f\n#3 Next page\nEnd")
    d = docx.Document(io.BytesIO(data))
    assert [(p.style.name, p.text) for p in d.paragraphs if p.text] == [
        ("Heading 1", "Title"), ("Normal", "First paragraph."), ("Heading 2", "Sub"), ("Normal", "A\tB"),
        ("Heading 3", "Next page"), ("Normal", "End")]
    assert b'w:br w:type="page"' in zip_of(data).read("word/document.xml")


def test_docx_backslash_makes_a_line_plain_text():
    d = docx.Document(io.BytesIO(office.build("docx", "\\#1 not a heading\n\\\\two\n#1 real")))
    assert [(p.style.name, p.text) for p in d.paragraphs] == [("Normal", "#1 not a heading"), ("Normal", "\\two"), ("Heading 1", "real")]


def test_docx_text_is_made_safe_for_xml():
    """Broken bytes go straight to the C program (Python would have refused to encode them)."""
    raw = b"ok a & b <c> \"q\" \x01\x08 bad\xff\xfe bytes \xed\xa0\x80 " + "Oʻzbek Ўзбек 日本 😀".encode()
    out = subprocess.run([str(office.binary()), "docx"], input=raw, capture_output=True)
    assert out.returncode == 0
    text = docx.Document(io.BytesIO(out.stdout)).paragraphs[0].text
    assert "a & b <c> \"q\"" in text and "\x01" not in text and "\x08" not in text
    assert text.count("\ufffd") == 5                       # one for each broken byte: 0xFF, 0xFE and the 3 bytes of a lone surrogate
    assert "Oʻzbek Ўзбек 日本 😀" in text


def test_docx_accepts_windows_line_ends():
    d = docx.Document(io.BytesIO(office.build("docx", "one\r\ntwo\r\n")))
    assert [p.text for p in d.paragraphs] == ["one", "two"]


# ---------------------------------------------------------------- the C program: Excel
def sheet_rows(ws):
    return [[c.value for c in row] for row in ws.iter_rows()]


def test_xlsx_numbers_text_and_sheets():
    data = office.build("xlsx", "Name\tAge\tNote\nAli\t25\t=1+1\nVali\t007\t-3.5\nBig\t1234567890123456\t0.25\n\n@@ Second\nx\t2")
    wb = openpyxl.load_workbook(io.BytesIO(data))
    assert wb.sheetnames == ["Sheet1", "Second"]
    assert sheet_rows(wb["Sheet1"]) == [
        ["Name", "Age", "Note"], ["Ali", 25, "=1+1"], ["Vali", "007", -3.5], ["Big", "1234567890123456", 0.25]]
    assert sheet_rows(wb["Second"]) == [["x", 2]]
    z = zipfile.ZipFile(io.BytesIO(data))
    assert b"<f>" not in z.read("xl/worksheets/sheet1.xml")           # a text cell can never be a formula


def test_xlsx_backslash_row_is_not_a_sheet_command():
    wb = openpyxl.load_workbook(io.BytesIO(office.build("xlsx", "\\@@ not a sheet\tx\n@@ Real\n\\\\a\tb")))
    assert wb.sheetnames == ["Sheet1", "Real"]
    assert sheet_rows(wb["Sheet1"]) == [["@@ not a sheet", "x"]] and sheet_rows(wb["Real"]) == [["\\a", "b"]]


def test_xlsx_sheet_names_follow_excels_rules():
    names = ["History", "history", "a:b*c?[d]/e\\f", "x" * 50, "Dup", "dup", "'quoted'", "Ўзбек" * 10, ""]
    text = "".join(f"@@ {n}\nv\n" for n in names)
    wb = openpyxl.load_workbook(io.BytesIO(office.build("xlsx", text)))
    got = wb.sheetnames
    assert len(got) == len(names) and len({g.lower() for g in got}) == len(got)          # all different, ignoring capitals
    assert all(1 <= len(g) <= 31 and not re.search(r"[\[\]:*?/\\]", g) and not g.startswith("'") for g in got)
    assert "a bc" not in got and "abcdef" in got and got[3] == "x" * 31


def test_xlsx_limits_are_kept():
    wb = openpyxl.load_workbook(io.BytesIO(office.build("xlsx", "\t" * 16384 + "lost\n" + "x" * 40000 + "\tkept")))
    ws = wb.active
    assert ws.max_column == 2 and len(ws["A2"].value) == 32767 and ws["B2"].value == "kept"
    too_many = "".join(f"@@ s{i}\n1\n" for i in range(150))
    assert len(openpyxl.load_workbook(io.BytesIO(office.build("xlsx", too_many))).sheetnames) == 100


def test_xlsx_columns_get_a_width():
    ws = openpyxl.load_workbook(io.BytesIO(office.build("xlsx", "short\tvery very long text in this cell here\n"))).active
    assert ws.column_dimensions["B"].width > ws.column_dimensions["A"].width


# ---------------------------------------------------------------- the C program: PowerPoint
def test_pptx_slides_titles_and_bullets():
    data = office.build("pptx", "First\nOne\nTwo\n\f\nSecond\nOnly\n\f\n\f\nTitle only\n")
    slides = list(pptx.Presentation(io.BytesIO(data)).slides)
    assert [s.shapes.title.text for s in slides] == ["First", "Second", "Title only"]
    body = lambda s: [sh.text_frame.text for sh in s.placeholders if sh.placeholder_format.idx == 1]
    assert body(slides[0]) == ["One\nTwo"] and body(slides[1]) == ["Only"] and body(slides[2]) == []


def test_pptx_long_titles_are_cut_and_many_slides_work():
    slides = list(pptx.Presentation(io.BytesIO(office.build("pptx", "T" * 500 + "\nb\n\f\n" + "".join(f"S{i}\nb\n\f\n" for i in range(300))))).slides)
    assert len(slides) == 301 and len(slides[0].shapes.title.text) == 200


# ---------------------------------------------------------------- the C program: the zip files and the rules of the program
@pytest.mark.parametrize("kind,text", [("docx", "hello"), ("xlsx", "hello\tworld"), ("pptx", "hello\nworld")])
def test_files_are_valid_zips_with_content_types_first_and_the_same_result_every_time(kind, text):
    first = office.build(kind, text)
    z = zip_of(first)
    assert z.namelist()[0] == "[Content_Types].xml"
    assert all(i.compress_type in (0, 8) for i in z.infolist())
    assert office.build(kind, text) == first                      # same input, same bytes


def test_compression_really_compresses_and_survives_big_input():
    text = ("The quick brown fox jumps over the lazy dog. " * 40 + "\n") * 3000
    data = office.build("docx", text)
    z = zip_of(data)
    xml = z.read("word/document.xml")
    assert len(xml) > 5_000_000 and len(data) < len(xml) / 20
    assert docx.Document(io.BytesIO(data)).paragraphs[2999].text.startswith("The quick brown fox")
    noise = random.Random(1).randbytes(300_000).replace(b"\n", b" ").replace(b"\r", b" ")       # nothing to compress
    zip_of(office.build("docx", noise.decode("latin-1")))


@pytest.mark.parametrize("kind", ["docx", "xlsx", "pptx"])
def test_empty_input_is_an_error_not_a_broken_file(kind):
    for text in ("", "\n\n\n"):
        with pytest.raises(PdfToolError) as e:
            office.build(kind, text)
        assert e.value.code == "office_no_text"


def test_input_larger_than_16_mb_is_refused():
    with pytest.raises(PdfToolError) as e:
        office.build("docx", "x" * (16 * 1024 * 1024 + 1))
    assert e.value.code == "office_too_big"


def test_command_line_contract(engine_path):
    assert subprocess.run([str(engine_path), "--version"], capture_output=True, text=True).stdout.startswith("nexoffice ")
    for args in ([], ["odt"], ["docx", "extra"]):
        assert subprocess.run([str(engine_path), *args], capture_output=True).returncode == 2
    done = subprocess.run([str(engine_path), "xlsx"], input=b"", capture_output=True)
    assert done.returncode == 4 and done.stdout == b"" and b"nothing to write" in done.stderr


def test_missing_engine_is_a_clear_error(monkeypatch):
    monkeypatch.setenv("NEXOFFICE_BIN", "/definitely/not/here")
    assert not office.available()
    r = client.post("/api/pdf2word", files=[("files", ("a.pdf", make_pdf()))], headers={"X-Lang": "en"})
    assert r.status_code == 503 and "not available" in r.json()["detail"]


def test_memory_mistakes_fuzz():
    """A slower build that stops on any memory mistake, fed with 360 random and nasty inputs."""
    cc = compiler()
    exe = Path(office.binary()).parent / ("nexoffice-asan.exe" if WINDOWS else "nexoffice-asan")
    built = subprocess.run([cc, "-O1", "-g", "-std=gnu99" if WINDOWS else "-std=c99", "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                            "-D_POSIX_C_SOURCE=200809L", "-o", str(exe), *SOURCES], capture_output=True, text=True)
    if built.returncode != 0:
        pytest.skip("this compiler has no sanitizers")
    rnd = random.Random(2026)
    pieces = [b"\t", b"\n", b"\r\n", b"\f\n", b"@@ ", b"@@", b"#1 ", b"#3 x", b"\\", b"&<>\"'", b"\xff\xfe", b"\xc0\x80", b"\xed\xa0\x80",
              "Oʻzbek Ўзбек 日本語 😀".encode(), b"\x00", b"\x01\x1f", b"12", b"-0.5", b"007", b"1" * 40, b"a" * 3000, b"[]:*?/\\", b"'", b" "]
    runs = [b"".join(rnd.choice(pieces) if rnd.random() < .6 else bytes([rnd.randrange(256)]) for _ in range(rnd.randrange(0, 250)))
            for _ in range(120)]
    runs += [b"\t" * 20000 + b"x\n", b"x" * 300000, b"".join(b"@@ %d\nx\n" % i for i in range(300)),
             b"".join(b"S%d\nb\n\f\n" % i for i in range(1500)), b"T" * 5000 + b"\n" + (b"B" * 5000 + b"\n") * 50]
    for data in runs:
        for kind in ("docx", "xlsx", "pptx"):
            done = subprocess.run([str(exe), kind], input=data, capture_output=True, timeout=120)
            assert done.returncode in (0, 4), (kind, done.returncode, done.stderr[:400])
            assert b"Sanitizer" not in done.stderr and b"runtime error" not in done.stderr
            if done.returncode == 0:
                assert zipfile.ZipFile(io.BytesIO(done.stdout)).testzip() is None


@pytest.mark.skipif(not shutil.which("soffice"), reason="LibreOffice is not installed")
def test_libreoffice_opens_all_three_files(tmp_path):
    files = {"a.docx": office.build("docx", "#1 Hi\nbody\n\f\nnext page"), "b.xlsx": office.build("xlsx", "a\t1\n@@ Two\nb\t2"),
             "c.pptx": office.build("pptx", "One\nx\n\f\nTwo\ny")}
    for name, data in files.items():
        (tmp_path / name).write_bytes(data)
    subprocess.run(["soffice", "--headless", "--convert-to", "pdf", *files, "--outdir", str(tmp_path / "pdf")], cwd=tmp_path,
                   capture_output=True, timeout=180)
    pages = {n: len(fitz.open(tmp_path / "pdf" / (Path(n).stem + ".pdf"))) for n in files}
    assert pages == {"a.docx": 2, "b.xlsx": 2, "c.pptx": 2}


# ---------------------------------------------------------------- PDF helpers for the tool tests
def make_pdf(kind="report") -> bytes:
    doc = fitz.open()
    page = doc.new_page()
    if kind == "scan":
        return doc.tobytes()                                       # a page with nothing on it
    page.insert_text((72, 90), "Annual Report", fontsize=26)
    page.insert_text((72, 130), "Introduction", fontsize=18)
    page.insert_textbox(fitz.Rect(72, 150, 520, 200), "Revenue grew & grew. The #1 goal was <quality>.", fontsize=11)
    page.insert_text((72, 215), "#1 looks like a command but is text", fontsize=11)
    if kind == "report":
        rows = [["Region", "Revenue", "Growth"], ["Tashkent", "1200", "12.5"], ["Samarkand", "800", "007"], ["@@ Bukhara", "450", "=1+1"]]
        x0, y0, cw, rh = 72, 280, 130, 26
        for r, row in enumerate(rows):
            for c, cell in enumerate(row):
                page.insert_text((x0 + c * cw + 6, y0 + r * rh + 18), cell, fontsize=11)
        for r in range(len(rows) + 1):
            page.draw_line((x0, y0 + r * rh), (x0 + 3 * cw, y0 + r * rh))
        for c in range(4):
            page.draw_line((x0 + c * cw, y0), (x0 + c * cw, y0 + len(rows) * rh))
    second = doc.new_page()
    second.insert_text((72, 90), "Second page", fontsize=22)
    second.insert_text((72, 130), "Only one paragraph here.", fontsize=11)
    return doc.tobytes()


def convert(endpoint, pdf, lang="en", name="report.pdf"):
    return client.post(f"/api/{endpoint}", files=[("files", (name, pdf))], headers={"X-Lang": lang})


# ---------------------------------------------------------------- PDF to Word
def test_pdf_to_word():
    r = convert("pdf2word", make_pdf())
    assert r.status_code == 200 and r.headers["content-type"] == office.MIME["docx"]
    assert "document.docx" in r.headers["content-disposition"]
    paras = [(p.style.name, p.text) for p in docx.Document(io.BytesIO(r.content)).paragraphs if p.text]
    assert paras[0] == ("Heading 1", "Annual Report") and paras[1] == ("Heading 1", "Introduction")
    assert ("Normal", "Revenue grew & grew. The #1 goal was <quality>.") in paras
    assert ("Normal", "#1 looks like a command but is text") in paras          # not turned into a heading
    assert ("Heading 1", "Second page") in paras and paras[-1] == ("Normal", "Only one paragraph here.")
    assert b'w:br w:type="page"' in zipfile.ZipFile(io.BytesIO(r.content)).read("word/document.xml")


# ---------------------------------------------------------------- PDF to Excel
def test_pdf_to_excel_reads_the_table_and_keeps_numbers_and_text_apart():
    r = convert("pdf2excel", make_pdf(), lang="uz")
    assert r.status_code == 200 and r.headers["content-type"] == office.MIME["xlsx"]
    wb = openpyxl.load_workbook(io.BytesIO(r.content))
    assert wb.sheetnames == ["1-sahifa"]                                         # the sheet name is in the visitor's language
    assert sheet_rows(wb.active) == [["Region", "Revenue", "Growth"], ["Tashkent", 1200, 12.5],
                                     ["Samarkand", 800, "007"], ["@@ Bukhara", 450, "=1+1"]]


def test_pdf_without_tables_says_so():
    r = convert("pdf2excel", make_pdf("text"), lang="en")
    assert r.status_code == 400 and r.json()["detail"] == "No tables were found in this PDF."


# ---------------------------------------------------------------- PDF to PowerPoint
def test_pdf_to_powerpoint():
    r = convert("pdf2pptx", make_pdf("text"), lang="ru")
    assert r.status_code == 200 and r.headers["content-type"] == office.MIME["pptx"]
    slides = list(pptx.Presentation(io.BytesIO(r.content)).slides)
    assert [s.shapes.title.text for s in slides] == ["Annual Report", "Second page"]
    first = [sh.text_frame.text for sh in slides[0].placeholders if sh.placeholder_format.idx == 1][0]
    assert first.splitlines() == ["Introduction", "Revenue grew & grew. The #1 goal was <quality>.", "#1 looks like a command but is text"]


def test_powerpoint_page_without_a_heading_gets_a_title_in_the_visitors_language():
    doc = fitz.open()
    doc.new_page().insert_textbox(fitz.Rect(72, 72, 520, 300), "word " * 60, fontsize=11)
    r = convert("pdf2pptx", doc.tobytes(), lang="uz")
    assert pptx.Presentation(io.BytesIO(r.content)).slides[0].shapes.title.text == "1-sahifa"


def test_a_page_with_a_lot_of_text_becomes_several_slides():
    doc = fitz.open()
    page = doc.new_page()
    for i in range(14):
        page.insert_textbox(fitz.Rect(72, 60 + i * 50, 520, 105 + i * 50), f"Paragraph number {i} with a few words in it.", fontsize=11)
    titles = [s.shapes.title.text for s in pptx.Presentation(io.BytesIO(convert("pdf2pptx", doc.tobytes()).content)).slides]
    assert len(titles) == 2 and titles[1].endswith("(2)")


# ---------------------------------------------------------------- errors, limits and counting
@pytest.mark.parametrize("endpoint", ["pdf2word", "pdf2excel", "pdf2pptx"])
def test_bad_files_give_clear_errors(endpoint):
    assert convert(endpoint, b"this is not a pdf").status_code == 400
    locked = fitz.open()
    locked.new_page().insert_text((72, 72), "secret")
    protected = locked.tobytes(encryption=fitz.PDF_ENCRYPT_AES_256, user_pw="pw", owner_pw="pw")
    r = convert(endpoint, protected, name="locked.pdf")
    assert r.status_code == 400 and "password" in r.json()["detail"]


@pytest.mark.parametrize("endpoint", ["pdf2word", "pdf2pptx"])
def test_a_scan_without_text_says_so(endpoint):
    r = convert(endpoint, make_pdf("scan"))
    assert r.status_code == 400 and "no text to convert" in r.json()["detail"]


def test_page_limits(monkeypatch):
    monkeypatch.setitem(pdf_office.MAX_PAGES, "docx", 1)
    r = convert("pdf2word", make_pdf())
    assert r.status_code == 400 and "up to 1 pages" in r.json()["detail"] and "has 2" in r.json()["detail"]


def test_only_a_finished_conversion_uses_up_a_daily_operation(monkeypatch):
    monkeypatch.setitem(config.PLANS["guest"], "per_day", 2)
    used = lambda: client.get("/api/me").json()["quota"]["used"]
    assert used() == 0
    assert convert("pdf2word", make_pdf("scan")).status_code == 400 and used() == 0
    assert convert("pdf2word", make_pdf()).status_code == 200 and used() == 1
    assert convert("pdf2excel", make_pdf()).status_code == 200 and used() == 2
    assert convert("pdf2pptx", make_pdf()).status_code == 429


def test_the_converters_share_the_busy_gate(monkeypatch):
    from app.services import limits
    monkeypatch.setattr(config, "MAX_BUSY", 1)
    limits.busy.enter()
    try:
        assert convert("pdf2excel", make_pdf()).status_code == 503
    finally:
        limits.busy.leave()


# ---------------------------------------------------------------- small helpers
def test_clean_makes_one_safe_line():
    assert pdf_office.clean("a\tb\nc\x00d\x0c  e\u00a0f") == "a b c d e f"


def test_split_text_cuts_at_sentences_then_spaces_then_anywhere():
    sentences = "First sentence is here. Second sentence is here. Third one."
    assert pdf_office.split_text(sentences, 30) == ["First sentence is here.", "Second sentence is here.", "Third one."]
    assert pdf_office.split_text("word " * 20, 22)[0] == "word word word word"
    assert pdf_office.split_text("x" * 50, 20) == ["x" * 20, "x" * 20, "x" * 10]
    assert "".join(pdf_office.split_text("y" * 700)) == "y" * 700


def test_tool_pages_exist_in_every_language():
    for slug in ("pdf-to-word", "pdf-to-excel", "pdf-to-powerpoint"):
        for lang in ("uz", "ru", "en"):
            assert client.get(f"/{lang}/{slug}").status_code == 200