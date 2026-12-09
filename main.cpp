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
    // lower octave
    {KEY_Z, 0},
    {KEY_S, 1},
    {KEY_X, 2},
    {KEY_D, 3},
    {KEY_C, 4},
    {KEY_V, 5},
    {KEY_G, 6},
    {KEY_B, 7},
    {KEY_H, 8},
    {KEY_N, 9},
    {KEY_J, 10},
    {KEY_M, 11},
    {KEY_COMMA, 12},

    // upper octave
    {KEY_Q, 12},
    {KEY_TWO, 13},
    {KEY_W, 14},
    {KEY_THREE, 15},
    {KEY_E, 16},
    {KEY_R, 17},
    {KEY_FIVE, 18},
    {KEY_T, 19},
    {KEY_SIX, 20},
    {KEY_Y, 21},
    {KEY_SEVEN, 22},
    {KEY_U, 23},
    {KEY_I, 24},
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

struct Voice {
  float phase = 0.0f;
  float sub_phase = 0.0f;
  float freq = 261.63f;
  float env = 0.0f;
  EnvState env_state = ENV_IDLE;
  bool prev_gate = false;
  int key = 0;
};

int main() {
  InitWindow(480, 270, "SYNTH");
  SetTargetFPS(60);

  InitAudioDevice();
  SetAudioStreamBufferSizeDefault(BUFFER_SIZE);

  AudioStream stream = LoadAudioStream(SAMPLE_RATE, SAMPLE_SIZE, CHANNELS);
  PlayAudioStream(stream);

  float env_amount = 3000.0f;

  float buffer[BUFFER_SIZE];
  //   float phase = 0.0f;
  int wave = 0;
  float pulse_width = 0.5f;
  //   int curr_key = 0;
  //   float freq = 261.63f; // C4 note
  int octave = 0;
  bool blep = true;

  Voice voices[6];

  //   float env = 0.0f;
  //   EnvState env_state = ENV_IDLE;
  //   bool prev_gate = false;

  float attack_k = 0.005f;
  float decay_k = 0.0005f;
  float sustain = 0.6f;
  float release_k = 0.0002f;

  // filter stuff (state + knoobs)
  float ftl_low = 0.0f, flt_band = 0.0f;
  float cutoff_smooth = 100.0f;
  float cutoff_target = 1000.0f;
  float q = 1.0f;
  bool filter_on = true;

  // lfo stuff
  float lfo_phase = 0.5f;
  float lfo_rate = 1.5f;
  float lfo_amt = 0.0f;
  int lfo_dest = 0;

  // sub osc + noise stuff
  // float sub_phase = 0.0f;
  float sub_lvl = 0.0f;
  float noise_lvl = 0.0f;

  constexpr int CHORUS_LEN = 2048;

  float chorus_buffer[CHORUS_LEN] = {0};
  int chorus_width = 0;
  float chorus_phase = 0.0f;
  bool chorus_on = false;

  float chorus_mix = 0.7f;

  while (!WindowShouldClose()) {
    if (IsKeyPressed(KEY_F7) || IsKeyPressed(KEY_TAB))
      wave = (wave + 1) % 3;
    if (IsKeyPressed(KEY_KP_1))
      wave = 0; // sine
    if (IsKeyPressed(KEY_KP_2))
      wave = 1; // saw
    if (IsKeyPressed(KEY_KP_3))
      wave = 2; // square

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

    if (IsKeyPressed(KEY_F8))
      blep = !blep;

    // cutoff: - down, = up
    if (IsKeyDown(KEY_MINUS))
      cutoff_target *= exp2f(-1.5f * GetFrameTime());

    if (IsKeyDown(KEY_EQUAL))
      cutoff_target *= exp2f(1.5f * GetFrameTime());

    if (cutoff_target < 40.0f)
      cutoff_target = 40.0f;

    if (cutoff_target > 9000.0f)
      cutoff_target = 9000.0f;

    // resonance: F9 down, F10 up
    if (IsKeyDown(KEY_F9))
      q += 1.0f * GetFrameTime();

    if (IsKeyDown(KEY_F10))
      q -= 1.0f * GetFrameTime();

    if (q < 0.05f)
      q = 0.05f;

    if (q > 1.6f)
      q = 1.6f;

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

    if (IsKeyPressed(KEY_SLASH)) {
      chorus_on = !chorus_on;
    }
    if (IsKeyDown(KEY_F5)) {
      chorus_mix -= 0.5f * GetFrameTime();
    }
    if (IsKeyDown(KEY_F6)) {
      chorus_mix += 0.5f * GetFrameTime();
    }
    if (chorus_mix < 0.0f)
      chorus_mix = 0.0f;
    if (chorus_mix > 1.0f)
      chorus_mix = 1.0f;

    for (int k = 0; k < NUM_KEYS; ++k) {
      if (IsKeyPressed(KEYS[k].key)) {
        int v = -1;
        for (int j = 0; j < 6; ++j) {
          if (voices[j].env_state == ENV_IDLE) {
            v = j;
            break;
          }
        }
        if (v < 0) {
          v = 0;
          for (int j = 1; j < 6; ++j) {
            if (voices[j].env < voices[v].env) {
              v = j;
            }
          }
        }

        voices[v].key = KEYS[k].key;
        voices[v].freq =
            261.63f * exp2((KEYS[k].semitone + 12 * octave) / 12.0f);
        voices[v].env_state = ENV_ATTACK;
        voices[v].prev_gate = true;
      }
    }

    // release each voice watchs its own key
    for (int j = 0; j < 6; ++j) {
      const bool g = (voices[j].key != 0) && IsKeyDown(voices[j].key);
      if (!g && voices[j].prev_gate && voices[j].env_state != ENV_IDLE) {
        voices[j].env_state = ENV_RELEASE;
      }
      voices[j].prev_gate = g;
    }

    if (IsAudioStreamProcessed(stream)) {
      for (int i = 0; i < BUFFER_SIZE; ++i) {
        const float lfo = sinf(lfo_phase); // shared lfo
        lfo_phase += 2 * PI_F * lfo_rate / SAMPLE_RATE;
        if (lfo_phase >= 2 * PI_F) {
          lfo_phase -= 2 * PI_F;
        }

        float mix = 0.0f;
        float env_max = 0.0f;

        for (int j = 0; j < 6; ++j) {
          Voice &vc = voices[j];

          if (vc.env_state == ENV_IDLE && vc.env < 0.0001f)
            continue;

          float target = 0.0f;
          float k = 0.0f;

          switch (vc.env_state) {
          case ENV_ATTACK: {
            target = 1.2f;
            k = attack_k;
            if (vc.env >= 1.0f) {
              vc.env = 1.0f;
              vc.env_state = ENV_DECAY;
            }
            break;
          }

          case ENV_DECAY: {
            target = sustain;
            k = decay_k;
            if (vc.env <= sustain + 0.001f) {
              vc.env_state = ENV_SUSTAIN;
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
            if (vc.env <= 0.0005f) {
              vc.env = 0.0f;
              vc.env_state = ENV_IDLE;
              vc.key = 0;
            }
            break;
          }

          case ENV_IDLE: {
            break;
          }
          }

          vc.env += (target - vc.env) * k;

          if (vc.env > env_max) {
            env_max = vc.env;
          }

          float mod_freq = vc.freq;

          if (lfo_dest == 0)
            mod_freq = vc.freq * exp2(lfo * lfo_amt * 0.5f / 12.0f);

          const float dt = mod_freq / SAMPLE_RATE;
          const float t = vc.phase / (2 * PI_F);

          // oscillator
          const float sine = sinf(vc.phase);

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

          float sample_for_this_voice = 0.0f;
          switch (wave) {
          case 0:
            sample_for_this_voice = sine;
            break;
          case 1:
            sample_for_this_voice = saw;
            break;
          case 2:
            sample_for_this_voice = square;
            break;
          }

          // sub
          const float sub = (vc.sub_phase < PI_F) ? 1.0f : -1.0f;
          vc.sub_phase += 2 * PI_F * (mod_freq * 0.5f) / SAMPLE_RATE;
          if (vc.sub_phase >= 2 * PI_F) {
            vc.sub_phase -= 2 * PI_F;
          }

          mix += (sample_for_this_voice + sub_lvl * sub) * vc.env;
          vc.phase += 2 * PI_F * mod_freq / SAMPLE_RATE;

          if (vc.phase >= 2 * PI_F) {
            vc.phase -= 2 * PI_F;
          }
        }

        const float noise = 2.0f * (GetRandomValue(0, 10000) / 10000.0f) - 1.0f;

        float sample = mix * 0.25f + noise_lvl * noise * env_max;
        //    sample *= 0.6f;

        cutoff_smooth += (cutoff_target - cutoff_smooth) * 0.002f;

        // chamberlin's sf
        // https://www.earlevel.com/main/2003/03/02/the-digital-state-variable-filter/
        if (filter_on) {
          float cut = cutoff_smooth + env_amount * env_max;

          if (lfo_dest == 1)
            cut += lfo * lfo_amt * 2000.0f;

          if (cut < 40.0f)
            cut = 40.0f;
          if (cut > 9000.0f)
            cut = 9000.0f;

          float f = 2.0f * sinf(PI_F * cut / SAMPLE_RATE);
          const float f_max = 0.95f * (sqrtf(q * q + 4.0f) - q);
          if (f > f_max)
            f = f_max;

          ftl_low += f * flt_band;
          const float high = sample - ftl_low - q * flt_band;
          flt_band += f * high;

          sample = ftl_low;

          if (!std::isfinite(ftl_low) || !std::isfinite(flt_band)) {
            ftl_low = 0.0f;
            flt_band = 0.0f;
          }
        }

        if (chorus_on) {
          const float clfo = sinf(chorus_phase);
          chorus_phase += 2 * PI_F * 0.8f / SAMPLE_RATE;

          if (chorus_phase >= 2 * PI_F) {
            chorus_phase -= 2 * PI_F;
          }

          chorus_buffer[chorus_width] = sample;

          // delay 15ms +/- 6ms
          const float delay = (0.015f + 0.006f * clfo) * SAMPLE_RATE;

          float rpos = (float)chorus_width - delay;

          if (rpos < 0.0f) {
            rpos += CHORUS_LEN;
          }

          const int r0 = (int)rpos;
          const int r1 = (r0 + 1) % CHORUS_LEN;

          const float fr = rpos - r0;
          const float wet =
              chorus_buffer[r0] * (1.0f - fr) + chorus_buffer[r1] * fr;

          sample = sample + chorus_mix * wet;
          chorus_width = (chorus_width + 1) % CHORUS_LEN;
        }

        buffer[i] = 0.15f * sample;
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
    DrawText(blep ? "BLEP: ON (F8)" : "BLEP: OFF (F8)", 20, 95, 20, GRAY);
    DrawText(TextFormat("LFO->%s amt %.0f%% (L, [ ])",
                        lfo_dest == 0   ? "PITCH"
                        : lfo_dest == 1 ? "CUTOFF"
                                        : "PW",
                        lfo_amt * 100),
             20, 120, 20, GRAY);
    DrawText(TextFormat("SUB %.0f%% (F1/F2)   NOISE %.0f%% (F3/F4)",
                        sub_lvl * 100, noise_lvl * 100),
             20, 145, 20, GRAY);
    DrawText(TextFormat("CHORUS: %s  MIX: %.0f%% (F5/F6)",
                        chorus_on ? "ON" : "OFF", chorus_mix * 100),
             20, 170, 20, chorus_on ? GREEN : GRAY);
    DrawText(TextFormat("CUTOFF: %.0f Hz (- / =)", cutoff_target), 20, 195, 18,
             RAYWHITE);

    float res_percent = (1.6f - q) / 1.55f * 100.0f;

    DrawText(TextFormat("RESONANCE: %.0f%% (F9/F10)", res_percent), 20, 220, 18,
             RAYWHITE);

    EndDrawing();
  }

  UnloadAudioStream(stream);
  CloseAudioDevice();
  CloseWindow();

  return 0;
}