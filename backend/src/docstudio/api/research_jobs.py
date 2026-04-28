"""Researcher async job state machine APIs."""

from __future__ import annotations

import hashlib
import uuid
from datetime import datetime, timedelta, timezone
from typing import Any, Literal

from fastapi import APIRouter, HTTPException
from pydantic import BaseModel, Field
from sqlmodel import select

from docstudio.db import session_scope
from docstudio.models.tables import Episode, Project, ResearchJob, ResearchJobEvent
from docstudio.services.research_events import record_job_event
from docstudio.services.research_pipeline import dispatch_due_jobs

router = APIRouter(prefix="/research-jobs", tags=["research-jobs"])

ResearchJobStatus = Literal[
    "queued",
    "running",
    "blocked_external",
    "ready_for_review",
    "approved",
    "superseded",
    "failed_terminal",
]

VALID_TRANSITIONS: dict[str, set[str]] = {
    "queued": {"running", "blocked_external", "failed_terminal"},
    "running": {"blocked_external", "ready_for_review", "failed_terminal"},
    "blocked_external": {"queued", "running", "failed_terminal"},
    "ready_for_review": {"approved", "superseded", "running", "failed_terminal"},
    "approved": {"superseded"},
    "superseded": set(),
    "failed_terminal": {"queued"},
}


def _utcnow() -> datetime:
    return datetime.now(timezone.utc)


def _iso(dt: datetime | None) -> str | None:
    if dt is None:
        return None
    return dt.isoformat()


def _hash_payload(project_id: str, episode_id: str, payload: dict[str, Any]) -> str:
    raw = f"{project_id}:{episode_id}:{payload}".encode("utf-8")
    return hashlib.sha256(raw).hexdigest()


class EnqueueResearchJob(BaseModel):
    input_payload: dict[str, Any] = Field(
        default_factory=dict,
        description="Research request payload (topic, focus notes, etc.)",
    )
    run_after_seconds: int = Field(default=0, ge=0, le=86400)
    dedupe: bool = True
    reuse_approved_same_hash: bool = True


class TransitionBody(BaseModel):
    to_status: ResearchJobStatus
    blocked_reason: str | None = None
    last_error: str | None = None
    dossier_json: dict[str, Any] | None = None
    run_after_seconds: int = Field(default=0, ge=0, le=86400)


class DispatchBody(BaseModel):
    limit: int = Field(default=3, ge=1, le=50)


class JobOut(BaseModel):
    id: str
    project_id: str
    episode_id: str
    status: ResearchJobStatus
    attempt_count: int
    dossier_version: int
    parent_job_id: str | None = None
    input_hash: str
    input_payload: dict[str, Any] = Field(default_factory=dict)
    queued_at: str
    run_after: str | None = None
    lease_owner: str = ""
    lease_expires_at: str | None = None
    started_at: str | None = None
    finished_at: str | None = None
    blocked_reason: str = ""
    last_error: str = ""
    dossier_json: dict[str, Any] | None = None


class JobEventOut(BaseModel):
    id: str
    job_id: str
    project_id: str
    episode_id: str
    event_type: str
    from_status: str
    to_status: str
    worker_id: str
    message: str
    payload_json: dict[str, Any]
    created_at: str


def _to_out(j: ResearchJob) -> JobOut:
    return JobOut(
        id=j.id,
        project_id=j.project_id,
        episode_id=j.episode_id,
        status=j.status,  # type: ignore[arg-type]
        attempt_count=j.attempt_count,
        dossier_version=j.dossier_version,
        parent_job_id=j.parent_job_id,
        input_hash=j.input_hash,
        input_payload=j.input_payload,
        queued_at=_iso(j.queued_at) or "",
        run_after=_iso(j.run_after),
        lease_owner=j.lease_owner,
        lease_expires_at=_iso(j.lease_expires_at),
        started_at=_iso(j.started_at),
        finished_at=_iso(j.finished_at),
        blocked_reason=j.blocked_reason,
        last_error=j.last_error,
        dossier_json=j.dossier_json,
    )


def _event_out(e: ResearchJobEvent) -> JobEventOut:
    return JobEventOut(
        id=e.id,
        job_id=e.job_id,
        project_id=e.project_id,
        episode_id=e.episode_id,
        event_type=e.event_type,
        from_status=e.from_status,
        to_status=e.to_status,
        worker_id=e.worker_id,
        message=e.message,
        payload_json=e.payload_json,
        created_at=_iso(e.created_at) or "",
    )


@router.post("/episodes/{episode_id}", status_code=201)
def enqueue_research_job(episode_id: str, body: EnqueueResearchJob) -> JobOut:
    now = _utcnow()
    with session_scope() as s:
        episode = s.get(Episode, episode_id)
        if not episode:
            raise HTTPException(status_code=404, detail="Episode not found")
        project = s.get(Project, episode.project_id)
        if not project:
            raise HTTPException(status_code=404, detail="Project not found")

        input_hash = _hash_payload(project.id, episode.id, body.input_payload)
        if body.dedupe:
            active_q = (
                select(ResearchJob)
                .where(ResearchJob.episode_id == episode.id)
                .where(ResearchJob.input_hash == input_hash)
                .where(ResearchJob.status.in_(["queued", "running", "blocked_external", "ready_for_review"]))  # type: ignore[attr-defined]
                .order_by(ResearchJob.created_at.desc())
            )
            existing_active = s.exec(active_q).first()  # type: ignore[call-arg]
            if existing_active:
                record_job_event(
                    s,
                    existing_active,
                    "dedupe_reused_active",
                    from_status=existing_active.status,
                    to_status=existing_active.status,
                    message="enqueue deduped to existing active job",
                    payload_json={"input_hash": input_hash},
                )
                return _to_out(existing_active)

            if body.reuse_approved_same_hash:
                approved_q = (
                    select(ResearchJob)
                    .where(ResearchJob.episode_id == episode.id)
                    .where(ResearchJob.input_hash == input_hash)
                    .where(ResearchJob.status == "approved")
                    .order_by(ResearchJob.created_at.desc())
                )
                existing_approved = s.exec(approved_q).first()  # type: ignore[call-arg]
                if existing_approved:
                    record_job_event(
                        s,
                        existing_approved,
                        "dedupe_reused_approved",
                        from_status=existing_approved.status,
                        to_status=existing_approved.status,
                        message="enqueue reused approved same-hash snapshot",
                        payload_json={"input_hash": input_hash},
                    )
                    return _to_out(existing_approved)

        latest_q = (
            select(ResearchJob)
            .where(ResearchJob.episode_id == episode.id)
            .order_by(ResearchJob.dossier_version.desc(), ResearchJob.created_at.desc())
        )
        latest = s.exec(latest_q).first()  # type: ignore[call-arg]
        next_version = (latest.dossier_version + 1) if latest else 1
        parent_job_id = latest.id if latest else None

        job = ResearchJob(
            id=str(uuid.uuid4()),
            project_id=project.id,
            episode_id=episode.id,
            status="queued",
            attempt_count=0,
            dossier_version=next_version,
            parent_job_id=parent_job_id,
            input_hash=input_hash,
            input_payload=body.input_payload,
            queued_at=now,
            run_after=now + timedelta(seconds=body.run_after_seconds) if body.run_after_seconds else None,
            created_at=now,
            updated_at=now,
        )
        s.add(job)
        record_job_event(
            s,
            job,
            "enqueued",
            from_status="",
            to_status="queued",
            message="research job enqueued",
            payload_json={
                "run_after_seconds": body.run_after_seconds,
                "input_hash": input_hash,
                "dossier_version": next_version,
                "parent_job_id": parent_job_id,
            },
        )
        return _to_out(job)


@router.get("/episodes/{episode_id}")
def list_research_jobs(episode_id: str) -> list[JobOut]:
    with session_scope() as s:
        if not s.get(Episode, episode_id):
            raise HTTPException(status_code=404, detail="Episode not found")
        rows = s.exec(
            select(ResearchJob)
            .where(ResearchJob.episode_id == episode_id)
            .order_by(ResearchJob.created_at.desc())
        ).all()  # type: ignore[call-arg]
    return [_to_out(r) for r in rows]


@router.post("/{job_id}/transition")
def transition_research_job(job_id: str, body: TransitionBody) -> JobOut:
    now = _utcnow()
    with session_scope() as s:
        job = s.get(ResearchJob, job_id)
        if not job:
            raise HTTPException(status_code=404, detail="Research job not found")
        from_status = job.status

        allowed = VALID_TRANSITIONS.get(job.status, set())
        if body.to_status not in allowed:
            raise HTTPException(
                status_code=409,
                detail=f"Invalid transition {job.status} -> {body.to_status}",
            )

        # Apply transition
        job.status = body.to_status
        job.updated_at = now
        if body.blocked_reason is not None:
            job.blocked_reason = body.blocked_reason
        if body.last_error is not None:
            job.last_error = body.last_error
        if body.dossier_json is not None:
            job.dossier_json = body.dossier_json

        if body.to_status == "running":
            job.started_at = now
            job.attempt_count += 1
            job.run_after = None
            job.lease_expires_at = None
        elif body.to_status == "blocked_external":
            job.run_after = now + timedelta(seconds=body.run_after_seconds or 60)
            job.lease_expires_at = None
        elif body.to_status in {"ready_for_review", "approved", "failed_terminal", "superseded"}:
            job.finished_at = now
            job.run_after = None
            job.lease_expires_at = None

        # Approve means this dossier becomes active on Episode.
        if body.to_status == "approved":
            if not job.dossier_json:
                raise HTTPException(status_code=400, detail="approved requires dossier_json")
            episode = s.get(Episode, job.episode_id)
            if not episode:
                raise HTTPException(status_code=404, detail="Episode not found")
            episode.research_dossier_json = job.dossier_json
            episode.updated_at = now

            # Supersede prior approved jobs for same episode.
            rows = s.exec(
                select(ResearchJob)
                .where(ResearchJob.episode_id == job.episode_id)
                .where(ResearchJob.id != job.id)
                .where(ResearchJob.status == "approved")
            ).all()  # type: ignore[call-arg]
            for other in rows:
                other.status = "superseded"
                other.updated_at = now
                other.finished_at = now
                record_job_event(
                    s,
                    other,
                    "superseded_by_approval",
                    from_status="approved",
                    to_status="superseded",
                    message=f"superseded by approved job {job.id}",
                    payload_json={"approved_job_id": job.id},
                )

        record_job_event(
            s,
            job,
            "manual_transition",
            from_status=from_status,
            to_status=job.status,
            message="manual transition via API",
            payload_json={
                "blocked_reason": body.blocked_reason,
                "run_after_seconds": body.run_after_seconds,
                "has_dossier_payload": body.dossier_json is not None,
            },
        )

        return _to_out(job)


@router.post("/dispatch")
def dispatch_research_jobs(body: DispatchBody) -> dict[str, Any]:
    processed = dispatch_due_jobs(limit=body.limit)
    return {
        "processed_count": len(processed),
        "jobs": [_to_out(j).model_dump() for j in processed],
    }


@router.get("/{job_id}/events")
def list_job_events(job_id: str) -> list[JobEventOut]:
    with session_scope() as s:
        job = s.get(ResearchJob, job_id)
        if not job:
            raise HTTPException(status_code=404, detail="Research job not found")
        rows = s.exec(
            select(ResearchJobEvent)
            .where(ResearchJobEvent.job_id == job_id)
            .order_by(ResearchJobEvent.created_at.asc())
        ).all()  # type: ignore[call-arg]
    return [_event_out(r) for r in rows]
