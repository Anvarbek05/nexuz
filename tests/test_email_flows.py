"""Confirm email, forgot / reset password, and the Premium rule for unconfirmed accounts.
Email is never really sent: the tests replace mailer.send with a function that remembers the message."""
import re
from datetime import timedelta

import pytest
from fastapi.testclient import TestClient

from app import config
from app.main import app
from app.services import accounts, mailer

PASSWORD = "correct-horse-1"


@pytest.fixture
def outbox(monkeypatch):
    """Email switched ON, and every email goes into this list instead of the internet."""
    sent = []
    monkeypatch.setattr(config, "RESEND_API_KEY", "test-key")
    monkeypatch.setattr(mailer, "send", lambda to, subject, text: sent.append({"to": to, "subject": subject, "text": text}) or True)
    return sent


@pytest.fixture
def client():
    return TestClient(app)


def token_in(message: dict, page: str) -> str:
    match = re.search(rf"/{page}\?token=([\w-]+)", message["text"])
    assert match, message["text"]
    return match.group(1)


def register(client, email="a@example.com", lang="en"):
    r = client.post("/api/auth/register", json={"email": email, "password": PASSWORD}, headers={"X-Lang": lang})
    assert r.status_code == 200, r.text
    return r


# ---------------------------------------------------------------- confirm email
def test_email_off_everyone_is_confirmed_and_no_mail(client, monkeypatch):
    sent = []
    monkeypatch.setattr(mailer, "send", lambda *a: sent.append(a) or True)
    r = register(client)
    assert r.json()["user"]["email_verified"] is True
    assert sent == []


def test_register_sends_a_link_and_the_link_confirms(client, outbox):
    r = register(client)
    assert r.json()["user"]["email_verified"] is False
    assert len(outbox) == 1 and outbox[0]["to"] == "a@example.com"
    assert "/en/verify-email?token=" in outbox[0]["text"]
    token = token_in(outbox[0], "verify-email")

    assert client.post("/api/auth/verify", json={"token": token}).status_code == 200
    assert client.get("/api/me").json()["user"]["email_verified"] is True
    # a link works only once
    again = client.post("/api/auth/verify", json={"token": token})
    assert again.status_code == 400 and "wrong or has expired" in again.json()["detail"]


def test_email_text_follows_the_language(client, outbox):
    register(client, lang="uz")
    assert "/uz/verify-email?token=" in outbox[0]["text"]
    assert "tasdiqlang" in outbox[0]["subject"]


def test_wrong_and_empty_tokens_are_refused(client, outbox):
    for token in ("", "nonsense", "x" * 150):
        assert client.post("/api/auth/verify", json={"token": token}).status_code == 400
    assert client.post("/api/auth/verify", json={"token": "x" * 500}).status_code == 422


def test_expired_token_is_refused(client, outbox):
    register(client)
    user = accounts.get_user_by_email("a@example.com")
    old = accounts.create_email_token(user["id"], "verify", timedelta(seconds=-1))
    assert accounts.use_email_token(old, "verify") is None


def test_a_confirm_link_cannot_reset_a_password(client, outbox):
    register(client)
    token = token_in(outbox[0], "verify-email")
    r = client.post("/api/auth/reset", json={"token": token, "password": "another-pass-2"})
    assert r.status_code == 400
    # and the failed try did not use up the confirm link
    assert client.post("/api/auth/verify", json={"token": token}).status_code == 200


def test_new_link_replaces_the_old_one(client, outbox):
    register(client)
    first = token_in(outbox[0], "verify-email")
    client.post("/api/auth/resend")
    assert len(outbox) == 2
    second = token_in(outbox[1], "verify-email")
    assert first != second
    assert client.post("/api/auth/verify", json={"token": first}).status_code == 400
    assert client.post("/api/auth/verify", json={"token": second}).status_code == 200


def test_resend_needs_sign_in_and_skips_confirmed_accounts(client, outbox):
    assert client.post("/api/auth/resend").status_code == 401
    register(client)
    client.post("/api/auth/verify", json={"token": token_in(outbox[0], "verify-email")})
    outbox.clear()
    assert client.post("/api/auth/resend").status_code == 200
    assert outbox == []


def test_resend_is_limited(client, outbox):
    register(client)
    codes = [client.post("/api/auth/resend").status_code for _ in range(4)]
    assert codes == [200, 200, 200, 429]


def test_unconfirmed_account_cannot_start_a_payment(client, outbox):
    register(client)
    r = client.post("/api/pay/create", json={"provider": "click"})
    assert r.status_code == 403 and "confirm your email" in r.json()["detail"]


def test_old_accounts_stay_confirmed_when_the_database_is_upgraded(tmp_path, monkeypatch):
    """A database from version 0.7.0 has no email_verified column. The upgrade adds it, and old users count as confirmed."""
    import sqlite3
    from app import db
    path = tmp_path / "old.db"
    con = sqlite3.connect(path)
    con.execute("CREATE TABLE users (id TEXT PRIMARY KEY, email TEXT NOT NULL UNIQUE, password_hash TEXT NOT NULL, "
                "premium_until TEXT, created_at TEXT NOT NULL)")
    con.execute("INSERT INTO users VALUES ('1', 'old@example.com', 'x', NULL, '2026-01-01T00:00:00+00:00')")
    con.commit(); con.close()
    monkeypatch.setattr(config, "DATABASE_URL", "sqlite:///" + path.as_posix())
    user = accounts.get_user_by_email("old@example.com")
    assert user["email_verified"] == 1 and accounts.is_verified(user)


# ---------------------------------------------------------------- forgot / reset password
def test_forgot_password_without_email_setup_says_so(client):
    r = client.post("/api/auth/forgot", json={"email": "a@example.com"})
    assert r.status_code == 503


def test_forgot_password_answers_the_same_for_unknown_emails(client, outbox):
    register(client)
    outbox.clear()
    known = client.post("/api/auth/forgot", json={"email": "a@example.com"})
    unknown = client.post("/api/auth/forgot", json={"email": "nobody@example.com"})
    assert known.status_code == unknown.status_code == 200 and known.json() == unknown.json()
    assert [m["to"] for m in outbox] == ["a@example.com"]       # mail only for the real account


def test_forgot_password_is_limited_per_email(client, outbox):
    codes = [client.post("/api/auth/forgot", json={"email": "a@example.com"}).status_code for _ in range(4)]
    assert codes == [200, 200, 200, 429]


def test_reset_password_full_flow(client, outbox):
    register(client)
    outbox.clear()
    client.post("/api/auth/forgot", json={"email": "A@Example.com "})        # capital letters and a space are fine
    token = token_in(outbox[0], "reset-password")

    other_device = TestClient(app)
    other_device.post("/api/auth/login", json={"email": "a@example.com", "password": PASSWORD})
    assert other_device.get("/api/me").json()["user"] is not None

    # a too short password is refused and the link still works afterwards
    short = client.post("/api/auth/reset", json={"token": token, "password": "short"})
    assert short.status_code == 400
    ok = client.post("/api/auth/reset", json={"token": token, "password": "brand-new-pass-3"})
    assert ok.status_code == 200

    assert other_device.get("/api/me").json()["user"] is None                  # signed out everywhere
    assert client.post("/api/auth/login", json={"email": "a@example.com", "password": PASSWORD}).status_code == 401
    assert client.post("/api/auth/login", json={"email": "a@example.com", "password": "brand-new-pass-3"}).status_code == 200
    assert client.post("/api/auth/reset", json={"token": token, "password": "yet-another-4"}).status_code == 400   # once only


def test_reset_also_confirms_the_email(client, outbox):
    register(client)
    outbox.clear()
    client.post("/api/auth/forgot", json={"email": "a@example.com"})
    client.post("/api/auth/reset", json={"token": token_in(outbox[0], "reset-password"), "password": "brand-new-pass-3"})
    client.post("/api/auth/login", json={"email": "a@example.com", "password": "brand-new-pass-3"})
    assert client.get("/api/me").json()["user"]["email_verified"] is True


def test_deleting_an_account_removes_its_links(client, outbox):
    register(client)
    token = token_in(outbox[0], "verify-email")
    client.post("/api/auth/delete", json={"password": PASSWORD})
    assert accounts.use_email_token(token, "verify") is None


# ---------------------------------------------------------------- pages
@pytest.mark.parametrize("slug", ["forgot-password", "reset-password", "verify-email"])
@pytest.mark.parametrize("lang", ["uz", "ru", "en"])
def test_flow_pages_open_and_are_not_indexed(client, slug, lang):
    r = client.get(f"/{lang}/{slug}")
    assert r.status_code == 200 and 'name="robots" content="noindex' in r.text
    assert "sitemap" not in slug


def test_login_page_links_to_forgot_password(client):
    assert 'href="/en/forgot-password"' in client.get("/en/login").text


def test_account_page_shows_the_confirm_notice_only_when_needed(client, outbox):
    register(client)
    page = client.get("/en/account").text
    assert 'id="resend"' in page
    client.post("/api/auth/verify", json={"token": token_in(outbox[0], "verify-email")})
    assert 'id="resend"' not in client.get("/en/account").text


# ---------------------------------------------------------------- the mailer itself
class FakeResponse:
    status = 200
    def __enter__(self): return self
    def __exit__(self, *a): return False


def test_mailer_sends_to_resend(monkeypatch):
    import json
    seen = {}
    def fake_urlopen(request, timeout):
        seen.update(url=request.full_url, headers=dict(request.header_items()), body=json.loads(request.data), timeout=timeout)
        return FakeResponse()
    monkeypatch.setattr(config, "RESEND_API_KEY", "re_123")
    monkeypatch.setattr(config, "EMAIL_FROM", "Nexuz <hello@example.com>")
    monkeypatch.setattr("urllib.request.urlopen", fake_urlopen)
    assert mailer.send("a@example.com", "Hi", "Body") is True
    assert seen["url"] == "https://api.resend.com/emails"
    assert seen["headers"]["Authorization"] == "Bearer re_123" and "User-agent" in seen["headers"]
    assert seen["body"] == {"from": "Nexuz <hello@example.com>", "to": ["a@example.com"], "subject": "Hi", "text": "Body"}
    assert seen["timeout"] <= 15


def test_mailer_never_raises(monkeypatch):
    monkeypatch.setattr(config, "RESEND_API_KEY", "re_123")
    def boom(request, timeout): raise OSError("no internet")
    monkeypatch.setattr("urllib.request.urlopen", boom)
    assert mailer.send("a@example.com", "Hi", "Body") is False


def test_mailer_does_nothing_without_a_key(monkeypatch):
    monkeypatch.setattr(config, "RESEND_API_KEY", "")
    monkeypatch.setattr("urllib.request.urlopen", lambda *a, **k: pytest.fail("must not contact Resend"))
    assert mailer.send("a@example.com", "Hi", "Body") is False


def test_email_texts_have_the_same_placeholders_in_every_language():
    import json
    from pathlib import Path
    root = Path(__file__).resolve().parent.parent / "app" / "locales"
    texts = {l: json.loads((root / f"{l}.json").read_text(encoding="utf-8"))["emails"] for l in ("en", "uz", "ru")}
    for key, en in texts["en"].items():
        for lang in ("uz", "ru"):
            assert set(re.findall(r"\{(\w+)\}", texts[lang][key])) == set(re.findall(r"\{(\w+)\}", en)), (lang, key)
    assert "{link}" in texts["en"]["verify_text"] and "{link}" in texts["en"]["reset_text"]
