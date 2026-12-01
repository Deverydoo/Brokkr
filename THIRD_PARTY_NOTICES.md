# Third-party notices

Brokkr includes or uses the following. Their licence texts are in each
project's source (linked) and, in a release, in the `licenses` folder.

## Linked into BrokkrWorker.exe

| Component | Version | Licence | Source |
| --- | --- | --- | --- |
| stable-diffusion.cpp | master-1163 (commit 0915ceb) | MIT, Copyright (c) 2023 leejet | https://github.com/leejet/stable-diffusion.cpp |
| ggml (as patched by stable-diffusion.cpp) | in the commit above | MIT, Copyright (c) 2023-2026 The ggml authors | https://github.com/ggml-org/ggml |
| libwebp | in the commit above | BSD 3-Clause, Copyright (c) 2010 Google Inc. | https://chromium.googlesource.com/webm/libwebp |
| nlohmann/json | bundled | MIT, Copyright (c) 2013-2022 Niels Lohmann | https://github.com/nlohmann/json |
| miniz | bundled | MIT, Copyright 2013-2014 RAD Game Tools and Valve Software | https://github.com/richgel999/miniz |
| kuba--/zip | bundled | Unlicense | https://github.com/kuba--/zip |
| stb_image, stb_image_write, stb_image_resize | bundled | MIT or public domain, Sean Barrett | https://github.com/nothings/stb |
| darts-clone | bundled | BSD 2-Clause, Copyright (c) 2008-2014 Susumu Yata | https://github.com/s-yata/darts-clone |
| Oniguruma | bundled | BSD 2-Clause, Copyright (c) 2002-2021 K.Kosako | https://github.com/kkos/oniguruma |
| utf8proc | bundled | MIT | https://github.com/JuliaStrings/utf8proc |
| CUTLASS (headers, CUDA kernels) | bundled | BSD 3-Clause, Copyright (c) NVIDIA Corporation | https://github.com/NVIDIA/cutlass |
| NVIDIA CUDA Runtime (static) | 13.2 | NVIDIA CUDA Toolkit EULA (redistributable) | https://docs.nvidia.com/cuda/eula/ |

## Shipped beside the programs

| Component | Version | Licence | Source |
| --- | --- | --- | --- |
| cuBLAS (`cublas64_13.dll`, `cublasLt64_13.dll`) | CUDA 13.2 | NVIDIA CUDA Toolkit EULA (redistributable) | https://developer.nvidia.com/cuda-toolkit |
| Qt 6 (Core, Gui, Network, Qml, Quick, Quick Controls, Quick Dialogs) | 6.12 | LGPL 3.0, linked as DLLs you can replace | https://download.qt.io/official_releases/qt/ |

## Models

Models are downloaded by the user from their makers' pages (Hugging Face) and
are not part of Brokkr. Their licences are listed in the catalog
(`app/catalog/models.json`) and on the Models page.
