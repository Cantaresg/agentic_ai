from __future__ import annotations

from fastapi import APIRouter, HTTPException
from pydantic import BaseModel, Field

from docstudio.services import gemini_client, secrets_store

router = APIRouter(prefix="/settings", tags=["settings"])


class GeminiKeyBody(BaseModel):
    api_key: str = Field(min_length=8, description="Gemini API key (never logged or returned)")


@router.get("/providers")
def list_providers() -> dict:
    g = secrets_store.gemini_key_status()
    return {
        "gemini": g,
        "elevenlabs": {"configured": False, "last_4": None},
        "runpod": {"configured": False, "last_4": None},
        "b2": {"configured": False, "last_4": None},
    }


@router.post("/providers/gemini")
def set_gemini_key(body: GeminiKeyBody) -> dict:
    secrets_store.set_gemini_api_key(body.api_key.strip())
    return secrets_store.gemini_key_status()


@router.delete("/providers/gemini")
def remove_gemini_key() -> dict:
    secrets_store.delete_gemini_api_key()
    return secrets_store.gemini_key_status()


@router.get("/providers/gemini/test")
def test_gemini() -> dict:
    r = gemini_client.ping()
    if r.get("configured") is False:
        raise HTTPException(status_code=400, detail="Gemini API key is not configured")
    if r.get("ok") is False:
        status = int(r.get("status_code") or 502)
        if status < 400 or status > 599:
            status = 502
        raise HTTPException(
            status_code=status,
            detail=r.get("message")
            or r.get("error")
            or "Gemini test call failed",
        )
    return r
