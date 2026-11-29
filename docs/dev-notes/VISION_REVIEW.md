# Vision module review (28 Nov)

Review made when the vision module was first merged. All fixes below are done in the code now. Current behaviour: [ROOM_CHECK.md](../ROOM_CHECK.md).

Module `backend/app/vision` as delivered. Checked by reading the code, running the unit tests and running the real models on CPU.

## What works

- Interface as agreed: `load_models`, `analyze_baseline`, `run_check`, all synchronous, no threads, DB or MQTT inside.
- `run_check` runs the models on the after photo only and compares with the stored `BaselineResult`. Baseline boxes are scaled if sizes differ.
- Merge, baseline filter, image difference, `messScore`, item crops and the annotated photo follow the room check spec.
- 9 unit tests pass.
- Real run on CPU (Ultralytics 8.4.220): first `load_models()` 14 s including downloads, `analyze_baseline` 2.7 s, `run_check` 2.4 s. The same photo against itself gives no findings. A changed region shows up in `unexplained`.

## Fixes in the module

1. **Missing dependency.** YOLOE text prompts need `clip @ git+https://github.com/ultralytics/CLIP.git` in `pyproject.toml`. Without it `load_models()` fails with `No module named 'clip'`. Ultralytics tries to install it at run time, which does not work offline or in Docker.
2. **One bottle can be both an item and mess.** COCO `bottle` is mess, YOLOE `water bottle` is an item, and merging works only inside a group. Merge across groups too, with a rule which group wins (proposal: item).
3. **Baseline match should ignore the group.** If the baseline saw a bottle as mess and the after photo sees it as an item, it counts as new. What stood at the same place before is not new, whatever the group.
4. **`os.chdir` in `load_models()`** changes the working directory of the whole process while other backend threads run. Pass absolute weight paths instead.
5. **Untidy threshold.** One cup gives 25 points with a threshold of 20, so the booker gets "you did not tidy up" for a single cup. Proposal: threshold at two mess objects.

## Fixes in the backend (integration)

- `tests/conftest.py` skips every test without a database, including the vision tests. Split backend tests and vision tests into separate folders.
- The backend reads `result.mess_score`, the module has `messScore`. Remove the temporary `app/vision/types.py` and use `app/vision/schemas.py`.
- Add the vision dependencies as an extra (`pip install -e ".[vision]"`) so the backend can run without them with `VISION_ENABLED=false`.
- Docker: plain `pip install` on Linux pulls PyTorch with CUDA (several GB). Use the CPU build.
- Weights take about 400 MB (`mobileclip2_b.ts` alone 242 MB). Download them before the demo. `backend/weights/` is in `.gitignore`.
