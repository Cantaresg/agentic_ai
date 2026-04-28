"""Append-only audit/event log for research job lifecycle."""

from __future__ import annotations

import uuid
from datetime import datetime, timezone
from typing import Any

from sqlmodel import Session

from docstudio.models.tables import ResearchJob, ResearchJobEvent


def _utcnow() -> datetime:
    return datetime.now(timezone.utc)


def record_job_event(
    session: Session,
    job: ResearchJob,
    event_type: str,
    *,
    from_status: str | None = None,
    to_status: str | None = None,
    worker_id: str = "",
    message: str = "",
    payload_json: dict[str, Any] | None = None,
) -> ResearchJobEvent:
    event = ResearchJobEvent(
        id=str(uuid.uuid4()),
        job_id=job.id,
        project_id=job.project_id,
        episode_id=job.episode_id,
        event_type=event_type,
        from_status=from_status or "",
        to_status=to_status or "",
        worker_id=worker_id,
        message=message[:1000],
        payload_json=payload_json or {},
        created_at=_utcnow(),
    )
    session.add(event)
    return event
