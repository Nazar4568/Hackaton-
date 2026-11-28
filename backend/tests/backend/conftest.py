"""Tests need a running Postgres (docker compose up -d db). They are skipped without it."""
import pytest
from sqlalchemy import text

from app.db.session import engine


@pytest.fixture(scope="session", autouse=True)
def database():
    try:
        with engine.connect() as conn:
            conn.execute(text("select 1"))
    except Exception:
        pytest.skip("no database")
    from app.db.init import init_db
    init_db()
    yield


@pytest.fixture(autouse=True)
def clean_tables():
    with engine.begin() as conn:
        conn.execute(text("delete from notifications; delete from room_checks; delete from baselines; delete from bookings"))
    yield
