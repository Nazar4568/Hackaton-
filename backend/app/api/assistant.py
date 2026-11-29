"""Room finder (context/API.md, section 9). Plain def: the model call blocks one pool thread."""
from fastapi import APIRouter, Depends
from pydantic import BaseModel, Field
from sqlalchemy.orm import Session

from app.assistant.service import ask
from app.db.session import get_db

router = APIRouter(prefix="/api/assistant", tags=["assistant"])


class AssistantIn(BaseModel):
    query: str = Field(min_length=1, max_length=500)


@router.post("")
def assistant(body: AssistantIn, db: Session = Depends(get_db)) -> dict:
    return ask(db, body.query.strip())
