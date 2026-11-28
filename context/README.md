# context/ (temporary)

Shared working folder for the whole team and for every coding agent we use. Read it before you start a task. It holds the latest state of our decisions, which can be ahead of `docs/`.

| File | What it is |
|---|---|
| [CONCEPT.md](CONCEPT.md) | Problem, idea, room types, user flows, architecture |
| [FLOW.md](FLOW.md) | Who does what, phases, dependencies |
| [CONTRACT.md](CONTRACT.md) | Device ↔ backend over MQTT (flespi), tested |
| [API.md](API.md) | Backend ↔ web app and chat assistant (REST) |
| [MESS_CHECK.md](MESS_CHECK.md) | Room check: forgotten items and mess against a clean baseline |
| [MODELS.md](MODELS.md) | All models and methods, device and backend |
| [FIRMWARE.md](FIRMWARE.md) | Current state of the ESP32-S3-EYE firmware (camera, people detection, audio) |
| [VISION_REVIEW.md](VISION_REVIEW.md) | Review of the vision module with open fixes |

## Rules for people and agents

- Contracts (CONTRACT.md, API.md) change only after the team agreed in the chat. Then update the file in the same commit as the code.
- Other files here can be edited directly. Keep the style: plain English, short sentences, tables where they help.
- If you find a contradiction between code and these files, say so in your answer or PR instead of silently picking one.
- Proposals are welcome. Add them at the end of the relevant file under `## Proposals`, with your reasoning.
- Never put secrets here (tokens, passwords, `.bin` files built with a real token).

At feature freeze the final versions move to `docs/` and this folder is removed.
