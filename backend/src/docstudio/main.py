"""Doc Studio — FastAPI entry (Phase 1)."""

from __future__ import annotations

import asyncio
import logging
from contextlib import asynccontextmanager

from fastapi import FastAPI
from fastapi.middleware.cors import CORSMiddleware

from docstudio.api import health, projects, research_jobs, settings_routes
from docstudio.config import settings
from docstudio.db import init_db
from docstudio.services.research_pipeline import (
    DEFAULT_WORKER_ID,
    dispatch_due_jobs,
    reconcile_on_startup,
)
from docstudio.services import secrets_store

logging.basicConfig(
    level=getattr(logging, settings.log_level.upper(), logging.INFO),
    format="%(asctime)s %(levelname)s %(name)s: %(message)s",
)
log = logging.getLogger("docstudio")


async def _auto_dispatch_loop(stop: asyncio.Event) -> None:
    """Background dispatcher: processes due research jobs without UI/manual triggers."""
    log.info(
        "research-dispatcher: started (interval=%ss batch=%s worker=%s)",
        settings.auto_dispatch_interval_s,
        settings.auto_dispatch_batch_size,
        DEFAULT_WORKER_ID,
    )
    while not stop.is_set():
        try:
            processed = await asyncio.to_thread(
                dispatch_due_jobs, settings.auto_dispatch_batch_size, DEFAULT_WORKER_ID
            )
            if processed:
                log.info("research-dispatcher: processed %s job(s)", len(processed))
        except Exception as e:  # noqa: BLE001
            log.exception("research-dispatcher: loop error: %s", e)
        try:
            await asyncio.wait_for(
                stop.wait(), timeout=max(1, settings.auto_dispatch_interval_s)
            )
        except TimeoutError:
            pass
    log.info("research-dispatcher: stopped")


@asynccontextmanager
async def lifespan(_app: FastAPI):
    init_db()
    log.info("docstudio: database initialized at %s", settings.database_url)
    g = secrets_store.gemini_key_status()
    log.info(
        "gemini: configured=%s (keys never logged)",
        g.get("configured"),
    )
    reconcile = await asyncio.to_thread(reconcile_on_startup, DEFAULT_WORKER_ID)
    log.info("research-dispatcher: startup reconcile summary=%s", reconcile)
    stop = asyncio.Event()
    task: asyncio.Task | None = None
    if settings.auto_dispatch_enabled:
        task = asyncio.create_task(_auto_dispatch_loop(stop))
        _app.state.research_dispatcher_stop = stop
        _app.state.research_dispatcher_task = task
    yield
    if task:
        stop.set()
        await task
    log.info("docstudio: shutdown")


def create_app() -> FastAPI:
    app = FastAPI(
        title="Doc Studio API",
        version="0.1.0",
        lifespan=lifespan,
    )
    app.add_middleware(
        CORSMiddleware,
        allow_origins=settings.cors_origins,
        allow_credentials=True,
        allow_methods=["*"],
        allow_headers=["*"],
    )
    app.include_router(health.router, prefix="/api")
    app.include_router(settings_routes.router, prefix="/api")
    app.include_router(projects.router, prefix="/api")
    app.include_router(research_jobs.router, prefix="/api")
    return app


app = create_app()
