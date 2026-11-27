"""Web routes for PDF to Word, Excel and PowerPoint. Same pattern as the PDF tools: check the limits, receive the file,
convert it in a worker thread (the work takes a moment and must not block other visitors), send the result."""
from fastapi import APIRouter, Depends, File, Request, UploadFile
from starlette.concurrency import run_in_threadpool

from app.errors import ApiError, pick_language
from app.i18n import get_locale
from app.routers.pdf import begin, file_response, read_one
from app.services import limits, office, pdf_office

router = APIRouter(prefix="/api", tags=["office"], dependencies=[Depends(limits.busy_slot)])


def page_label(request: Request) -> str:
    return get_locale(pick_language(request.headers))["ui"]["office_page"]


def check_engine() -> None:
    if not office.available():
        raise ApiError(503, "office_unavailable")


@router.post("/pdf2word")
async def pdf_to_word(request: Request, files: list[UploadFile] = File(...)):
    check_engine()
    ticket = begin(request)
    data = await read_one(files, ticket)
    return file_response(ticket, await run_in_threadpool(pdf_office.pdf_to_word, data), "document.docx", office.MIME["docx"])


@router.post("/pdf2excel")
async def pdf_to_excel(request: Request, files: list[UploadFile] = File(...)):
    check_engine()
    ticket = begin(request)
    data = await read_one(files, ticket)
    result = await run_in_threadpool(pdf_office.pdf_to_excel, data, page_label(request))
    return file_response(ticket, result, "tables.xlsx", office.MIME["xlsx"])


@router.post("/pdf2pptx")
async def pdf_to_powerpoint(request: Request, files: list[UploadFile] = File(...)):
    check_engine()
    ticket = begin(request)
    data = await read_one(files, ticket)
    result = await run_in_threadpool(pdf_office.pdf_to_powerpoint, data, page_label(request))
    return file_response(ticket, result, "slides.pptx", office.MIME["pptx"])
