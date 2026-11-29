"""Settings from environment variables and the root .env file."""
from functools import lru_cache
from pathlib import Path

from pydantic import model_validator
from pydantic_settings import BaseSettings, SettingsConfigDict

REPO_ROOT = Path(__file__).resolve().parents[2]

# DEMO_MODE=true replaces these timers with short ones, so the whole booking story fits into a
# few minutes on stage. A timer set explicitly in the environment always wins.
DEMO_TIMERS = {
    "empty_after_s": 10,
    "away_after_s": 60,
    "no_show_after_s": 120,
    "extend_offer_before_s": 60,
    "overstay_grace_s": 20,
}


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

    demo_mode: bool = False

    # A device counts as offline if nothing arrived for this many seconds.
    online_timeout_s: int = 30
    # How often the booking lifecycle loop runs.
    lifecycle_tick_s: float = 5
    # The room check starts after the room had people == 0 for this long.
    empty_after_s: int = 60
    # Empty room for this long during a checked-in booking means left_early. Shorter is a short break.
    away_after_s: int = 600
    # A booking without check-in this long after its start is released as a no-show.
    no_show_after_s: int = 900
    # People still inside this long after the end make the outcome overstay.
    overstay_grace_s: int = 120
    # Time the device has to answer run_check before we send it again.
    check_timeout_s: int = 30
    # run_check is sent at most this many times in total, then the check is an error.
    check_max_attempts: int = 3
    # The extension is offered this long before the end of an active booking.
    extend_offer_before_s: int = 300
    # Times on the device screen are shown in this zone.
    display_tz: str = "Europe/Vienna"

    # Room finder assistant: any OpenAI-compatible chat API (Groq by default, or Ollama at http://ollama:11434/v1).
    assistant_enabled: bool = True
    llm_base_url: str = "https://api.groq.com/openai/v1"
    llm_model: str = "openai/gpt-oss-120b"
    llm_api_key: str = ""
    assistant_timeout_s: float = 15
    # Relative noise in dB from the device, turned into a word for the assistant.
    noise_quiet_below: float = 40
    noise_loud_from: float = 55

    # Reliability score: start value, upper limit and the change per booking outcome.
    score_start: int = 100
    score_max: int = 100
    score_on_time: int = 2
    score_left_early: int = -5
    score_overstay: int = -5
    score_no_show: int = -15

    # Bookings: slot grid, longest booking, how far ahead, longest calendar range.
    slot_minutes: int = 30
    booking_max_minutes: int = 240
    booking_horizon_days: int = 14
    calendar_max_days: int = 14
    # One extension adds this many minutes to the end of an active booking.
    extend_minutes: int = 30
    # My current bookings also list bookings that ended this recently, so the app can show the check result.
    bookings_recent_s: int = 600

    @model_validator(mode="after")
    def _demo_timers(self) -> "Settings":
        if self.demo_mode:
            for name, value in DEMO_TIMERS.items():
                if name not in self.model_fields_set:
                    setattr(self, name, value)
        return self


@lru_cache
def get_settings() -> Settings:
    return Settings()
