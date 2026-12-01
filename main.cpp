#include "raylib.h"

#include <cmath>
#include <iostream>

constexpr int SAMPLE_RATE = 44100;
constexpr int SAMPLE_SIZE = 32;
constexpr int CHANNELS = 1; // mono audio
constexpr int BUFFER_SIZE = 1028;
constexpr float PI_F = 3.14159265f;

int main() {
  InitWindow(480, 270, "SYNTH");
  SetTargetFPS(60);

  InitAudioDevice();
  SetAudioStreamBufferSizeDefault(BUFFER_SIZE);

  AudioStream stream = LoadAudioStream(SAMPLE_RATE, SAMPLE_SIZE, CHANNELS);
  PlayAudioStream(stream);

  float buffer[1028];
  unsigned int synth_frame_count = 0;

  while (!WindowShouldClose()) {
    BeginDrawing();
    ClearBackground(BLACK);

    if (IsAudioStreamProcessed(stream)) {
      for (int i = 0; i < BUFFER_SIZE; ++i) {
        float time = (float)synth_frame_count / SAMPLE_RATE;
        int semitone = (int)time;
        float freq =
            440.0f *
            exp2(semitone / 12.0f); // semitone =  440 × 2^(semitones / 12)
        buffer[i] = (sinf(2 * PI_F * time * freq));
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