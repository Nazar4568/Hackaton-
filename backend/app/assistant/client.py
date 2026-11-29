"""One client for any OpenAI-compatible chat API (Groq, Ollama /v1, ...). Standard library only.

The API key is sent only in the Authorization header and never logged.
"""
import json
import logging
import socket
import urllib.error
import urllib.request

from app.config import get_settings

log = logging.getLogger(__name__)

# Some providers sit behind Cloudflare, which refuses the default Python-urllib agent (403, error 1010).
USER_AGENT = "campus-room-assistant/1.0"


class AssistantUnavailable(Exception):
    """The provider can not be reached, refuses the call, is rate limited or too slow."""


def _post(body: dict) -> dict:
    s = get_settings()
    headers = {"Content-Type": "application/json", "User-Agent": USER_AGENT}
    if s.llm_api_key:
        headers["Authorization"] = f"Bearer {s.llm_api_key}"
    req = urllib.request.Request(f"{s.llm_base_url.rstrip('/')}/chat/completions", data=json.dumps(body).encode(),
                                 headers=headers, method="POST")
    with urllib.request.urlopen(req, timeout=s.assistant_timeout_s) as res:
        return json.loads(res.read())


def chat(system: str, user: str) -> str:
    """One chat call. Asks for a JSON object; if the provider does not support that, asks again without it."""
    s = get_settings()
    body = {
        "model": s.llm_model,
        "messages": [{"role": "system", "content": system}, {"role": "user", "content": user}],
        "temperature": 0,
        # Reasoning models (gpt-oss) count their thinking here too, so leave room for it.
        "max_tokens": 1500,
        "response_format": {"type": "json_object"},
    }
    try:
        try:
            data = _post(body)
        except urllib.error.HTTPError as e:
            detail = e.read()[:300].decode(errors="replace")
            if e.code == 400 and "response_format" in detail:
                log.info("provider has no JSON mode, asking without it")
                body.pop("response_format")
                data = _post(body)
            else:
                raise
    except urllib.error.HTTPError as e:
        # 401 wrong key, 404 unknown model, 429 rate limit, 5xx provider trouble.
        log.warning("LLM provider answered HTTP %s", e.code)
        raise AssistantUnavailable(f"HTTP {e.code}") from None
    except (TimeoutError, socket.timeout):
        log.warning("LLM provider did not answer within %s s", s.assistant_timeout_s)
        raise AssistantUnavailable("timeout") from None
    except urllib.error.URLError as e:
        log.warning("LLM provider not reachable: %s", type(e.reason).__name__)
        raise AssistantUnavailable("unreachable") from None
    except (ConnectionError, OSError, ValueError) as e:
        log.warning("LLM call failed: %s", type(e).__name__)
        raise AssistantUnavailable(type(e).__name__) from None
    choices = data.get("choices") or [{}]
    return (choices[0].get("message") or {}).get("content") or ""
