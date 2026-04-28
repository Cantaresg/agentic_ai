"""
Pydantic domain models (API + Gem I/O). Aligned with `.cursor/plans/documentary_studio_app_2f165bbe.plan.md`.
Phase 1: full ResearchDossier shape; JSON persistence in Episode rows.
"""

from __future__ import annotations

from datetime import datetime
from typing import Any, Literal

from pydantic import BaseModel, Field

ProductionType = Literal["documentary", "narrative_film", "music_video", "tutorial"]
ReferenceSource = Literal["upload", "url", "in_repo_docs"]
ReferenceFormat = Literal["markdown", "pdf", "txt", "html", "image"]
VerificationStatus = Literal[
    "unverified",
    "verified",
    "rejected",
    "needs_more_research",
    "user_edited",
]
Severity = Literal["block", "warn", "fyi"]
Assessment = Literal["approve", "revise", "reject"]
ResearchJobStatus = Literal[
    "queued",
    "running",
    "blocked_external",
    "ready_for_review",
    "approved",
    "superseded",
    "failed_terminal",
]


class ReferenceDoc(BaseModel):
    id: str
    name: str
    source: ReferenceSource
    path_or_url: str
    format: ReferenceFormat
    summary: str | None = None


class ProjectBrief(BaseModel):
    project_id: str
    type: ProductionType
    title: str
    logline: str
    design_pillars: list[str] = Field(default_factory=list)
    narrative_objectives: list[str] = Field(default_factory=list)
    target_runtime_s: int = 600
    historical_period: str | None = None
    references: list[ReferenceDoc] = Field(default_factory=list)
    custom_system_prompts: dict[str, str] | None = None


class Citation(BaseModel):
    citation_id: str
    type: Literal[
        "primary_source", "academic_paper", "popular_book", "encyclopedia", "user_provided", "web"
    ]
    title: str
    author: str | None = None
    year: int | None = None
    url: str | None = None
    reliability: Literal["high", "medium", "low", "user_assertion"] = "medium"
    relevant_quote: str | None = None


class HistoricalEvent(BaseModel):
    event_id: str
    date: str
    title: str
    description: str
    location: str | None = None
    primary_actors: list[str] = Field(default_factory=list)
    significance: str
    citation_ids: list[str] = Field(default_factory=list)
    verification_status: VerificationStatus = "unverified"
    user_notes: str | None = None


class CharacterProfile(BaseModel):
    figure_id: str
    name: str
    birth_year: int | None = None
    death_year: int | None = None
    role: str
    biography_summary: str
    key_works: list[str] = Field(default_factory=list)
    relationships: list[str] = Field(default_factory=list)
    period_appearance: str
    citation_ids: list[str] = Field(default_factory=list)
    verification_status: VerificationStatus = "unverified"
    user_notes: str | None = None


class EraContext(BaseModel):
    period_label: str
    geographic_focus: list[str] = Field(default_factory=list)
    technology_available: list[str] = Field(default_factory=list)
    social_context: str
    political_context: str
    religious_context: str
    everyday_life: str
    key_unknowns: list[str] = Field(default_factory=list)
    verification_status: VerificationStatus = "unverified"
    user_notes: str | None = None


class UserAssertion(BaseModel):
    assertion_id: str
    claim: str
    domain: Literal["era_context", "timeline", "character", "concept", "reasonable_error", "other"]
    user_provided_citation: Citation | None = None
    notes: str | None = None


class ResearchDossier(BaseModel):
    episode_id: str
    version: int = 1
    discussion_summary: str = ""
    era_context: EraContext
    timeline: list[HistoricalEvent] = Field(default_factory=list)
    characters: list[CharacterProfile] = Field(default_factory=list)
    key_concepts: list[str] = Field(default_factory=list)
    reasonable_errors: list[str] = Field(default_factory=list)
    open_questions: list[str] = Field(default_factory=list)
    citations: list[Citation] = Field(default_factory=list)
    user_assertions: list[UserAssertion] = Field(default_factory=list)
    summary: str = ""
    locked_at: str | None = None
    user_signoff: bool = False
    # Extra state for curation (optional until first lock)
    meta: dict[str, Any] = Field(default_factory=dict)


class ResearchJob(BaseModel):
    id: str
    project_id: str
    episode_id: str
    status: ResearchJobStatus
    attempt_count: int = 0
    dossier_version: int = 1
    parent_job_id: str | None = None
    input_hash: str
    queued_at: str
    run_after: str | None = None
    lease_owner: str = ""
    lease_expires_at: str | None = None
    started_at: str | None = None
    finished_at: str | None = None
    blocked_reason: str | None = None
    last_error: str | None = None
    dossier_json: dict[str, Any] | None = None
