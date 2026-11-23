"""Safety headers for every answer, and a Content-Security-Policy (CSP) for web pages.

CSP tells the browser which scripts may run. Our pages have two small inline scripts; each gets a fresh random
"nonce" in every answer, so a script injected by an attacker (without that nonce) is refused by the browser.
"""
import secrets

from fastapi import FastAPI, Request

from app import config


def csp_for(nonce: str) -> str:
    script = f"'self' 'nonce-{nonce}'"
    connect = "'self'"
    if config.POSTHOG_KEY:
        script += f" {config.POSTHOG_ASSETS_HOST}"
        connect += f" {config.POSTHOG_HOST} {config.POSTHOG_ASSETS_HOST}"
    return "; ".join([
        "default-src 'self'",
        f"script-src {script}",
        "style-src 'self' 'unsafe-inline' https://fonts.googleapis.com",     # the pages use a few style="" attributes
        "font-src https://fonts.gstatic.com",
        "img-src 'self' data: blob:",
        f"connect-src {connect}",
        "object-src 'none'",
        "base-uri 'self'",
        "form-action 'self'",
        "frame-ancestors 'none'",
    ])


def install(app: FastAPI) -> None:
    @app.middleware("http")
    async def security_headers(request: Request, call_next):
        request.state.csp_nonce = secrets.token_urlsafe(16)
        response = await call_next(request)
        headers = response.headers
        headers["X-Content-Type-Options"] = "nosniff"
        headers["X-Frame-Options"] = "DENY"
        # The email links carry a secret token: other websites (for example Google Fonts) must never see the full address.
        headers["Referrer-Policy"] = "strict-origin-when-cross-origin"
        headers["Permissions-Policy"] = "camera=(), microphone=(), geolocation=(), payment=()"
        if request.url.scheme == "https" or request.headers.get("x-forwarded-proto", "").lower() == "https":
            headers["Strict-Transport-Security"] = "max-age=31536000"
        is_page = headers.get("content-type", "").startswith("text/html")
        if is_page and not request.url.path.startswith(("/docs", "/redoc")):    # the built-in API docs load scripts from a CDN
            headers["Content-Security-Policy"] = csp_for(request.state.csp_nonce)
        return response
