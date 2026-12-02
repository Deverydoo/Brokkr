# BrokkrWorker protocol

The app starts `BrokkrWorker.exe` and talks to it over stdin/stdout, one JSON
object per line (UTF-8). The worker keeps its model loaded between requests.
Nothing else is written to stdout; stderr carries only what libraries print
themselves (the app reads both, so neither pipe can fill up and stall it).

## Commands (app to worker)

| `cmd` | Fields | What it does |
| --- | --- | --- |
| `load` | `model`: `{ "key", "options": {...} }` | Sets up the model. `options` are stable-diffusion.cpp context keys (`diffusion_model_path`, `vae_path`, `llm_path`, `flash_attn`, ...; see its `docs/guides/c_api.md`). A load with the same `key` as the loaded model does nothing. |
| `generate` | `id`, `kind` (`image` or `video`), `params`: `{...}`, `inputs`: `{ "init_image": path, "mask_image": path, "ref_images": [paths], "end_image": path }`, `output_dir`, `meta`: `{...}`, `loras`: `[{ "path", "multiplier", "high_noise" }]` | Generates. `params` are stable-diffusion.cpp image or video keys (`prompt`, `width`, `sample.steps`, `video_frames`, `fps`, ...). Pictures: `meta` goes into each PNG as the `brokkr` text chunk. Videos: an MP4 (H.264, AAC when the model makes sound, written with Windows' Media Foundation) and `<name>.brokkr.json` beside it with `meta`, the seed, frames, fps and the program run. Videos take `init_image` (start) and `end_image`. `loras` apply to this request only (`high_noise`: Wan 2.2 A14B's second expert); the infotext names them as `<lora:name:strength>` from `meta.loras`. |
| `upscale` | `id`, `model`: `{ "key", "options": { "model_path", ... } }`, `image`: path, `scale`, `name`, `output_dir` | Upscales one picture. The upscaler stays loaded beside the model; another `key` replaces it. `scale` below the model's own (Real-ESRGAN: 4) upscales fully, then shrinks. The PNG (`<name>-x<scale>.png`) keeps the source's text chunks; `brokkr` gains `upscaled`: `{by, scale, width, height}`. Progress counts tiles. |
| `cancel` | | Stops the current generation as soon as it can. Handled while a generation runs. An upscale can't be interrupted: its result is thrown away. |
| `unload` | | Frees the model and the upscaler (and their VRAM). |
| `quit` | | Ends the worker. |

Numbers: a whole number is tried as an integer first, then as a float, so the
app doesn't need to know each key's type.

## Events (worker to app)

| `type` | Fields |
| --- | --- |
| `ready` | `version`, `sd_version`, `sd_commit`, `system` |
| `loaded` | `key` |
| `progress` | `id`, `stage`, `step`, `steps` |
| `preview` | `id`, `path` (a JPEG, overwritten each time), `step` |
| `image` | `id`, `path` (the PNG written), `index`, `seed` |
| `video` | `id`, `path` (the MP4 written), `seed`, `frames`, `fps`, `sound` |
| `done` | `id`, `cancelled` |
| `error` | `id` (may be empty), `message`. Ends that request (no `done` follows). A failed `load` reports its `id`; the `generate` queued behind it then reports its own error. |
| `notice` | `id`, `message`: a problem that doesn't end the request (an image that couldn't be saved) |
| `unloaded` | after `unload` |
| `log` | `level` (`debug`, `info`, `warn`, `error`), `text` |

Each PNG carries text chunks: `parameters` (the prompt and settings, in the
common "infotext" form other tools read), `brokkr` (the request's `meta`) and
`dgl` (the exact program stable-diffusion.cpp ran).
