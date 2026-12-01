#include "raylib.h"

#include <cmath>
#include <iostream>

constexpr int SAMPLE_RATE = 44100;
constexpr int SAMPLE_SIZE = 32;
constexpr int CHANNELS = 1; // mono audio
constexpr int BUFFER_SIZE = 2048;
constexpr float PI_F = 3.14159265f;
unsigned int synth_frame_count = 0;

int main() {
  InitWindow(480, 270, "SYNTH");
  SetTargetFPS(60);

  InitAudioDevice();
  SetAudioStreamBufferSizeDefault(BUFFER_SIZE);

  AudioStream stream = LoadAudioStream(SAMPLE_RATE, SAMPLE_SIZE, CHANNELS);
  PlayAudioStream(stream);

  float buffer[2048];

  while (!WindowShouldClose()) {
    BeginDrawing();
    ClearBackground(BLACK);

    if (IsAudioStreamProcessed(stream)) {
      for (int i = 0; i < BUFFER_SIZE; ++i) {
        float time = (float)synth_frame_count / SAMPLE_RATE;
        buffer[i] = (float)(sinf(2 * PI_F * time * 440.0f));
        synth_frame_count++;
      }
      UpdateAudioStream(stream, buffer, BUFFER_SIZE);
    }

    EndDrawing();
  }

  UnloadAudioStream(stream);
  CloseAudioDevice();
  CloseWindow();

  return 0;
}