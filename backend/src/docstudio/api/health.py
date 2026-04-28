from fastapi import APIRouter

from docstudio.services import gemini_client

router = APIRouter(prefix="/health", tags=["health"])


@router.get("")
def health() -> dict:
    return {"status": "ok"}


@router.get("/gemini")
def health_gemini() -> dict:
    try:
        return gemini_client.ping()
    except Exception as e:  # noqa: BLE001 - surface last error only, no secrets
        return {
            "configured": True,
            "ok": False,
            "error": type(e).__name__,
            "message": str(e)[:300],
        }
