"""Project + episode CRUD (Phase 1 foundation)."""

from __future__ import annotations

import uuid
from datetime import datetime, timezone

from fastapi import APIRouter, HTTPException
from pydantic import BaseModel, Field
from sqlmodel import select

from docstudio.db import engine, session_scope
from docstudio.models.tables import Episode, Project

router = APIRouter(prefix="/projects", tags=["projects"])


def _utcnow() -> datetime:
    return datetime.now(timezone.utc)


class ProjectCreate(BaseModel):
    title: str = Field(min_length=1, max_length=500)
    production_type: str = Field(
        default="documentary",
        description="documentary | narrative_film | music_video | tutorial",
    )
    logline: str = ""


class ProjectOut(BaseModel):
    id: str
    title: str
    production_type: str
    logline: str
    created_at: datetime


@router.get("")
def list_projects() -> list[ProjectOut]:
    with session_scope() as s:
        rows = s.exec(select(Project).order_by(Project.created_at.desc())).all()  # type: ignore[call-arg]
    return [
        ProjectOut(
            id=p.id,
            title=p.title,
            production_type=p.production_type,
            logline=p.logline,
            created_at=p.created_at,
        )
        for p in rows
    ]


@router.post("", status_code=201)
def create_project(body: ProjectCreate) -> ProjectOut:
    p = Project(
        id=str(uuid.uuid4()),
        title=body.title,
        production_type=body.production_type,
        logline=body.logline,
        brief_json={},
        created_at=_utcnow(),
        updated_at=_utcnow(),
    )
    with session_scope() as s:
        s.add(p)
    return ProjectOut(
        id=p.id,
        title=p.title,
        production_type=p.production_type,
        logline=p.logline,
        created_at=p.created_at,
    )


@router.get("/{project_id}")
def get_project(project_id: str) -> ProjectOut:
    with session_scope() as s:
        p = s.get(Project, project_id)
    if not p:
        raise HTTPException(status_code=404, detail="Project not found")
    return ProjectOut(
        id=p.id,
        title=p.title,
        production_type=p.production_type,
        logline=p.logline,
        created_at=p.created_at,
    )


class EpisodeCreate(BaseModel):
    title: str = Field(min_length=1, max_length=500)
    logline: str = ""
    target_runtime_s: int = 600


class EpisodeOut(BaseModel):
    id: str
    project_id: str
    title: str
    logline: str
    target_runtime_s: int
    created_at: datetime


@router.get("/{project_id}/episodes")
def list_episodes(project_id: str) -> list[EpisodeOut]:
    with session_scope() as s:
        if not s.get(Project, project_id):
            raise HTTPException(status_code=404, detail="Project not found")
        q = select(Episode).where(Episode.project_id == project_id).order_by(Episode.created_at.desc())  # type: ignore[call-arg]
        rows = s.exec(q).all()  # type: ignore[call-arg]
    return [
        EpisodeOut(
            id=e.id,
            project_id=e.project_id,
            title=e.title,
            logline=e.logline,
            target_runtime_s=e.target_runtime_s,
            created_at=e.created_at,
        )
        for e in rows
    ]


@router.post("/{project_id}/episodes", status_code=201)
def create_episode(project_id: str, body: EpisodeCreate) -> EpisodeOut:
    with session_scope() as s:
        if not s.get(Project, project_id):
            raise HTTPException(status_code=404, detail="Project not found")
        e = Episode(
            id=str(uuid.uuid4()),
            project_id=project_id,
            title=body.title,
            logline=body.logline,
            target_runtime_s=body.target_runtime_s,
            research_dossier_json=None,
            created_at=_utcnow(),
            updated_at=_utcnow(),
        )
        s.add(e)
    return EpisodeOut(
        id=e.id,
        project_id=e.project_id,
        title=e.title,
        logline=e.logline,
        target_runtime_s=e.target_runtime_s,
        created_at=e.created_at,
    )
