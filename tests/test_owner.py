"""Permanent Owner role: verified-only grant, revocation and safety limits."""
import pytest
from fastapi.testclient import TestClient
from app import config, db
from app.main import app
from app.services import accounts, limits
from app.errors import ApiError

PASSWORD = "correct horse battery"

def test_owner_requires_verified_email(monkeypatch):
    monkeypatch.setattr(config, "RESEND_API_KEY", "test-key")
    user = accounts.create_user("owner@example.com", PASSWORD)
    assert user["email_verified"] == 0
    with pytest.raises(ApiError) as exc:
        accounts.set_owner(user["email"], True)
    assert exc.value.status == 403
    assert accounts.plan_of(accounts.get_user(user["id"])) == "free"
    accounts.mark_verified(user["id"])
    owner = accounts.set_owner(user["email"], True)
    assert owner["role"] == "owner"
    assert accounts.plan_of(owner) == "premium"
    assert limits.Ticket(owner, "127.0.0.1").per_day is None
    assert limits.Ticket(owner, "127.0.0.1").max_bytes == config.PLANS["premium"]["max_mb"] * 1024 * 1024
    db.execute("UPDATE users SET premium_until = NULL WHERE id = ?", (user["id"],))
    assert accounts.plan_of(accounts.get_user(user["id"])) == "premium"
    assert accounts.plan_of(accounts.set_owner(user["email"], False)) == "free"

def test_owner_admin_endpoint_requires_secret(monkeypatch):
    client = TestClient(app)
    client.post("/api/auth/register", json={"email": "owner@example.com", "password": PASSWORD})
    body = {"email": "owner@example.com", "enabled": True}
    monkeypatch.setattr(config, "ADMIN_TOKEN", "")
    assert client.post("/api/admin/owner", json=body).status_code == 404
    monkeypatch.setattr(config, "ADMIN_TOKEN", "test-secret")
    assert client.post("/api/admin/owner", json=body, headers={"X-Admin-Token": "wrong"}).status_code == 403
    headers = {"X-Admin-Token": "test-secret"}
    assert client.post("/api/admin/owner", json=body, headers=headers).status_code == 200
    me = client.get("/api/me").json()
    assert me["user"]["role"] == "owner"
    assert me["quota"]["per_day"] is None
    assert client.post("/api/admin/owner", json={**body, "enabled": False}, headers=headers).status_code == 200
    assert client.get("/api/me").json()["user"]["role"] == "user"
