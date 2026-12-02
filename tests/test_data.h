// Test data, kept out of test_core.cpp: moc's parser trips over these raw strings.
#pragma once

inline constexpr const char kBadCatalog[] = R"({"files":{"x":{"folder":"vae","name":"..\\..\\evil.dll","url":"https://e/x","size":1}},
                                   "models":[{"id":"m","components":{"vae_path":"x"}}]})";

inline constexpr const char kSmallCatalog[] = R"({"files":{
              "d":{"folder":"diffusion_models","name":"d.gguf","url":"https://e/d","size":3},
              "v":{"folder":"vae","name":"v.safetensors","url":"https://e/v","size":2}},
            "models":[{"id":"m","name":"M","components":{"diffusion_model_path":"d","vae_path":"v"},
                       "options":{"diffusion_flash_attn":true},"defaults":{"sample.steps":4}}]})";

// An image model and an upscaler, both small enough to "install" in a test.
inline constexpr const char kCatalogWithUpscaler[] = R"({"files":{
              "d":{"folder":"diffusion_models","name":"d.gguf","url":"https://e/d","size":3},
              "u":{"folder":"upscale_models","name":"u.pth","url":"https://e/u","size":2}},
            "models":[{"id":"m","name":"M","components":{"diffusion_model_path":"d"},"defaults":{"sample.steps":4}},
                      {"id":"up","name":"Up","kind":"upscaler","abilities":["upscale"],"components":{"model_path":"u"}}]})";

inline constexpr const char kEditModel[] = R"({"id":"m","name":"M","abilities":["text","edit"],
            "defaults":{"sample.steps":8,"sample.guidance.txt_cfg":1.0,"sample.method":"euler","width":1024,"height":1024},
            "ui":{"negativePrompt":false,"guidance":false,"maxRefs":2}})";

inline constexpr const char kImg2ImgModel[] = R"({"id":"q","name":"Q","abilities":["text","img2img"],
            "defaults":{"sample.steps":30,"sample.guidance.txt_cfg":2.5},"ui":{"negativePrompt":true,"guidance":true,"maxRefs":0}})";

inline constexpr const char kPictureMeta[] = R"({"model":"z-image-turbo","prompt":"knife","seed":123,"width":8,"height":8})";
inline constexpr const char kVideoModel[] = R"({"id":"w","name":"W","kind":"video","abilities":["video","video-start"],
    "defaults":{"sample.steps":30,"sample.guidance.txt_cfg":5.0,"width":1280,"height":704,"video_frames":49,"fps":24},
    "ui":{"negativePrompt":true,"guidance":true,"maxRefs":0,"frameStep":4,"maxSeconds":5}})";
