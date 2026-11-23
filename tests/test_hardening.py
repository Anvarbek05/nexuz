"""Safety headers (CSP), the PostHog switch, and the busy gate for PDF requests."""
import re

import pymupdf as fitz
import pytest
from fastapi.testclient import TestClient

from app import config
from app.main import app
from app.services import limits

client = TestClient(app)


def pdf_bytes() -> bytes:
    doc = fitz.open()
    doc.new_page().insert_text((72, 72), "hello")
    return doc.tobytes()


def rotate():
    return client.post("/api/rotate", files=[("files", ("a.pdf", pdf_bytes()))], data={"angle": "90"})


# ---------------------------------------------------------------- headers
def test_pages_have_csp_with_a_matching_nonce():
    r = client.get("/en/")
    csp = r.headers["content-security-policy"]
    nonce = re.search(r"script-src 'self' 'nonce-([\w-]+)'", csp).group(1)
    assert r.text.count(f'nonce="{nonce}"') == 2                     # theme script + window.NEXUZ script
    assert "<script>" not in r.text                                    # no inline script without a nonce
    assert "frame-ancestors 'none'" in csp and "object-src 'none'" in csp and "form-action 'self'" in csp


def test_nonce_is_new_for_every_answer():
    first = client.get("/en/").headers["content-security-policy"]
    second = client.get("/en/").headers["content-security-policy"]
    assert first != second


@pytest.mark.parametrize("path", ["/en/", "/uz/login", "/ru/pricing", "/en/merge-pdf", "/en/uzbek-alphabet-converter",
                                  "/en/account", "/en/forgot-password", "/en/reset-password", "/en/verify-email", "/en/nope"])
def test_every_kind_of_page_has_no_unmarked_inline_script(path):
    r = client.get(path)
    assert "content-security-policy" in r.headers
    assert re.findall(r"<script(?![^>]*\b(?:src|nonce|type)=)[^>]*>", r.text) == []
    assert not re.search(r"\son(?:click|load|submit|change)=", r.text)


def test_json_answers_have_the_basic_headers_but_no_csp():
    r = client.get("/health")
    assert r.headers["x-content-type-options"] == "nosniff"
    assert r.headers["x-frame-options"] == "DENY"
    assert r.headers["referrer-policy"] == "strict-origin-when-cross-origin"
    assert "content-security-policy" not in r.headers


def test_hsts_only_over_https():
    assert "strict-transport-security" not in client.get("/health").headers
    secure = client.get("/health", headers={"X-Forwarded-Proto": "https"})
    assert secure.headers["strict-transport-security"].startswith("max-age=")


def test_refused_cross_site_posts_also_get_headers():
    r = client.post("/api/auth/logout", headers={"Origin": "https://evil.example"})
    assert r.status_code == 403 and r.headers["x-frame-options"] == "DENY"


# ---------------------------------------------------------------- PostHog
def test_analytics_is_off_by_default():
    page = client.get("/en/")
    assert "analytics.js" not in page.text and "posthog" not in page.headers["content-security-policy"]


def test_analytics_switches_on_with_a_key(monkeypatch):
    monkeypatch.setattr(config, "POSTHOG_KEY", "phc_test")
    monkeypatch.setattr(config, "POSTHOG_HOST", "https://eu.i.posthog.com")
    monkeypatch.setattr(config, "POSTHOG_ASSETS_HOST", "https://eu-assets.i.posthog.com")
    r = client.get("/en/")
    assert 'src="/static/js/analytics.js' in r.text and 'data-key="phc_test"' in r.text
    csp = r.headers["content-security-policy"]
    assert "https://eu-assets.i.posthog.com" in csp and "connect-src 'self' https://eu.i.posthog.com" in csp


def test_analytics_file_keeps_privacy_promises():
    js = (config.STATIC_DIR / "js" / "analytics.js").read_text(encoding="utf-8")
    for promise in ('persistence: "memory"', "autocapture: false", "disable_session_recording: true", 'doNotTrack === "1"'):
        assert promise in js


def test_app_js_sends_only_these_events():
    """Exactly these analytics events exist, and none of them carries a file name, a file or a text."""
    js = (config.STATIC_DIR / "js" / "app.js").read_text(encoding="utf-8")
    calls = re.findall(r"(?<!const )\btrack\(([^)]*)\)", js)
    assert sorted(c.strip() for c in calls) == sorted([
        '"tool_done", { tool: tool.id }',
        '"tool_done", { tool: "uzbek", via: "file" }',
        '"signup"',
    ])


# ---------------------------------------------------------------- busy gate
def test_busy_server_answers_503_and_recovers(monkeypatch):
    monkeypatch.setattr(config, "MAX_BUSY", 1)
    limits.busy.enter()
    try:
        r = rotate()
        assert r.status_code == 503 and "busy" in r.json()["detail"]
    finally:
        limits.busy.leave()
    assert rotate().status_code == 200


def test_the_place_is_given_back_after_every_request(monkeypatch):
    monkeypatch.setattr(config, "MAX_BUSY", 1)
    for _ in range(3):
        assert rotate().status_code == 200
    bad = client.post("/api/rotate", files=[("files", ("a.pdf", b"not a pdf"))], data={"angle": "90"})
    assert bad.status_code == 400
    assert limits.busy.active == 0
    assert rotate().status_code == 200


def test_pages_and_converter_are_not_behind_the_pdf_gate(monkeypatch):
    monkeypatch.setattr(config, "MAX_BUSY", 1)
    limits.busy.enter()
    try:
        assert client.get("/en/").status_code == 200
        assert client.post("/api/uzbek/convert", json={"text": "salom", "target": "cyrillic"}).status_code == 200
    finally:
        limits.busy.leave()
