# Brokkr

Make pictures and videos on your own graphics card, with open models. Nothing you make
leaves your PC, and nothing between you and the model decides what you're
allowed to draw.

Brokkr is a Windows desktop app (Qt 6) around
[stable-diffusion.cpp](https://github.com/leejet/stable-diffusion.cpp), a
C/C++ engine for modern image and video models.

## What it does

- **Create:** describe a picture and generate it. Pick the size from common
  shapes, set steps, guidance and seed, make several at once, and watch it
  form while it works.
- **Edit:** models that edit (FLUX.3/FLUX.2 Klein, Qwen-Image Edit, Qwen-Image
  2.1) take reference pictures: describe the change.
- **Video:** describe a clip, or give it a starting picture (Wan 2.2, LTX-2.3).
  LTX-2.3 makes the soundtrack too. It plays on the Create page; "Open" plays
  it with sound in your video player. Videos are saved as MP4.
- **LoRAs:** small add-ons that teach a model a style, a character or a
  subject. Put `.safetensors` files in the `loras` folder inside the models
  folder (an existing ComfyUI folder works as is), then add them on the
  Create page with a strength each. Brokkr shows the words a LoRA answers to
  and warns when it says it was made for another model.
- **Upscale:** make a picture 2 or 4 times bigger and sharper with Real-ESRGAN,
  from the Create page or the Gallery. The bigger copy keeps the picture's
  prompt and settings.
- **Gallery:** everything you've made. Each PNG remembers its prompt, model and
  seed, so "Use these settings" brings any picture back to the Create page.
- **Models:** a catalog with what each model is good at, its size, the graphics
  memory it needs and its licence. Downloads resume after an interruption and
  are checked against their SHA-256. Files two models share download once.
- **Themes:** the look is a set of colour, size and font tokens; switching
  theme restyles everything (Settings).
- **The GPU comes back:** after a few idle minutes (your choice) Brokkr lets go
  of the graphics card's memory, so games and other apps get it back.

## Models in the catalog

| Model | Good at | Licence |
| --- | --- | --- |
| Z-Image Turbo | fast, photographic, 8 steps | Apache 2.0 |
| FLUX.3 Image Klein | detail, prompt following, edits | Black Forest Labs licence (personal use; check before commercial use) |
| FLUX.2 Klein 4B | very fast, edits | Apache 2.0 |
| Qwen-Image 2512 | complex scenes, lettering | Apache 2.0 |
| Qwen-Image Edit 2509 | editing from a sentence | Apache 2.0 |
| Qwen-Image 2.1 | top quality, text and edits | Qwen Research Licence (non-commercial) |
| Wan 2.2 TI2V 5B | video from a prompt or a picture, 720p | Apache 2.0 |
| Wan 2.2 A14B | better motion and detail, from a prompt; slower | Apache 2.0 |
| Wan 2.2 A14B (from a picture) | bringing a picture to life | Apache 2.0 |
| LTX-2.3 Distilled | video with sound, from a prompt or a picture | LTX-2 Community License (free under $10M a year) and the Gemma terms |
| Real-ESRGAN (photos) | upscaling photographs and most pictures | BSD 3-Clause |
| Real-ESRGAN (drawings) | upscaling drawings, anime, flat colour | BSD 3-Clause |

Each model's licence is its own: Brokkr shows it on the Models page and
doesn't change it.

## Requirements

- Windows 10 or 11, 64-bit.
- An NVIDIA RTX 20 series or newer graphics card, driver 570 or newer.
  8 GB of graphics memory runs the small models; the large ones want 16-24 GB.
- Disk space for models: 10 to 25 GB each.

## Download

The [releases page](https://github.com/Deverydoo/Brokkr/releases) has a zip:
unpack it anywhere and run `Brokkr.exe`. Nothing to install; models download
from the Models page on first use.

## Building

Visual Studio 2022, Qt 6.8 or newer (MSVC 2022 64-bit), CMake 3.24+, CUDA Toolkit 13.

```powershell
git clone --recurse-submodules https://github.com/Deverydoo/Brokkr.git
cd Brokkr
cmake -B build -G "Visual Studio 17 2022" -A x64 -T cuda=13.2 -DCMAKE_PREFIX_PATH=C:/Qt/6.12.0/msvc2022_64
cmake --build build --config Release
build\bin\Release\Brokkr.exe
```

The first build compiles the CUDA kernels for six GPU generations and takes a
while. `-DCMAKE_CUDA_ARCHITECTURES=89-real` builds for one card only (89 is the
RTX 40 series).

## How it's put together

- `app/`: the window (QML) and its logic. The theme lives in `app/qml/theme/`;
  nothing outside it names a colour. The catalog is `app/catalog/models.json`.
- `engine/`: `BrokkrWorker.exe`, the only program that touches the GPU. The app
  starts it and talks to it over a line-based JSON protocol
  (`engine/PROTOCOL.md`), so a crash or a stuck GPU never takes the app down.
- `third_party/stable-diffusion.cpp`: the engine, as a submodule pinned to one
  commit.

## Licence

Apache License 2.0; see `LICENSE` and `NOTICE`. Third-party components and their
licences are listed in `THIRD_PARTY_NOTICES.md`.
