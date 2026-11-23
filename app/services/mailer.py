"""Sending email with Resend, using only Python's standard library (nothing new to install).

send() never raises: if the email could not be sent it returns False and the website goes on working.
The tests replace send() with a fake, so they never contact Resend.
"""
import json
import logging
import urllib.request

from app import config

log = logging.getLogger("nexuz.mail")


def send(to: str, subject: str, text: str) -> bool:
    if not config.email_enabled():
        return False
    body = json.dumps({"from": config.EMAIL_FROM, "to": [to], "subject": subject, "text": text}).encode()
    request = urllib.request.Request(
        "https://api.resend.com/emails", data=body, method="POST",
        headers={"Authorization": f"Bearer {config.RESEND_API_KEY}", "Content-Type": "application/json",
                 "User-Agent": "nexuz/" + config.APP_VERSION})
    try:
        with urllib.request.urlopen(request, timeout=10) as response:
            return 200 <= response.status < 300
    except Exception as err:       # network problem, wrong key, unverified sender ...
        log.warning("Resend could not send an email: %s", err)
        return False
