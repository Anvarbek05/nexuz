"""Sign up, sign in, sign out, delete account, and "who am I" (used by the pages)."""
from datetime import timedelta

from fastapi import APIRouter, BackgroundTasks, Request
from fastapi.responses import JSONResponse
from pydantic import BaseModel, Field

from app import config
from app.errors import ApiError, pick_language
from app.i18n import get_locale
from app.services import accounts, limits, mailer
from app.web import clear_session_cookie, client_ip, current_user, set_session_cookie

router = APIRouter(prefix="/api", tags=["account"])


class Credentials(BaseModel):
    email: str = Field(max_length=254)
    password: str = Field(max_length=config.PASSWORD_MAX)


class PasswordOnly(BaseModel):
    password: str = Field(max_length=config.PASSWORD_MAX)


class EmailOnly(BaseModel):
    email: str = Field(max_length=254)


class TokenOnly(BaseModel):
    token: str = Field(max_length=200)


class ResetIn(BaseModel):
    token: str = Field(max_length=200)
    password: str = Field(max_length=config.PASSWORD_MAX)


def _send_link(user_id: str, email: str, lang: str, purpose: str) -> None:
    """Make a one-time link and email it. Runs after the answer was sent (so the answer is equally fast whether the
    email exists or not), and never raises: a failed email must not break sign-up."""
    try:
        verify = purpose == "verify"
        token = accounts.create_email_token(
            user_id, purpose, timedelta(hours=config.VERIFY_HOURS) if verify else timedelta(minutes=config.RESET_MINUTES))
        page = "verify-email" if verify else "reset-password"
        link = f"{config.SITE_URL.rstrip('/')}/{lang}/{page}?token={token}"
        texts = get_locale(lang)["emails"]
        body = texts[purpose + "_text"].replace("{link}", link)
        body = body.replace("{hours}", str(config.VERIFY_HOURS)).replace("{minutes}", str(config.RESET_MINUTES))
        mailer.send(email, texts[purpose + "_subject"], body)
    except Exception:
        pass


def public_user(user: dict | None) -> dict | None:
    if user is None:
        return None
    return {"email": user["email"], "email_verified": accounts.is_verified(user), "plan": accounts.plan_of(user), "role": "owner" if accounts.is_owner(user) else "user",
            "premium_until": user["premium_until"] if accounts.is_premium(user) else None}


def signed_in_response(request: Request, user: dict) -> JSONResponse:
    response = JSONResponse({"ok": True, "user": public_user(user)})
    set_session_cookie(request, response, accounts.create_session(user["id"]))
    return response


@router.post("/auth/register")
def register(request: Request, body: Credentials, background: BackgroundTasks):
    if not config.accounts_storage_ok():
        raise ApiError(503, "accounts_unavailable")
    limits.speed.hit("register", client_ip(request), 10, 3600, "too_many_attempts")
    user = accounts.create_user(body.email, body.password)
    accounts.cleanup()
    if config.email_enabled():
        background.add_task(_send_link, user["id"], user["email"], pick_language(request.headers), "verify")
    return signed_in_response(request, user)


@router.post("/auth/login")
def login(request: Request, body: Credentials):
    ip = client_ip(request)
    limits.speed.hit("login-ip", ip, 30, 900, "too_many_attempts")
    limits.speed.hit("login-email", body.email.strip().lower(), 10, 900, "too_many_attempts")
    user = accounts.authenticate(body.email, body.password)
    accounts.cleanup()
    return signed_in_response(request, user)


@router.post("/auth/verify")
def verify_email(request: Request, body: TokenOnly):
    """The page that the email link opens sends the token here. (A plain GET link would let mail scanners use it up.)"""
    limits.speed.hit("verify", client_ip(request), 30, 900, "too_many_attempts")
    user_id = accounts.use_email_token(body.token, "verify")
    if user_id is None:
        raise ApiError(400, "token_invalid")
    accounts.mark_verified(user_id)
    return {"ok": True}


@router.post("/auth/resend")
def resend_verification(request: Request, background: BackgroundTasks):
    user = current_user(request)
    if user is None:
        raise ApiError(401, "not_signed_in")
    if accounts.is_verified(user):
        return {"ok": True}
    if not config.email_enabled():
        raise ApiError(503, "email_unavailable")
    limits.speed.hit("resend", user["id"], 3, 3600, "too_many_attempts")
    background.add_task(_send_link, user["id"], user["email"], pick_language(request.headers), "verify")
    return {"ok": True}


@router.post("/auth/forgot")
def forgot_password(request: Request, body: EmailOnly, background: BackgroundTasks):
    """Always answers "ok", so nobody can use this address to find out which emails have an account."""
    if not config.email_enabled():
        raise ApiError(503, "email_unavailable")
    email = (body.email or "").strip().lower()
    limits.speed.hit("forgot-ip", client_ip(request), 10, 3600, "too_many_attempts")
    limits.speed.hit("forgot-email", email, 3, 3600, "too_many_attempts")
    user = accounts.get_user_by_email(email)
    if user:
        background.add_task(_send_link, user["id"], user["email"], pick_language(request.headers), "reset")
    return {"ok": True}


@router.post("/auth/reset")
def reset_password(request: Request, body: ResetIn):
    limits.speed.hit("reset", client_ip(request), 10, 900, "too_many_attempts")
    accounts.check_password(body.password)          # check first, so a typo does not use up the link
    user_id = accounts.use_email_token(body.token, "reset")
    if user_id is None:
        raise ApiError(400, "token_invalid")
    accounts.change_password(user_id, body.password)    # also signs the account out everywhere
    accounts.mark_verified(user_id)                     # the person opened a link sent to this inbox
    return {"ok": True}


@router.post("/auth/logout")
def logout(request: Request):
    accounts.end_session(request.cookies.get(config.SESSION_COOKIE))
    response = JSONResponse({"ok": True})
    clear_session_cookie(response)
    return response


@router.post("/auth/delete")
def delete_account(request: Request, body: PasswordOnly):
    user = current_user(request)
    if user is None:
        raise ApiError(401, "not_signed_in")
    limits.speed.hit("delete", client_ip(request), 10, 900, "too_many_attempts")
    accounts.authenticate(user["email"], body.password)     # ask for the password again
    accounts.delete_user(user)
    response = JSONResponse({"ok": True})
    clear_session_cookie(response)
    return response


@router.get("/me")
def me(request: Request):
    user = current_user(request)
    ticket = limits.Ticket(user, client_ip(request))
    return {"user": public_user(user), "quota": ticket.summary()}
