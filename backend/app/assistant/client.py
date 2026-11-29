"""Call to the local Ollama server. Standard library only."""
import json
import socket
import urllib.error
import urllib.request

from app.config import get_settings


class AssistantUnavailable(Exception):
    """Ollama can not be reached or does not have the model."""


class AssistantTimeout(Exception):
    """Ollama did not answer in time."""


def chat(system: str, user: str, schema: dict) -> str:
    """One non-streaming chat call with structured output. Returns the message text."""
    s = get_settings()
    body = {
        "model": s.assistant_model,
        "messages": [{"role": "system", "content": system}, {"role": "user", "content": user}],
        "stream": False,
        "format": schema,
        "options": {"temperature": 0},
        # Keep the model in memory between questions, loading it takes several seconds.
        "keep_alive": "30m",
    }
    req = urllib.request.Request(
        f"{s.ollama_url.rstrip('/')}/api/chat",
        data=json.dumps(body).encode(),
        headers={"Content-Type": "application/json"},
        method="POST",
    )
    try:
        with urllib.request.urlopen(req, timeout=s.assistant_timeout_s) as res:
            data = json.loads(res.read())
    except (TimeoutError, socket.timeout) as e:
        raise AssistantTimeout() from e
    except urllib.error.HTTPError as e:
        raise AssistantUnavailable(f"Ollama answered {e.code}") from e
    except urllib.error.URLError as e:
        if isinstance(e.reason, (TimeoutError, socket.timeout)):
            raise AssistantTimeout() from e
        raise AssistantUnavailable(str(e.reason)) from e
    except (ConnectionError, OSError) as e:
        raise AssistantUnavailable(str(e)) from e
    return (data.get("message") or {}).get("content", "")
