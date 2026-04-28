"""SQLite + SQLModel engine and session management."""

from collections.abc import Generator
from contextlib import contextmanager

from sqlalchemy import text
from sqlmodel import Session, SQLModel, create_engine

from docstudio.config import settings

# Sync engine: sufficient for Phase 1 local single-user; swap to async later if needed.
connect_args: dict = {}
if settings.database_url.startswith("sqlite"):
    connect_args = {"check_same_thread": False}

engine = create_engine(
    settings.database_url,
    echo=settings.app_env == "dev",
    connect_args=connect_args,
)


def init_db() -> None:
    import docstudio.models.tables  # noqa: F401  # side effect: register ORM metadata

    SQLModel.metadata.create_all(engine)
    _apply_sqlite_compat_migrations()


def _apply_sqlite_compat_migrations() -> None:
    """Minimal additive migrations for local SQLite in Phase 1.

    We avoid a full Alembic setup for now; this keeps developer instances from breaking
    when we add nullable/additive columns.
    """
    if not settings.database_url.startswith("sqlite"):
        return

    with engine.begin() as conn:
        cols = conn.execute(text("PRAGMA table_info(researchjob)")).fetchall()
        col_names = {c[1] for c in cols} if cols else set()
        if "input_payload" not in col_names and col_names:
            conn.execute(text("ALTER TABLE researchjob ADD COLUMN input_payload JSON"))
            conn.execute(text("UPDATE researchjob SET input_payload = '{}' WHERE input_payload IS NULL"))
        if "lease_owner" not in col_names and col_names:
            conn.execute(text("ALTER TABLE researchjob ADD COLUMN lease_owner VARCHAR DEFAULT ''"))
        if "lease_expires_at" not in col_names and col_names:
            conn.execute(text("ALTER TABLE researchjob ADD COLUMN lease_expires_at DATETIME"))
        if "dossier_version" not in col_names and col_names:
            conn.execute(text("ALTER TABLE researchjob ADD COLUMN dossier_version INTEGER DEFAULT 1"))
            conn.execute(text("UPDATE researchjob SET dossier_version = 1 WHERE dossier_version IS NULL"))
        if "parent_job_id" not in col_names and col_names:
            conn.execute(text("ALTER TABLE researchjob ADD COLUMN parent_job_id VARCHAR"))

        # research_job_event table may not exist on older local DBs.
        event_cols = conn.execute(text("PRAGMA table_info(researchjobevent)")).fetchall()
        event_names = {c[1] for c in event_cols} if event_cols else set()
        if event_names and "payload_json" not in event_names:
            conn.execute(text("ALTER TABLE researchjobevent ADD COLUMN payload_json JSON"))


@contextmanager
def session_scope() -> Generator[Session, None, None]:
    # Single-user app: keep ORM instances readable after commit (avoids DetachedInstanceError in routes).
    s = Session(engine, expire_on_commit=False)
    try:
        yield s
        s.commit()
    except Exception:
        s.rollback()
        raise
    finally:
        s.close()
