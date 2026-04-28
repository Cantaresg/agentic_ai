"""SQLModel ORM tables."""

from __future__ import annotations

import uuid
from datetime import datetime, timezone
from typing import Any

from sqlalchemy import Column, JSON
from sqlmodel import Field, SQLModel


def _utcnow() -> datetime:
    return datetime.now(timezone.utc)


class Project(SQLModel, table=True):
    id: str = Field(default_factory=lambda: str(uuid.uuid4()), primary_key=True)
    title: str
    production_type: str
    logline: str = ""
    brief_json: dict[str, Any] = Field(default_factory=dict, sa_column=Column(JSON))
    created_at: datetime = Field(default_factory=_utcnow)
    updated_at: datetime = Field(default_factory=_utcnow)


class Episode(SQLModel, table=True):
    id: str = Field(default_factory=lambda: str(uuid.uuid4()), primary_key=True)
    project_id: str = Field(foreign_key="project.id", index=True)
    title: str
    logline: str = ""
    target_runtime_s: int = 600
    research_dossier_json: dict[str, Any] | None = Field(default=None, sa_column=Column(JSON))
    created_at: datetime = Field(default_factory=_utcnow)
    updated_at: datetime = Field(default_factory=_utcnow)


class ResearchJob(SQLModel, table=True):
    id: str = Field(default_factory=lambda: str(uuid.uuid4()), primary_key=True)
    project_id: str = Field(foreign_key="project.id", index=True)
    episode_id: str = Field(foreign_key="episode.id", index=True)
    status: str = Field(default="queued", index=True)
    attempt_count: int = 0
    dossier_version: int = 1
    parent_job_id: str | None = Field(default=None, index=True)
    input_hash: str = Field(index=True)
    input_payload: dict[str, Any] = Field(default_factory=dict, sa_column=Column(JSON))
    queued_at: datetime = Field(default_factory=_utcnow)
    run_after: datetime | None = None
    lease_owner: str = ""
    lease_expires_at: datetime | None = None
    started_at: datetime | None = None
    finished_at: datetime | None = None
    blocked_reason: str = ""
    last_error: str = ""
    dossier_json: dict[str, Any] | None = Field(default=None, sa_column=Column(JSON))
    created_at: datetime = Field(default_factory=_utcnow)
    updated_at: datetime = Field(default_factory=_utcnow)


class ResearchJobEvent(SQLModel, table=True):
    id: str = Field(default_factory=lambda: str(uuid.uuid4()), primary_key=True)
    job_id: str = Field(foreign_key="researchjob.id", index=True)
    project_id: str = Field(foreign_key="project.id", index=True)
    episode_id: str = Field(foreign_key="episode.id", index=True)
    event_type: str = Field(index=True)  # enqueue|claim|lease_renew|transition|retry_scheduled|...
    from_status: str = ""
    to_status: str = ""
    worker_id: str = ""
    message: str = ""
    payload_json: dict[str, Any] = Field(default_factory=dict, sa_column=Column(JSON))
    created_at: datetime = Field(default_factory=_utcnow, index=True)
