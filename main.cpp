#include "raylib.h"

#include <cmath>
#include <iostream>

constexpr int SAMPLE_RATE = 44100;
constexpr int SAMPLE_SIZE = 32;
constexpr int CHANNELS = 1; // mono audio
constexpr int BUFFER_SIZE = 2048;
constexpr float PI_F = 3.14159265f;

int main() {
  InitWindow(480, 270, "SYNTH");
  SetTargetFPS(60);

  InitAudioDevice();
  SetAudioStreamBufferSizeDefault(BUFFER_SIZE);

  AudioStream stream = LoadAudioStream(SAMPLE_RATE, SAMPLE_SIZE, CHANNELS);
  PlayAudioStream(stream);

  float buffer[BUFFER_SIZE];
  float phase = 0.0f;
  float amp = 0.0f;
  int wave = 1;

  while (!WindowShouldClose()) {

    if (IsKeyPressed(KEY_ONE))
      wave = 0; // sine
    if (IsKeyPressed(KEY_TWO))
      wave = 1; // saw

    if (IsAudioStreamProcessed(stream)) {
      const bool gate = IsKeyDown(KEY_SPACE);
      for (int i = 0; i < BUFFER_SIZE; ++i) {
        const float target = gate ? 0.5f : 0.0f;
        amp += (target - amp) * 0.001f;

        const float sine = sinf(phase);
        const float saw = phase / PI_F - 1.0f;

        switch (wave) {
        case 0:
          buffer[i] = amp * sine;
          break;
        case 1:
          buffer[i] = amp * saw;
          break;
        }

        phase += 2 * PI_F * 440.0f / SAMPLE_RATE;
        if (phase >= 2 * PI_F) {
          phase -= 2 * PI_F;
        }
      }
      UpdateAudioStream(stream, buffer, BUFFER_SIZE);
    }

    BeginDrawing();
    ClearBackground(BLACK);
    DrawText(wave == 0 ? "1: SINE" : "2: SAW", 20, 20, 20, RAYWHITE);
    EndDrawing();
  }

  UnloadAudioStream(stream);
  CloseAudioDevice();
  CloseWindow();

  return 0;
}