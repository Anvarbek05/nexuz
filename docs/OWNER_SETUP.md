# Verified Owner account (permanent)

This feature adds a database-backed `role` column (`user` by default) with a migration for existing SQLite/PostgreSQL databases.

An Owner is a **verified account** with no daily PDF operation quota. The existing Premium plan rules are reused, including the 50 MB per-file ceiling, request rate limiting and server concurrency protections. Owner status does not expire when a Premium subscription ends.

**No email address or admin secret is hard-coded in this repository.** The administrator must grant the role after the account is registered and its email is verified. For old accounts that were implicitly verified before email delivery was enabled, independently confirm mailbox ownership before granting.

1. Configure a persistent PostgreSQL `DATABASE_URL` and `RESEND_API_KEY` / verified `EMAIL_FROM` on your hosting platform. Keep `ADMIN_TOKEN` as a long random secret in host environment variables, never Git.
2. Register/sign in with the intended email and finish the email verification process.
3. From your own trusted PowerShell terminal, after setting `$env:NEXUZ_ADMIN_TOKEN` locally:

```powershell
$headers = @{ "X-Admin-Token" = $env:NEXUZ_ADMIN_TOKEN }
$body = @{ email = "YOUR_VERIFIED_EMAIL"; enabled = $true } | ConvertTo-Json
Invoke-RestMethod -Uri "https://YOUR-DOMAIN/api/admin/owner" -Method Post -Headers $headers -ContentType "application/json" -Body $body
```

Use `enabled = $false` to revoke. Check `GET /api/me` after signing in: `user.role` should be `owner`, `quota.per_day` should be `null`.

**Deployment note:** Merging the pull request does not itself grant any specific account Owner rights. The administrator must run the authenticated grant command against the deployed database. Never paste the token into GitHub issues, PR comments, frontend JavaScript or chat.

Run tests: `pytest -q tests/test_owner.py` (and the full suite with `pytest -q`).
