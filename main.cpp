#include "raylib.h"

#include <cmath>
#include <string>

constexpr int SAMPLE_RATE = 44100;
constexpr int SAMPLE_SIZE = 32;
constexpr int CHANNELS = 1; // mono audio
constexpr int BUFFER_SIZE = 1024;
constexpr float PI_F = 3.14159265f;

struct KeyNote {
  int key;
  int semitone;
};

constexpr KeyNote KEYS[] = {
    {KEY_Z, 0},  {KEY_S, 1},  {KEY_X, 2},      {KEY_D, 3}, {KEY_C, 4},
    {KEY_V, 5},  {KEY_G, 6},  {KEY_B, 7},      {KEY_H, 8}, {KEY_N, 9},
    {KEY_J, 10}, {KEY_M, 11}, {KEY_COMMA, 12},
};
constexpr int NUM_KEYS = sizeof(KEYS) / sizeof(KEYS[0]);

float poly_blep(float t, float dt) {
  if (t < dt) {
    const float x = t / dt;
    return x + x - x * x - 1.0f;
  }
  if (t > 1.0f - dt) {
    const float x = (t - 1.0f) / dt;
    return x * x + x + x + 1.0f;
  }
  return 0.0f;
}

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
  int wave = 0;
  float pulse_width = 0.5f;
  int curr_key = 0;
  float freq = 261.63f; // C4 note
  int octave = 0;
  bool blep = true;

  while (!WindowShouldClose()) {

    if (IsKeyPressed(KEY_ONE))
      wave = 0; // sine
    if (IsKeyPressed(KEY_TWO))
      wave = 1; // saw
    if (IsKeyPressed(KEY_THREE))
      wave = 2;

    // pwm stuff
    if (IsKeyDown(KEY_LEFT))
      pulse_width -= 0.3f * GetFrameTime();
    if (IsKeyDown(KEY_RIGHT))
      pulse_width += 0.3f * GetFrameTime();
    if (pulse_width < 0.05f)
      pulse_width = 0.05f;
    if (pulse_width > 0.95f)
      pulse_width = 0.95f;

    if (IsKeyPressed(KEY_UP) && octave < 4)
      ++octave;
    if (IsKeyPressed(KEY_DOWN) && octave > -2)
      --octave;

    if (IsKeyPressed(KEY_P))
      blep = !blep;

    for (int k = 0; k < NUM_KEYS; ++k) {
      if (IsKeyPressed(KEYS[k].key)) {
        curr_key = KEYS[k].key;
        freq = 261.63f * exp2f((KEYS[k].semitone + 12 * octave) / 12.0f);
      }
    }
    const bool gate = (curr_key != 0) && IsKeyDown(curr_key);

    if (IsAudioStreamProcessed(stream)) {

      for (int i = 0; i < BUFFER_SIZE; ++i) {
        const float target = gate ? 0.15f : 0.0f;
        const float k = gate ? 0.01f : 0.002f;
        amp += (target - amp) * k;

        const float dt = freq / SAMPLE_RATE;
        const float t = phase / (2 * PI_F);

        const float sine = sinf(phase);

        float saw = 2.0f * t - 1.0f;
        if (blep)
          saw -= poly_blep(t, dt);

        float square = (t < pulse_width) ? 1.0f : -1.0f;
        if (blep) {
          square += poly_blep(t, dt); // rising edge at t=0
          float t2 = t - pulse_width; // falling edge at t=pulse_width
          if (t2 < 0.0f)
            t2 += 1.0f;
          square -= poly_blep(t2, dt);
        }

        switch (wave) {
        case 0:
          buffer[i] = amp * sine;
          break;
        case 1:
          buffer[i] = amp * saw;
          break;
        case 2:
          buffer[i] = amp * square;
          break;
        }

        // buffer[i] = amp * sine;
        phase += 2 * PI_F * freq / SAMPLE_RATE;
        if (phase >= 2 * PI_F) {
          phase -= 2 * PI_F;
        }
      }
      UpdateAudioStream(stream, buffer, BUFFER_SIZE);
    }

    BeginDrawing();
    ClearBackground(BLACK);

    std::string text{""};
    if (wave == 0)
      text = "1: Sine";
    if (wave == 1)
      text = "2: Saw";
    if (wave == 2) {
      DrawText("3: Square", 20, 20, 20, RAYWHITE);
      text = TextFormat("PW: %.0f%% (LEFT/RIGHT)", pulse_width * 100);
      DrawText(text.c_str(), 20, 45, 20, RAYWHITE);
    } else {
      DrawText(text.c_str(), 20, 20, 20, RAYWHITE);
    }

    DrawText(TextFormat("OCT: %+d (UP/DOWN)", octave), 20, 70, 20, GRAY);
    DrawText(blep ? "BLEP: ON" : "BLEP: OFF", 20, 95, 20, GRAY);
    EndDrawing();
  }

  UnloadAudioStream(stream);
  CloseAudioDevice();
  CloseWindow();

  return 0;
}