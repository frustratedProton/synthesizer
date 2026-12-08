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

enum EnvState { ENV_IDLE, ENV_ATTACK, ENV_DECAY, ENV_SUSTAIN, ENV_RELEASE };

int main() {
  InitWindow(480, 270, "SYNTH");
  SetTargetFPS(60);

  InitAudioDevice();
  SetAudioStreamBufferSizeDefault(BUFFER_SIZE);

  AudioStream stream = LoadAudioStream(SAMPLE_RATE, SAMPLE_SIZE, CHANNELS);
  PlayAudioStream(stream);

  float env_amount = 3000.0f;

  float buffer[BUFFER_SIZE];
  float phase = 0.0f;
  int wave = 0;
  float pulse_width = 0.5f;
  int curr_key = 0;
  float freq = 261.63f; // C4 note
  int octave = 0;
  bool blep = true;

  float env = 0.0f;
  EnvState env_state = ENV_IDLE;
  bool prev_gate = false;

  float attack_k = 0.005f;
  float decay_k = 0.0005f;
  float sustain = 0.6f;
  float release_k = 0.0002f;

  // filter stuff (state + knoobs)
  float ftl_low = 0.0f, flt_band = 0.0f;
  float cutoff_smooth = 100.0f;
  bool filter_on = true;

  // lfo stuff
  float lfo_phase = 0.5f;
  float lfo_rate = 1.5f;
  float lfo_amt = 0.0f;
  int lfo_dest = 0;

  // sub osc + noise stuff
  float sub_phase = 0.0f;
  float sub_lvl = 0.0f;
  float noise_lvl = 0.0f;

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

    if (IsKeyPressed(KEY_F))
      filter_on = !filter_on;

    if (IsKeyPressed(KEY_L)) {
      lfo_dest = (lfo_dest + 1) % 3;
    }
    if (IsKeyDown(KEY_RIGHT_BRACKET)) {
      lfo_amt += 0.5f * GetFrameTime();
    }
    if (IsKeyDown(KEY_LEFT_BRACKET)) {
      lfo_amt -= 0.5f * GetFrameTime();
    }
    if (lfo_amt < 0.0f) {
      lfo_amt = 0.0f;
    }
    if (lfo_amt > 1.0f) {
      lfo_amt = 1.0f;
    }

    if (IsKeyDown(KEY_F1)) {
      sub_lvl -= 0.5f * GetFrameTime();
    }
    if (IsKeyDown(KEY_F2)) {
      sub_lvl += 0.5f * GetFrameTime();
    }
    if (IsKeyDown(KEY_F3)) {
      noise_lvl -= 0.5f * GetFrameTime();
    }
    if (IsKeyDown(KEY_F4)) {
      noise_lvl += 0.5f * GetFrameTime();
    }
    if (sub_lvl < 0.0f)
      sub_lvl = 0.0f;
    if (sub_lvl > 1.0f)
      sub_lvl = 1.0f;

    if (noise_lvl < 0.0f)
      noise_lvl = 0.0f;
    if (noise_lvl > 1.0f)
      noise_lvl = 1.0f;

    const float mx = GetMouseX() / 480.0f;
    const float cutoff_target = 40.0f * exp2(mx * 7.8f);

    const float my = GetMouseY() / 270.0f;
    const float q = 0.05f + 1.55f * my;

    for (int k = 0; k < NUM_KEYS; ++k) {
      if (IsKeyPressed(KEYS[k].key)) {
        curr_key = KEYS[k].key;
        freq = 261.63f * exp2f((KEYS[k].semitone + 12 * octave) / 12.0f);
      }
    }
    const bool gate = (curr_key != 0) && IsKeyDown(curr_key);

    if (gate && !prev_gate)
      env_state = ENV_ATTACK; // off -> on
    if (!gate && prev_gate && env_state != ENV_IDLE)
      env_state = ENV_RELEASE; // on -> off

    prev_gate = gate;

    if (IsAudioStreamProcessed(stream)) {
      for (int i = 0; i < BUFFER_SIZE; ++i) {
        const float lfo = sinf(lfo_phase);
        lfo_phase += 2 * PI_F * lfo_rate / SAMPLE_RATE;
        if (lfo_phase >= 2 * PI_F) {
          lfo_phase -= 2 * PI_F;
        }

        float target = 0.0f, k = 0.0f;

        switch (env_state) {
        case ENV_ATTACK: {
          target = 1.2f;
          k = attack_k;
          if (env >= 1.0f) {
            env = 1.0f;
            env_state = ENV_DECAY;
          }
          break;
        }
        case ENV_DECAY: {
          target = sustain;
          k = decay_k;
          if (env <= sustain + 0.001f) {
            env_state = ENV_SUSTAIN;
          }
          break;
        }
        case ENV_SUSTAIN: {
          target = sustain;
          k = decay_k;
          break;
        }
        case ENV_RELEASE: {
          target = 0.0f;
          k = release_k;
          if (env <= 0.0005f) {
            env = 0.0f;
            env_state = ENV_IDLE;
          }
          break;
        }
        case ENV_IDLE: {
          break;
        }
        }
        env += (target - env) * k;

        float mod_freq = freq;

        if (lfo_dest == 0)
          mod_freq = freq * exp2(lfo * lfo_amt * 0.5f / 12.0f);

        const float dt = mod_freq / SAMPLE_RATE;
        const float t = phase / (2 * PI_F);

        const float sine = sinf(phase);

        float saw = 2.0f * t - 1.0f;
        if (blep)
          saw -= poly_blep(t, dt);

        float pw = pulse_width;

        if (lfo_dest == 2)
          pw += lfo * lfo_amt * 0.35f;

        if (pw < 0.05f)
          pw = 0.05f;
        if (pw > 0.95f)
          pw = 0.95f;

        float square = (t < pw) ? 1.0f : -1.0f;
        if (blep) {
          square += poly_blep(t, dt); // rising edge at t=0
          float t2 = t - pw;          // falling edge at t=pulse_width
          if (t2 < 0.0f)
            t2 += 1.0f;
          square -= poly_blep(t2, dt);
        }

        float sample = 0.0f;
        switch (wave) {
        case 0:
          sample = sine;
          break;
        case 1:
          sample = saw;
          break;
        case 2:
          sample = square;
          break;
        }

        const float sub = (sub_phase < PI_F) ? 1.0f : -1.0f;
        sub_phase += 2 * PI_F * (mod_freq * 0.5f) / SAMPLE_RATE;
        if (sub_phase >= 2 * PI_F) {
          sub_phase -= 2 * PI_F;
        }
        const float noise = 2.0f * (GetRandomValue(0, 10000) / 10000.0f) - 1.0f;

        sample = sample + sub_lvl * sub + noise_lvl * noise;
        sample *= 0.6f;

        cutoff_smooth += (cutoff_target - cutoff_smooth) * 0.002f;

        // chamberlin's sf
        // https://www.earlevel.com/main/2003/03/02/the-digital-state-variable-filter/
        if (filter_on) {
          float cut = cutoff_smooth + env_amount * env;

          if (lfo_dest == 1)
            cut += lfo * lfo_amt * 2000.0f;

          if (cut < 40.0f)
            cut = 40.0f;
          if (cut > 9000.0f)
            cut = 9000.0f;

          const float f = 2.0f * sinf(PI_F * cut / SAMPLE_RATE);

          ftl_low += f * flt_band;
          const float high = sample - ftl_low - q * flt_band;
          flt_band += f * high;

          sample = ftl_low;

          if (!std::isfinite(ftl_low) || !std::isfinite(flt_band)) {
            ftl_low = 0.0f;
            flt_band = 0.0f;
          }
        }

        buffer[i] = 0.15f * env * sample;
        phase += 2 * PI_F * mod_freq / SAMPLE_RATE;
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
    DrawText(TextFormat("LFO->%s amt %.0f%% (L, [ ])",
                        lfo_dest == 0   ? "PITCH"
                        : lfo_dest == 1 ? "CUTOFF"
                                        : "PW",
                        lfo_amt * 100),
             20, 120, 20, GRAY);
    DrawText(TextFormat("SUB %.0f%% (F1/F2)   NOISE %.0f%% (F3/F4)",
                        sub_lvl * 100, noise_lvl * 100),
             20, 145, 20, GRAY);
    EndDrawing();
  }

  UnloadAudioStream(stream);
  CloseAudioDevice();
  CloseWindow();

  return 0;
}