#include "core/synth.hpp"

#include "raylib.h"

#include <algorithm>
#include <cstdint>

static syn::SynthCore g_synth;

static constexpr unsigned MAX_FRAMES = 4096;
static float g_scratch[MAX_FRAMES * 2];

static void audio_callback(void *buffer, unsigned int frames) {
  auto *out = static_cast<int16_t *>(buffer);

  while (frames > 0) {
    const unsigned chunk = std::min(frames, MAX_FRAMES);

    g_synth.process(g_scratch, static_cast<int>(chunk));

    for (unsigned i = 0; i < chunk * 2; ++i) {
      const float s = std::clamp(g_scratch[i], -1.0f, 1.0f);
      out[i] = static_cast<int16_t>(s * 32767.0f);
    }

    out += chunk * 2;
    frames -= chunk;
  }
}

int main() {
  InitWindow(480, 270, "synth");
  SetTargetFPS(60);

  InitAudioDevice();
  AudioStream stream = LoadAudioStream(44100, 16, 2);
  SetAudioStreamCallback(stream, audio_callback);
  PlayAudioStream(stream);

  while (!WindowShouldClose()) {
    g_synth.set_gate(IsKeyDown(KEY_SPACE));

    BeginDrawing();
    ClearBackground(BLACK);
    DrawText("HOLD SPACE", 20, 20, 20, RAYWHITE);
    DrawText(IsKeyDown(KEY_SPACE) ? "[ on ]" : "[ off ]", 20, 60, 20,
             IsKeyDown(KEY_SPACE) ? GREEN : DARKGRAY);
    EndDrawing();
  }

  UnloadAudioStream(stream);
  CloseAudioDevice();
  CloseWindow();
  return 0;
}