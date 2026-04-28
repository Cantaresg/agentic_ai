"""Research job dispatcher/worker utilities (pipeline-first, UI-agnostic)."""

from __future__ import annotations

from collections import deque
import os
import socket
import uuid
from datetime import datetime, timedelta, timezone
from typing import Any

from sqlmodel import select

from docstudio.db import session_scope
from docstudio.models.tables import Episode, ResearchJob
from docstudio.services.research_events import record_job_event
from docstudio.services import gemini_client

MAX_ATTEMPTS = 8
BASE_BACKOFF_SECONDS = 30
LEASE_SECONDS = 120
RECOVERY_REQUEUE_SECONDS = 10
DEFAULT_WORKER_ID = f"{socket.gethostname()}:{os.getpid()}:{uuid.uuid4().hex[:8]}"


def _utcnow() -> datetime:
    return datetime.now(timezone.utc)


def _as_aware_utc(dt: datetime | None) -> datetime | None:
    """Normalize datetime values so naive/aware comparisons are safe.

    SQLite may return naive datetimes depending on driver settings.
    We treat naive values as UTC.
    """
    if dt is None:
        return None
    if dt.tzinfo is None:
        return dt.replace(tzinfo=timezone.utc)
    return dt.astimezone(timezone.utc)


def _eligible(job: ResearchJob, now: datetime) -> bool:
    run_after = _as_aware_utc(job.run_after)
    lease_expires_at = _as_aware_utc(job.lease_expires_at)
    if job.status not in {"queued", "blocked_external"}:
        return False
    if run_after and run_after > now:
        return False
    if lease_expires_at and lease_expires_at > now:
        return False
    return True


def _next_backoff_seconds(attempt_count: int) -> int:
    # 30s, 60s, 120s, 240s ... capped
    exp = max(attempt_count - 1, 0)
    return min(BASE_BACKOFF_SECONDS * (2**exp), 30 * 60)


def _renew_lease(job: ResearchJob, worker_id: str, seconds: int = LEASE_SECONDS) -> bool:
    """Heartbeat lease renewal for long-running steps."""
    if job.lease_owner != worker_id:
        return False
    job.lease_expires_at = _utcnow() + timedelta(seconds=seconds)
    job.updated_at = _utcnow()
    return True


def _build_dossier_draft(
    episode_id: str, topic: str, input_payload: dict[str, Any], dossier_version: int
) -> dict[str, Any]:
    now = _utcnow().isoformat()
    return {
        "episode_id": episode_id,
        "version": dossier_version,
        "discussion_summary": f"Auto draft generated for topic: {topic}",
        "era_context": {
            "period_label": "to_be_refined",
            "geographic_focus": [],
            "technology_available": [],
            "social_context": "to_be_researched",
            "political_context": "to_be_researched",
            "religious_context": "to_be_researched",
            "everyday_life": "to_be_researched",
            "key_unknowns": [],
            "verification_status": "unverified",
            "user_notes": None,
        },
        "timeline": [],
        "characters": [],
        "key_concepts": input_payload.get("key_concepts", []),
        "reasonable_errors": [],
        "open_questions": [
            "Verify historical timeline with primary sources",
            "Add character biographies and citation links",
        ],
        "citations": [],
        "user_assertions": [],
        "summary": f"Research draft queued and processed at {now}",
        "locked_at": None,
        "user_signoff": False,
        "meta": {
            "generated_by": "research_dispatcher_v1",
            "topic": topic,
            "input_payload": input_payload,
        },
    }


def _process_one(job: ResearchJob, worker_id: str, session) -> ResearchJob:
    now = _utcnow()
    if job.lease_owner != worker_id:
        # Lost lease or claimed by another worker; skip.
        return job
    if not _renew_lease(job, worker_id):
        return job
    record_job_event(
        session,
        job,
        "lease_renew",
        from_status=job.status,
        to_status=job.status,
        worker_id=worker_id,
        message="lease renewed before processing",
    )

    # Connectivity gate: if Gemini is unavailable, pause this job and retry later.
    ping = gemini_client.ping()
    _renew_lease(job, worker_id)
    record_job_event(
        session,
        job,
        "ping_result",
        from_status=job.status,
        to_status=job.status,
        worker_id=worker_id,
        message="gemini ping completed",
        payload_json={
            "ok": bool(ping.get("ok")),
            "model": ping.get("model"),
            "status_code": ping.get("status_code"),
        },
    )
    if not ping.get("ok"):
        code = int(ping.get("status_code") or 502)
        msg = str(ping.get("message") or ping.get("error") or "Gemini unavailable")
        if code in {429, 502, 503, 504}:
            if job.attempt_count >= MAX_ATTEMPTS:
                from_status = job.status
                job.status = "failed_terminal"
                job.finished_at = now
                job.last_error = f"max attempts reached: {msg}"
                record_job_event(
                    session,
                    job,
                    "max_attempts_reached",
                    from_status=from_status,
                    to_status=job.status,
                    worker_id=worker_id,
                    message=job.last_error,
                    payload_json={"status_code": code},
                )
            else:
                delay = _next_backoff_seconds(job.attempt_count)
                cb_delay = int(ping.get("retry_after_s") or ping.get("circuit_cooldown_s") or 0)
                delay = max(delay, cb_delay)
                from_status = job.status
                job.status = "blocked_external"
                job.blocked_reason = f"gemini_unavailable:{code}"
                job.last_error = msg[:1000]
                job.run_after = now + timedelta(seconds=delay)
                job.lease_owner = ""
                job.lease_expires_at = None
                record_job_event(
                    session,
                    job,
                    "retry_scheduled",
                    from_status=from_status,
                    to_status=job.status,
                    worker_id=worker_id,
                    message=f"transient upstream error; retry in {delay}s",
                    payload_json={
                        "status_code": code,
                        "delay_s": delay,
                        "circuit_retry_after_s": ping.get("retry_after_s"),
                        "circuit_cooldown_s": ping.get("circuit_cooldown_s"),
                    },
                )
            job.updated_at = now
            return job

        # Non-transient error -> terminal
        from_status = job.status
        job.status = "failed_terminal"
        job.finished_at = now
        job.last_error = msg[:1000]
        job.lease_owner = ""
        job.lease_expires_at = None
        job.updated_at = now
        record_job_event(
            session,
            job,
            "failed_terminal",
            from_status=from_status,
            to_status=job.status,
            worker_id=worker_id,
            message="non-transient upstream failure",
            payload_json={"status_code": code, "error": msg[:500]},
        )
        return job

    # Build a draft dossier for user curation/review.
    payload = job.input_payload or {}
    topic = str(payload.get("topic") or "unspecified topic")
    from_status = job.status
    job.dossier_json = _build_dossier_draft(
        job.episode_id, topic, payload, dossier_version=job.dossier_version
    )
    _renew_lease(job, worker_id)
    job.status = "ready_for_review"
    job.finished_at = now
    job.lease_owner = ""
    job.lease_expires_at = None
    job.updated_at = now
    record_job_event(
        session,
        job,
        "dossier_ready_for_review",
        from_status=from_status,
        to_status=job.status,
        worker_id=worker_id,
        message="research draft generated and queued for human review",
        payload_json={"dossier_version": job.dossier_version, "topic": topic},
    )
    return job


def _recover_expired_running_jobs(now: datetime) -> int:
    """Recover orphaned running jobs whose lease has expired.

    These are likely jobs interrupted by process restart/crash.
    """
    recovered = 0
    with session_scope() as s:
        q = select(ResearchJob).where(ResearchJob.status == "running")
        rows = s.exec(q).all()  # type: ignore[call-arg]
        for job in rows:
            lease_expires_at = _as_aware_utc(job.lease_expires_at)
            if not lease_expires_at or lease_expires_at >= now:
                continue
            job.status = "blocked_external"
            job.blocked_reason = "lease_expired_recovered"
            job.last_error = "Recovered after stale running lease expiration"
            job.run_after = now + timedelta(seconds=RECOVERY_REQUEUE_SECONDS)
            job.lease_owner = ""
            job.lease_expires_at = None
            job.updated_at = now
            recovered += 1
            record_job_event(
                s,
                job,
                "lease_expired_recovered",
                from_status="running",
                to_status="blocked_external",
                message="recovered stale running job after lease expiration",
                payload_json={"requeue_delay_s": RECOVERY_REQUEUE_SECONDS},
            )
    return recovered


def reconcile_on_startup(worker_id: str = DEFAULT_WORKER_ID) -> dict[str, int]:
    """Reconcile job state after process restart.

    Rules:
    - running + expired lease -> blocked_external (requeue)
    - running + no lease owner -> blocked_external (requeue)
    - running + lease owner different from this worker and unexpired -> leave as-is
    - blocked_external with missing run_after -> set short run_after
    """
    now = _utcnow()
    recovered_expired = _recover_expired_running_jobs(now)
    recovered_missing_owner = 0
    fixed_missing_run_after = 0

    with session_scope() as s:
        # Recover running jobs that have no owner (likely crash between state write and lease write).
        q_running = select(ResearchJob).where(ResearchJob.status == "running")
        running_rows = s.exec(q_running).all()  # type: ignore[call-arg]
        for job in running_rows:
            if job.lease_owner:
                continue
            from_status = job.status
            job.status = "blocked_external"
            job.blocked_reason = "startup_reconcile_missing_lease_owner"
            job.last_error = "Recovered on startup: running job had no lease owner"
            job.run_after = now + timedelta(seconds=RECOVERY_REQUEUE_SECONDS)
            job.lease_expires_at = None
            job.updated_at = now
            recovered_missing_owner += 1
            record_job_event(
                s,
                job,
                "startup_reconcile_requeued",
                from_status=from_status,
                to_status=job.status,
                worker_id=worker_id,
                message="startup reconcile recovered running job with missing lease owner",
                payload_json={"requeue_delay_s": RECOVERY_REQUEUE_SECONDS},
            )

        # Ensure blocked_external has a run_after to prevent tight loops.
        q_blocked = select(ResearchJob).where(ResearchJob.status == "blocked_external")
        blocked_rows = s.exec(q_blocked).all()  # type: ignore[call-arg]
        for job in blocked_rows:
            if job.run_after is not None:
                continue
            job.run_after = now + timedelta(seconds=RECOVERY_REQUEUE_SECONDS)
            job.updated_at = now
            fixed_missing_run_after += 1
            record_job_event(
                s,
                job,
                "startup_reconcile_fixed_run_after",
                from_status=job.status,
                to_status=job.status,
                worker_id=worker_id,
                message="startup reconcile set missing run_after on blocked_external job",
                payload_json={"run_after_s": RECOVERY_REQUEUE_SECONDS},
            )

    return {
        "recovered_expired_running": recovered_expired,
        "recovered_missing_owner": recovered_missing_owner,
        "fixed_missing_run_after": fixed_missing_run_after,
    }


def _claim_due_jobs(limit: int, worker_id: str) -> list[str]:
    """Atomically claim due jobs by writing a short lease."""
    now = _utcnow()
    claimed_ids: list[str] = []
    _recover_expired_running_jobs(now)
    with session_scope() as s:
        q = (
            select(ResearchJob)
            .where(ResearchJob.status.in_(["queued", "blocked_external"]))  # type: ignore[attr-defined]
            .order_by(ResearchJob.queued_at.asc())
        )
        rows = s.exec(q).all()  # type: ignore[call-arg]
        eligible = [r for r in rows if _eligible(r, now)]

        # Fair scheduling: round-robin across episodes so one noisy episode
        # cannot monopolize the dispatcher batch.
        per_episode: dict[str, deque[ResearchJob]] = {}
        for job in eligible:
            per_episode.setdefault(job.episode_id, deque()).append(job)

        due: list[ResearchJob] = []
        episode_cycle = deque(per_episode.keys())
        while episode_cycle and len(due) < limit:
            episode_id = episode_cycle.popleft()
            queue = per_episode[episode_id]
            if queue:
                due.append(queue.popleft())
            if queue and len(due) < limit:
                episode_cycle.append(episode_id)

        for job in due:
            prev_status = job.status
            # Best-effort lease claim. In SQLite single-process this is sufficient;
            # in multi-process this narrows races using lease window + owner checks.
            job.status = "running"
            job.started_at = now
            job.attempt_count += 1
            job.updated_at = now
            job.run_after = None
            job.blocked_reason = ""
            job.last_error = ""
            job.lease_owner = worker_id
            job.lease_expires_at = now + timedelta(seconds=LEASE_SECONDS)
            claimed_ids.append(job.id)
            record_job_event(
                s,
                job,
                "claimed",
                from_status=prev_status,
                to_status="running",
                worker_id=worker_id,
                message="job claimed by dispatcher worker",
                payload_json={"lease_seconds": LEASE_SECONDS},
            )
    return claimed_ids


def dispatch_due_jobs(limit: int = 3, worker_id: str = DEFAULT_WORKER_ID) -> list[ResearchJob]:
    """Run at most `limit` eligible research jobs.

    Designed to be called by:
    - API endpoint (manual dispatch)
    - external scheduler / future background runner
    """
    processed: list[ResearchJob] = []
    claimed = _claim_due_jobs(limit=limit, worker_id=worker_id)
    if not claimed:
        return processed

    now = _utcnow()
    with session_scope() as s:
        for job_id in claimed:
            job = s.get(ResearchJob, job_id)
            if not job:
                continue
            if job.lease_owner != worker_id:
                continue
            if not s.get(Episode, job.episode_id):
                job.status = "failed_terminal"
                job.last_error = "episode_missing"
                job.finished_at = now
                job.lease_owner = ""
                job.lease_expires_at = None
                job.updated_at = now
                processed.append(job)
                continue
            processed.append(_process_one(job, worker_id=worker_id, session=s))

    return processed
