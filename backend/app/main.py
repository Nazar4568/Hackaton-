"""Backend entry point: uvicorn app.main:app"""
import logging
import threading
from contextlib import asynccontextmanager

from fastapi import FastAPI, HTTPException
from fastapi.exceptions import RequestValidationError
from fastapi.middleware.cors import CORSMiddleware
from fastapi.responses import JSONResponse

from app.api import assistant, bookings, demo, notifications, rooms, users
from app.assistant.service import warm_up
from app.config import get_settings
from app.db.init import init_db
from app.domain import checks, lifecycle
from app.domain.errors import ApiError
from app.mqtt import client as mqtt_client

logging.basicConfig(level=logging.INFO, format="%(asctime)s %(levelname)s %(name)s: %(message)s")


@asynccontextmanager
async def lifespan(app: FastAPI):
    init_db()
    checks.start_worker()
    if get_settings().mqtt_enabled:
        mqtt_client.start()
    lifecycle.start()
    threading.Thread(target=warm_up, name="assistant-warm-up", daemon=True).start()
    yield
    lifecycle.stop()
    mqtt_client.stop()
    checks.stop_worker()


app = FastAPI(title="Smart Campus Room Assistant", version="0.1.0", lifespan=lifespan)
app.add_middleware(CORSMiddleware, allow_origins=["*"], allow_methods=["*"], allow_headers=["*"])


@app.exception_handler(HTTPException)
def http_error(request, exc: HTTPException) -> JSONResponse:
    """Error format from context/API.md: {"error": {"code", "message"}}."""
    detail = exc.detail if isinstance(exc.detail, dict) else {"code": "error", "message": str(exc.detail)}
    return JSONResponse(status_code=exc.status_code, content={"error": detail})


@app.exception_handler(RequestValidationError)
def bad_request(request, exc: RequestValidationError) -> JSONResponse:
    """Missing or malformed fields in the body, path or query."""
    parts = []
    for e in exc.errors():
        where = ".".join(str(x) for x in e.get("loc", []) if x != "body")
        parts.append(f"{where}: {e.get('msg')}" if where else str(e.get("msg")))
    return JSONResponse(status_code=400, content={"error": {"code": "bad_request", "message": "; ".join(parts)}})


@app.exception_handler(ApiError)
def api_error(request, exc: ApiError) -> JSONResponse:
    return JSONResponse(status_code=exc.status, content={"error": {"code": exc.code, "message": exc.message}})


app.include_router(users.router)
app.include_router(rooms.router)
app.include_router(bookings.router)
app.include_router(notifications.router)
app.include_router(demo.router)
app.include_router(assistant.router)
