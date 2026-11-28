"""Settings from environment variables and the root .env file."""
from functools import lru_cache
from pathlib import Path

from pydantic_settings import BaseSettings, SettingsConfigDict

REPO_ROOT = Path(__file__).resolve().parents[2]


class Settings(BaseSettings):
    model_config = SettingsConfigDict(env_file=REPO_ROOT / ".env", extra="ignore")

    mqtt_host: str = "mqtt.flespi.io"
    mqtt_port: int = 1883
    mqtt_username: str = ""
    mqtt_password: str = ""
    mqtt_client_id: str = "backend"
    topic_prefix: str = "aau-hack-ping_india"
    mqtt_enabled: bool = True

    database_url: str = "postgresql+psycopg://campus:campus@localhost:5432/campus"
    rooms_file: Path = REPO_ROOT / "shared" / "rooms.json"

    vision_enabled: bool = True
    vision_torch_threads: int = 0

    # A device counts as offline if nothing arrived for this many seconds.
    online_timeout_s: int = 30
    # A bookable room counts as empty after this many seconds with people == 0.
    empty_after_s: int = 60
    # A booking is released as a no-show if nobody came within this many minutes.
    no_show_after_min: int = 15
    # Extra time the device may need to answer run_check before we resend it.
    check_timeout_s: int = 30

    # Bookings: slot grid, longest booking, how far ahead, longest calendar range.
    slot_minutes: int = 30
    booking_max_minutes: int = 240
    booking_horizon_days: int = 14
    calendar_max_days: int = 14
    # One extension adds this many minutes to the end of an active booking.
    extend_minutes: int = 30


@lru_cache
def get_settings() -> Settings:
    return Settings()
