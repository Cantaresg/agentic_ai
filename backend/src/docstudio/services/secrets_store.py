"""
API key storage. Primary: OS keyring. Dev fallback: GEMINI_* env vars (never log values).

Frontend never receives raw keys — only { configured, last_4 }.
"""

import os
import re

import keyring
import keyring.errors
from dotenv import load_dotenv

SERVICE = "docstudio"
_ACCOUNT_GEMINI = "gemini_api_key"
_ACCOUNT_ELEVENLABS = "elevenlabs_api_key"
_ACCOUNT_RUNPOD = "runpod_api_key"
_ACCOUNT_B2_KEY_ID = "b2_key_id"
_ACCOUNT_B2_APP_KEY = "b2_app_key"

_SECRETS_FOR_LOG_REDACT = re.compile(
    r"(?i)(AIza[0-9A-Za-z_\-]{20,}|"
    r"sk-[0-9A-Za-z]{20,}|"
    r"rpl_[0-9A-Za-z_\-]+|"
    r"k00[a-z0-9_\-]{20,})"
)


def _last4(value: str | None) -> str | None:
    if not value or len(value) < 4:
        return None
    return value[-4:]


def redact_for_log(text: str) -> str:
    return _SECRETS_FOR_LOG_REDACT.sub("***REDACTED***", text)


# --- Gemini ---

def get_gemini_api_key() -> str | None:
    p = keyring.get_password(SERVICE, _ACCOUNT_GEMINI)
    if p:
        return p
    load_dotenv(override=False)
    return os.environ.get("GEMINI_API_KEY") or os.environ.get("GOOGLE_API_KEY")


def set_gemini_api_key(key: str) -> None:
    keyring.set_password(SERVICE, _ACCOUNT_GEMINI, key)


def delete_gemini_api_key() -> None:
    try:
        keyring.delete_password(SERVICE, _ACCOUNT_GEMINI)
    except keyring.errors.PasswordDeleteError:
        pass
    for env in ("GEMINI_API_KEY", "GOOGLE_API_KEY"):
        if env in os.environ:
            # Cannot unset from parent; document that .env wins until removed manually.
            pass


def gemini_key_status() -> dict:
    k = get_gemini_api_key()
    return {
        "configured": k is not None and len(k.strip()) > 0,
        "last_4": _last4(k) if k else None,
    }
