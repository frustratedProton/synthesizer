#pragma once

#include <cmath>
#include <cstdint>

namespace syn {
constexpr int SAMPLE_RATE = 44100;
constexpr float PI_F = 3.14159265f;
constexpr int CHORUS_LEN = 2048;

inline float poly_blep(float t, float dt) {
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
  //   bool prev_gate = false;
  //   int key = 0;
  int note = -1;
};

struct Params {
  int wave = 1;
  bool blep = true;

  float pulse_width = 0.5f;

  float attack_k = 0.005f;
  float decay_k = 0.0005f;
  float sustain = 0.6f;
  float release_k = 0.0002f;

  // filter stuff (state + knoobs)
  //   float ftl_low = 0.0f, flt_band = 0.0f;
  //   float cutoff_smooth = 100.0f;
  //   float cutoff_target = 1000.0f;
  float cutoff = 1000.0f;
  float q = 1.0f;
  bool filter_on = true;

  float env_amount = 3000.0f;

  // lfo stuff
  //   float lfo_phase = 0.5f;
  float lfo_rate = 1.5f;
  float lfo_amt = 0.0f;
  int lfo_dest = 0;

  // sub osc + noise stuff
  // float sub_phase = 0.0f;
  float sub_lvl = 0.0f;
  float noise_lvl = 0.0f;

  // chorus stuff
  //   float chorus_buffer[CHORUS_LEN] = {0};
  //   int chorus_width = 0;
  //   float chorus_phase = 0.0f;
  bool chorus_on = false;
  float chorus_mix = 0.7f;

  //   float buffer[BUFFER_SIZE];
  //   int octave = 0;

  //   Voice voices[6];
  float master = 0.35f;
};

class Synth {
public:
  Params params;

  void note_on(int note) {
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

    voices[v].note = note;
    // voices[v].freq = 261.63f * exp2((KEYS[k].semitone + 12 * octave)
    // / 12.0f);
    voices[v].freq = 440.0f * exp2f((note - 69) / 12.0f);
    voices[v].env_state = ENV_ATTACK;
    // voices[v].prev_gate = true;
  }

  void note_off(int note) {
    for (int j = 0; j < 6; ++j) {
      if (voices[j].note == note && voices[j].env_state != ENV_IDLE &&
          voices[j].env_state != ENV_RELEASE) {
        voices[j].env_state = ENV_RELEASE;
      }
    }
  }

  void process(float *out, int frames) {
    for (int i = 0; i < frames; ++i) {
      const float lfo = sinf(lfo_phase); // shared lfo
      lfo_phase += 2 * PI_F * params.lfo_rate / SAMPLE_RATE;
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

        // ADSR
        switch (vc.env_state) {
        case ENV_ATTACK: {
          target = 1.2f;
          k = params.attack_k;
          if (vc.env >= 1.0f) {
            vc.env = 1.0f;
            vc.env_state = ENV_DECAY;
          }
          break;
        }

        case ENV_DECAY: {
          target = params.sustain;
          k = params.decay_k;
          if (vc.env <= params.sustain + 0.001f) {
            vc.env_state = ENV_SUSTAIN;
          }
          break;
        }

        case ENV_SUSTAIN: {
          target = params.sustain;
          k = params.decay_k;
          break;
        }

        case ENV_RELEASE: {
          target = 0.0f;
          k = params.release_k;
          if (vc.env <= 0.0005f) {
            vc.env = 0.0f;
            vc.env_state = ENV_IDLE;
            vc.note = -1;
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

        // lfo pitch modulation
        float mod_freq = vc.freq;

        if (params.lfo_dest == 0)
          mod_freq = vc.freq * exp2(lfo * params.lfo_amt * 0.5f / 12.0f);

        const float dt = mod_freq / SAMPLE_RATE;
        const float t = vc.phase / (2 * PI_F);

        // oscillators
        const float sine = sinf(vc.phase);

        float saw = 2.0f * t - 1.0f;
        if (params.blep)
          saw -= poly_blep(t, dt);

        float pw = params.pulse_width;

        if (params.lfo_dest == 2)
          pw += lfo * params.lfo_amt * 0.35f;

        if (pw < 0.05f)
          pw = 0.05f;
        if (pw > 0.95f)
          pw = 0.95f;

        float square = (t < pw) ? 1.0f : -1.0f;
        if (params.blep) {
          square += poly_blep(t, dt); // rising edge at t=0
          float t2 = t - pw;          // falling edge at t=pulse_width
          if (t2 < 0.0f)
            t2 += 1.0f;
          square -= poly_blep(t2, dt);
        }

        float sample_for_this_voice = 0.0f;
        switch (params.wave) {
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

        mix += (sample_for_this_voice + params.sub_lvl * sub) * vc.env;
        vc.phase += 2 * PI_F * mod_freq / SAMPLE_RATE;

        if (vc.phase >= 2 * PI_F) {
          vc.phase -= 2 * PI_F;
        }
      }

      const float noise = noise_sample();

      float sample = mix * 0.50f + params.noise_lvl * noise * env_max;

      cutoff_smooth += (params.cutoff - cutoff_smooth) * 0.002f;

      // chamberlin's svf
      // https://www.earlevel.com/main/2003/03/02/the-digital-state-variable-filter/
      if (params.filter_on) {
        float cut = cutoff_smooth + params.env_amount * env_max;

        if (params.lfo_dest == 1)
          cut += lfo * params.lfo_amt * 2000.0f;

        if (cut < 40.0f)
          cut = 40.0f;
        if (cut > 9000.0f)
          cut = 9000.0f;

        float f = 2.0f * sinf(PI_F * cut / SAMPLE_RATE);
        const float f_max =
            0.95f * (sqrtf(params.q * params.q + 4.0f) - params.q);
        if (f > f_max)
          f = f_max;

        ftl_low += f * flt_band;
        const float high = sample - ftl_low - params.q * flt_band;
        flt_band += f * high;

        if (!std::isfinite(ftl_low) || !std::isfinite(flt_band)) {
          ftl_low = 0.0f;
          flt_band = 0.0f;
        }

        sample = ftl_low;
      }

      if (params.chorus_on) {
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

        sample = sample + params.chorus_mix * wet;
        chorus_width = (chorus_width + 1) % CHORUS_LEN;
      }

      out[i] = params.master * sample;
    }
  }

private:
  Voice voices[6];

  float cutoff_smooth = 100.0f;
  float ftl_low = 0.0f;
  float flt_band = 0.0f;

  float lfo_phase = 0.5f;

  float chorus_buffer[CHORUS_LEN] = {};
  int chorus_width = 0;
  float chorus_phase = 0.0f;

  uint32_t rng = 0x12345678;
  float noise_sample() {
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;

    return (rng / 2147483648.0f) - 1.0f;
  }
};
} // namespace syn
