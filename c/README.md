# nexoffice: Word, Excel and PowerPoint files, written in C

A small C program (about 900 lines, no libraries) that builds `.docx`, `.xlsx` and `.pptx` files from plain text.
The Python website runs it as a separate process (`app/services/office.py`), so a mistake in C can never crash the site.

```
nexoffice docx|xlsx|pptx  <  input.txt  >  output.docx
nexoffice --version
```

## Build
| System | Command |
|---|---|
| Linux, macOS, WSL | `make -C c`  (result: `bin/nexoffice`) |
| Windows with MinGW (`gcc`) | `mkdir bin` then `gcc -O2 -std=gnu99 -o bin\nexoffice.exe c\main.c c\buf.c c\xml.c c\deflate.c c\zip.c c\docx.c c\xlsx.c c\pptx.c` |
| Check for memory mistakes | `make -C c asan` builds `bin/nexoffice-asan`, which stops on the first one |

## The input format (UTF-8 text, one thing per line)
**docx**: a line is a paragraph. `#1 text`, `#2 text`, `#3 text` are headings. A line with only a form feed (`\f`) is a page break.
A TAB inside a line is a Word tab stop.
**xlsx**: a line is a row, cells are separated by TAB. `@@ Name` starts a new sheet. A cell that is a plain number (`12`, `-3.5`) is a
number; `007` and numbers with more than 15 digits stay text. Text is always stored as text, so `=1+1` can never run as a formula.
**pptx**: slides are separated by a line with only `\f`. In each slide the first line is the title, the other lines are bullets.
**Plain text**: a line that starts with a backslash is data, never a command (`\#1 x`, `\@@ x`). The backslash is dropped.

Broken UTF-8 becomes U+FFFD, and characters that XML forbids are removed, so the files always open.

## Exit codes
`0` done, `2` wrong usage, `3` input larger than 16 MB, `4` nothing to write, `5` out of memory. Messages go to stderr, the file to stdout.

## Files
| File | What it does |
|---|---|
| `main.c` | reads stdin, picks the builder, writes the zip to stdout |
| `docx.c` `xlsx.c` `pptx.c` | the three builders (the XML of each format) |
| `zip.c` | the ZIP container: local headers, central directory |
| `deflate.c` | compression written from scratch: LZ77 matching + the fixed Huffman codes of RFC 1951, and CRC-32 |
| `xml.c` | UTF-8 checking and XML escaping |
| `buf.c` | a growing byte buffer that remembers if memory ran out |

## Tests
`pytest tests/test_office.py` compiles the program, opens every file with python-docx, openpyxl and python-pptx, and runs a fuzz test
with the sanitizer build. (If LibreOffice is installed, it also opens the three files there.)
