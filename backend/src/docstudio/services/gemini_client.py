"""Minimal Gemini client: ping + structured output hooks (full Gem loops in a later slice)."""

from __future__ import annotations

import random
import threading
import time
from typing import Any, TypeVar

from google import genai
from google.genai import errors, types
from pydantic import BaseModel

from docstudio.services import secrets_store

T = TypeVar("T", bound=BaseModel)

# Connectivity-check fallback chain.
# 1. Prefer stable production model.
# 2. Fall back to preview if capacity is constrained.
TEST_MODELS = [
    "gemini-2.5-flash",
    "gemini-3.1-flash-lite-preview",
]

# Circuit-breaker / rate-shaping (process-local).
_CB_LOCK = threading.Lock()
_CB_FAILURE_STREAK = 0
_CB_OPEN_UNTIL_MONO = 0.0
_CB_OPEN_BASE_S = 20.0
_CB_OPEN_MAX_S = 180.0
_CB_TRIP_AFTER = 3


def _cb_now() -> float:
    return time.monotonic()


def _cb_remaining_s() -> float:
    rem = _CB_OPEN_UNTIL_MONO - _cb_now()
    return rem if rem > 0 else 0.0


def _cb_is_open() -> bool:
    with _CB_LOCK:
        return _CB_OPEN_UNTIL_MONO > _cb_now()


def _cb_record_success() -> None:
    global _CB_FAILURE_STREAK, _CB_OPEN_UNTIL_MONO
    with _CB_LOCK:
        _CB_FAILURE_STREAK = 0
        _CB_OPEN_UNTIL_MONO = 0.0


def _cb_record_transient_failure() -> float:
    """Record transient upstream failure and maybe open breaker. Returns cooldown seconds."""
    global _CB_FAILURE_STREAK, _CB_OPEN_UNTIL_MONO
    with _CB_LOCK:
        _CB_FAILURE_STREAK += 1
        if _CB_FAILURE_STREAK < _CB_TRIP_AFTER:
            return 0.0
        exp = _CB_FAILURE_STREAK - _CB_TRIP_AFTER
        cooldown = min(_CB_OPEN_BASE_S * (2**exp), _CB_OPEN_MAX_S)
        # jitter (up to +25%) to avoid synchronized retries across workers/processes.
        cooldown *= 1.0 + random.uniform(0.0, 0.25)
        _CB_OPEN_UNTIL_MONO = _cb_now() + cooldown
        return round(cooldown, 1)


def get_client() -> genai.Client | None:
    key = secrets_store.get_gemini_api_key()
    if not key:
        return None
    return genai.Client(api_key=key)


def ping() -> dict[str, Any]:
    client = get_client()
    if not client:
        return {
            "configured": False,
            "ok": False,
            "error": "no_api_key",
        }
    if _cb_is_open():
        rem = round(_cb_remaining_s(), 1)
        return {
            "configured": True,
            "ok": False,
            "status_code": 503,
            "error": "circuit_open",
            "message": f"Gemini circuit breaker open; retry after ~{rem}s",
            "retry_after_s": rem,
            "attempts": [],
        }
    attempts: list[dict[str, Any]] = []
    # Retry policy: for temporary capacity issues only.
    retry_delays_s = [0.0, 1.5, 4.0]

    for model in TEST_MODELS:
        for delay in retry_delays_s:
            if delay > 0:
                time.sleep(delay)
            t0 = time.perf_counter()
            try:
                r = client.models.generate_content(
                    model=model,
                    contents="Reply with the single word: pong",
                    config=types.GenerateContentConfig(
                        max_output_tokens=8,
                    ),
                )
                latency_ms = round((time.perf_counter() - t0) * 1000, 1)
                text = (r.text or "").strip()
                if text:
                    _cb_record_success()
                    return {
                        "configured": True,
                        "ok": True,
                        "model": model,
                        "latency_ms": latency_ms,
                        "preview": text[:200],
                        "attempts": attempts,
                    }
                attempts.append(
                    {
                        "model": model,
                        "status_code": 502,
                        "error": "empty_response",
                        "message": "Model returned empty response",
                    }
                )
            except errors.ClientError as e:
                attempts.append(
                    {
                        "model": model,
                        "status_code": e.code,
                        "error": "gemini_client_error",
                        "message": str(e)[:500],
                    }
                )
                # 503 often transient; retry same model with backoff.
                if e.code == 503:
                    _cb_record_transient_failure()
                    continue
                # 429/404/etc usually not fixed by immediate retry on same model.
                if e.code in {429, 502, 503, 504}:
                    _cb_record_transient_failure()
                break
            except Exception as e:  # noqa: BLE001
                attempts.append(
                    {
                        "model": model,
                        "status_code": 502,
                        "error": type(e).__name__,
                        "message": str(e)[:500],
                    }
                )
                _cb_record_transient_failure()
                break

    last = attempts[-1] if attempts else {}
    if int(last.get("status_code") or 0) in {429, 502, 503, 504}:
        cooldown = _cb_record_transient_failure()
    else:
        cooldown = 0.0
    return {
        "configured": True,
        "ok": False,
        "model": last.get("model"),
        "status_code": last.get("status_code", 502),
        "error": last.get("error", "gemini_test_failed"),
        "message": last.get("message", "Gemini test call failed"),
        "circuit_cooldown_s": cooldown,
        "attempts": attempts,
    }


def generate_pydantic(
    system_instruction: str,
    user_text: str,
    response_schema: type[T],
    model: str = "gemini-2.0-flash",
) -> T:
    """Call Gemini with JSON schema response; parse into Pydantic. Raises on empty key or API error."""
    client = get_client()
    if not client:
        raise ValueError("Gemini API key is not configured")

    r = client.models.generate_content(
        model=model,
        contents=user_text,
        config=types.GenerateContentConfig(
            system_instruction=system_instruction,
            response_mime_type="application/json",
            response_schema=response_schema,
        ),
    )
    if not r.parsed:
        msg = (r.text or "empty response").strip()
        raise ValueError(f"Gemini returned no parsed object: {msg[:500]}")
    return r.parsed  # type: ignore[return-value]
