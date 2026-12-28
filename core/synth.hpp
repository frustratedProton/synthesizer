#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace syn {
constexpr int SAMPLE_RATE = 44100;
constexpr float PI_F = 3.14159265f;
constexpr int CHORUS_LEN = 2048;
constexpr int DELAY_LEN = SAMPLE_RATE * 2;
constexpr int LOOP_MAX = SAMPLE_RATE * 30;
constexpr int NUM_TRACKS = 4;
constexpr int LOOP_FADE = SAMPLE_RATE / 100; // 10ms

// got the length from freeverb's tuning.h
// https://github.com/sinshu/freeverb/blob/main/Components/tuning.h
constexpr int VERB_COMBS = 8;
constexpr int VERB_APS = 4;
constexpr int COMB_LEN[VERB_COMBS] = {1116, 1188, 1277, 1356,
                                      1422, 1491, 1557, 1617};
constexpr int COMB_MAX = 1617;
constexpr int AP_LEN[] = {556, 441, 341, 225};
constexpr int AP_MAX = 556;
constexpr int STEREO_SPREAD = 23;

struct LoopCmd {
  bool clear;
  int track;
};
enum LoopState { LOOP_EMPTY, LOOP_REC, LOOP_PLAY, LOOP_DUB };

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
  int note = -1;
};

struct Params {
  std::atomic<int> wave{1};
  std::atomic<bool> blep{true};

  std::atomic<float> pulse_width{0.5f};

  std::atomic<float> attack_k{0.005f};
  std::atomic<float> decay_k{0.0005f};
  std::atomic<float> sustain{0.6f};
  std::atomic<float> release_k{0.0002f};

  // filter stuff (state + knoobs)
  std::atomic<float> cutoff{1000.0f};
  std::atomic<float> q{1.0f};
  std::atomic<bool> filter_on{false};

  std::atomic<float> env_amount{3000.0f};

  // lfo stuff
  std::atomic<float> lfo_rate{1.5f};
  std::atomic<float> lfo_amt{0.0f};
  std::atomic<int> lfo_dest{0};

  // sub osc + noise stuff
  std::atomic<float> sub_lvl{0.0f};
  std::atomic<float> noise_lvl{0.0f};

  // chorus stuff
  std::atomic<bool> chorus_on{false};
  std::atomic<float> chorus_mix{0.35f};

  // delay stuff
  std::atomic<bool> delay_on{false};
  std::atomic<float> delay_time{0.35f};
  std::atomic<float> delay_feedback{0.45f};
  std::atomic<float> delay_mix{0.5f};
  std::atomic<bool> delay_pingpong{false};

  // metronome stuff
  std::atomic<bool> metro_on{false};
  std::atomic<float> bpm{120.0f};

  // distortion stuff
  std::atomic<bool> dist_on{false};
  std::atomic<float> drive{2.0f};

  // compressor stuff
  std::atomic<bool> comp_on{false};
  std::atomic<float> comp_thresh{0.5f};
  std::atomic<float> comp_ratio{4.0f}; // 4:1

  // reverb stuff
  std::atomic<bool> reverb_on{false};
  std::atomic<float> reverb_mix{0.3f};
  std::atomic<float> reverb_size{0.84f};
  std::atomic<float> reverb_damp{0.3f};

  // arp stuff
  std::atomic<bool> arp_on{false};
  std::atomic<int> arp_mode{0}; // 0=up 1=down 2=updown
  std::atomic<int> arp_oct{1};  // 1..3 octave range
  std::atomic<int> arp_div{1};  // ticks per arp step: 1=16ths 2=8ths 4=quarters

  std::atomic<float> seq_gate{1.0f};
  std::atomic<float> master{0.6f};
};

struct NoteEvent {
  bool on;
  int note;
};

template <typename T, uint32_t SIZE = 64> class SpscQueue {
public:
  bool push(const T &e) {
    const uint32_t w = m_write.load(std::memory_order_relaxed);
    const uint32_t next = (w + 1) % SIZE;
    if (next == m_read.load(std::memory_order_acquire))
      return false;
    m_buf[w] = e;
    m_write.store(next, std::memory_order_release);
    return true;
  }

  bool pop(T &e) {
    const uint32_t r = m_read.load(std::memory_order_relaxed);
    if (r == m_write.load(std::memory_order_acquire))
      return false;
    e = m_buf[r];
    m_read.store((r + 1) % SIZE, std::memory_order_release);
    return true;
  }

private:
  T m_buf[SIZE];
  std::atomic<uint32_t> m_write{0};
  std::atomic<uint32_t> m_read{0};
};

class Synth {
public:
  Params params;

  std::atomic<bool> loop_run{true};
  std::atomic<int> loop_run_hud{2}; // 0=STOP 1=ARM 2=RUN

  std::atomic<bool> seq_on{false};
  std::atomic<int> seq_note[16] = {-1, -1, -1, -1, -1, -1, -1, -1,
                                   -1, -1, -1, -1, -1, -1, -1, -1};
  std::atomic<int> seq_step_hud{0};

  std::atomic<int> loop_state_hud{LOOP_EMPTY}; // audio thread writes, UI reads
  std::atomic<float> loop_lvl{1.0f};           // add to Params if you prefer
  std::atomic<int> loop_pending_hud{-1};
  std::atomic<bool> track_mute[NUM_TRACKS]{};
  std::atomic<float> track_lvl[NUM_TRACKS]{1.0f, 1.0f, 1.0f, 1.0f};
  std::atomic<float> track_pan[NUM_TRACKS]{0.5f, 0.5f, 0.5f, 0.5f};
  std::atomic<int> track_hud[NUM_TRACKS]{};
  std::atomic<float> comp_gr_hud{1.0f};
  std::atomic<int> seq_run_hud{0};

  void loop_toggle(int t) {
    if (t >= 0 && t < NUM_TRACKS)
      cmds_.push({false, t});
  }
  void loop_clear(int t) {
    if (t >= 0 && t < NUM_TRACKS)
      cmds_.push({true, t});
  }

  void note_on(int note) { queue_.push({true, note}); }
  void note_off(int note) { queue_.push({false, note}); }

  void process(float *out, int frames) {
    NoteEvent e;
    LoopCmd c;

    const bool arp = params.arp_on.load(std::memory_order_relaxed);

    while (queue_.pop(e)) {
      if (e.on) {
        if (arp)
          arp_insert(e.note);
        else
          handle_note_on(e.note);
      } else {
        handle_note_off(e.note);
        if (arp)
          arp_remove(e.note);
      }
    }

    if (arp != arp_prev) {
      arp_prev = arp;

      if (arp_last >= 0) {
        handle_note_off(arp_last);
        arp_last = -1;
      }

      arp_count = 0;
      arp_idx = 0;
      arp_timer = 0;
    }

    while (cmds_.pop(c)) {

      if (c.clear) {
        track_virgin[c.track] = true;
        pending = -1;

        if ((lstate == LOOP_REC || lstate == LOOP_DUB) &&
            c.track == rec_track) {
          lstate = (lstate == LOOP_REC) ? LOOP_EMPTY : LOOP_PLAY;
        }

        bool all = true;
        for (int t = 0; t < NUM_TRACKS; ++t)
          all = all && track_virgin[t];

        if (all) {
          lstate = LOOP_EMPTY;
          loop_len = 0;
          loop_pos = 0;
        }

      } else {
        loop_run.store(true, std::memory_order_relaxed);
        switch (lstate) {

        case LOOP_EMPTY:
          rec_track = c.track;

          loop_live = true;
          loop_arm = false;

          if (params.metro_on.load(std::memory_order_relaxed)) {
            pending = LOOP_REC;
          } else {
            lstate = LOOP_REC;
            loop_pos = 0;
          }
          break;

        case LOOP_REC: {
          loop_len = loop_pos;
          loop_pos = 0;

          const float bpm_now = params.bpm.load(std::memory_order_relaxed);

          if (params.metro_on.load(std::memory_order_relaxed) && loop_len > 0) {

            const float spb = SAMPLE_RATE * 60.0f / bpm_now;
            const float beats = std::max(1.0f, roundf(loop_len / spb));

            const int snapped = std::min(LOOP_MAX, (int)(beats * spb + 0.5f));

            // Silence the newly extended portion of the loop.
            for (int z = loop_len; z < snapped; ++z) {
              track_buf[rec_track][z] = 0.0f;
              track_buf_r[rec_track][z] = 0.0f;
            }

            loop_len = snapped;
          }

          track_virgin[rec_track] = false;
          lstate = (loop_len > 0) ? LOOP_PLAY : LOOP_EMPTY;
          break;
        }

        case LOOP_PLAY:
          if (pending == LOOP_DUB && c.track == rec_track) {
            pending = -1;
          } else {
            rec_track = c.track;
            pending = LOOP_DUB;
          }
          break;

        case LOOP_DUB:
          pending = (pending == LOOP_PLAY) ? -1 : LOOP_PLAY;
          break;
        }
      }
    }

    if (pending == LOOP_REC &&
        !params.metro_on.load(std::memory_order_relaxed)) {
      lstate = LOOP_REC;
      loop_pos = 0;
      pending = -1;
    }

    const bool loop_run_local = loop_run.load(std::memory_order_relaxed);

    if (!loop_run_local) {
      loop_arm = false;

      if (loop_live) {
        loop_live = false;
        loop_pos = 0;
        pending = -1;

        if (lstate == LOOP_REC)
          lstate = LOOP_EMPTY;
        else if (lstate == LOOP_DUB)
          lstate = LOOP_PLAY;
      }
    } else if (!loop_live) {
      loop_arm = true;
    }

    const int wave = params.wave.load(std::memory_order_relaxed);
    const bool blep = params.blep.load(std::memory_order_relaxed);

    const float pulse_width =
        params.pulse_width.load(std::memory_order_relaxed);

    const float attack_k = params.attack_k.load(std::memory_order_relaxed);
    const float decay_k = params.decay_k.load(std::memory_order_relaxed);
    const float sustain = params.sustain.load(std::memory_order_relaxed);
    const float release_k = params.release_k.load(std::memory_order_relaxed);

    const float cutoff = params.cutoff.load(std::memory_order_relaxed);
    const float q = params.q.load(std::memory_order_relaxed);
    const bool filter_on = params.filter_on.load(std::memory_order_relaxed);
    const float env_amount = params.env_amount.load(std::memory_order_relaxed);

    const float lfo_rate = params.lfo_rate.load(std::memory_order_relaxed);
    const float lfo_amt = params.lfo_amt.load(std::memory_order_relaxed);
    const int lfo_dest = params.lfo_dest.load(std::memory_order_relaxed);

    const float sub_lvl = params.sub_lvl.load(std::memory_order_relaxed);
    const float noise_lvl = params.noise_lvl.load(std::memory_order_relaxed);

    const bool chorus_on = params.chorus_on.load(std::memory_order_relaxed);
    const float chorus_mix = params.chorus_mix.load(std::memory_order_relaxed);

    const bool delay_on = params.delay_on.load(std::memory_order_relaxed);
    const float delay_time = params.delay_time.load(std::memory_order_relaxed);
    const float delay_feedback =
        std::min(0.95f, params.delay_feedback.load(std::memory_order_relaxed));
    const float delay_mix = params.delay_mix.load(std::memory_order_relaxed);
    // haha d(p)ong
    const bool dpong = params.delay_pingpong.load(std::memory_order_relaxed);

    const bool dist_on = params.dist_on.load(std::memory_order_relaxed);
    const float drive = params.drive.load(std::memory_order_relaxed);
    const float dist_makeup = 1.0f / sqrtf(drive);

    const bool comp_on_l = params.comp_on.load(std::memory_order_relaxed);
    const float cth = params.comp_thresh.load(std::memory_order_relaxed);
    const float cra = params.comp_ratio.load(std::memory_order_relaxed);
    constexpr float COMP_ATT = 0.0045f;  // ~5ms reach
    constexpr float COMP_REL = 0.00023f; // ~100ms let-go

    const bool verb_on_l = params.reverb_on.load(std::memory_order_relaxed);
    const float verb_mix = params.reverb_mix.load(std::memory_order_relaxed);
    const float verb_size =
        std::min(0.98f, params.reverb_size.load(std::memory_order_relaxed));
    const float verb_damp =
        std::min(0.95f, params.reverb_damp.load(std::memory_order_relaxed));

    const float loop_lvl = this->loop_lvl.load(std::memory_order_relaxed);

    const bool metro_on = params.metro_on.load(std::memory_order_relaxed);
    const float bpm = params.bpm.load(std::memory_order_relaxed);
    const float master = params.master.load(std::memory_order_relaxed);
    const bool seq_on_local = seq_on.load(std::memory_order_relaxed);

    const float seq_gate = params.seq_gate.load(std::memory_order_relaxed);

    const int arp_mode =
        std::clamp(params.arp_mode.load(std::memory_order_relaxed), 0, 2);
    const int arp_oct =
        std::clamp(params.arp_oct.load(std::memory_order_relaxed), 1, 3);
    const int raw_div = params.arp_div.load(std::memory_order_relaxed);
    const int arp_div = raw_div == 2 ? 2 : raw_div == 4 ? 4 : 1;

    float comp_gain = 1.0f;

    float tlvl[NUM_TRACKS];
    float tgl[NUM_TRACKS];
    float tgr[NUM_TRACKS];

    for (int t = 0; t < NUM_TRACKS; ++t) {
      tlvl[t] = track_lvl[t].load(std::memory_order_relaxed);

      const float p = track_pan[t].load(std::memory_order_relaxed);

      tgl[t] = tlvl[t] * std::min(1.0f, 2.0f * (1.0f - p));
      tgr[t] = tlvl[t] * std::min(1.0f, 2.0f * p);
    }

    for (int i = 0; i < frames; ++i) {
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

        // ADSR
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

        if (lfo_dest == 0)
          mod_freq = vc.freq * exp2(lfo * lfo_amt * 0.5f / 12.0f);

        const float dt = mod_freq / SAMPLE_RATE;
        const float t = vc.phase / (2 * PI_F);

        // oscillators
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

      const float noise = noise_sample();

      float sample = mix * 0.25f + noise_lvl * noise * env_max;

      if (dist_on)
        sample = tanhf(drive * sample) * dist_makeup;

      cutoff_smooth += (cutoff - cutoff_smooth) * 0.002f;

      // chamberlin's svf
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

        if (!std::isfinite(ftl_low) || !std::isfinite(flt_band)) {
          ftl_low = 0.0f;
          flt_band = 0.0f;
        }

        sample = ftl_low;
      }

      float l = sample;
      float r = sample;

      if (chorus_on) {
        const float clfo = sinf(chorus_phase);
        chorus_phase += 2 * PI_F * 0.8f / SAMPLE_RATE;

        if (chorus_phase >= 2 * PI_F) {
          chorus_phase -= 2 * PI_F;
        }

        chorus_buffer[chorus_width] = l;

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

        l = l + chorus_mix * wet;
        r = r - chorus_mix * wet;

        chorus_width = (chorus_width + 1) % CHORUS_LEN;
      }

      if (delay_on) {
        const int dlen = (int)(delay_time * SAMPLE_RATE);
        int rpos = delay_write - dlen;
        if (rpos < 0)
          rpos += DELAY_LEN;

        const float echo = delay_buffer[rpos];
        const float echo_r = delay_buffer_r[rpos];

        if (dpong) {
          const float din = 0.5f * (l + r);

          delay_buffer[delay_write] = din + delay_feedback * echo_r;
          delay_buffer_r[delay_write] = delay_feedback * echo;
        } else {
          delay_buffer[delay_write] = l + delay_feedback * echo;
          delay_buffer_r[delay_write] = r + delay_feedback * echo_r;
        }

        l += delay_mix * echo;
        r += delay_mix * echo_r;

        delay_write = (delay_write + 1) % DELAY_LEN; // ONE index, two tapes
      }

      if (verb_on_l) {
        const float vin = l * 0.2f;
        float wet = 0.0f;
        // 8 parallel lowpass-feedbakc combs

        for (int cb = 0; cb < VERB_COMBS; ++cb) {
          const float r_cout = comb_buf[cb][comb_pos[cb]];
          wet += r_cout;
          // one pole lowpass inside loop

          comb_lp[cb] = r_cout * (1.0f - verb_damp) + comb_lp[cb] * verb_damp;
          comb_buf[cb][comb_pos[cb]] = vin + verb_size * comb_lp[cb];

          if (++comb_pos[cb] >= COMB_LEN[cb])
            comb_pos[cb] = 0;
        }
        // 4 series allpass

        for (int a = 0; a < VERB_APS; ++a) {
          const float bufout = ap_buf[a][ap_pos[a]];
          const float v = wet;

          wet = bufout - v;
          ap_buf[a][ap_pos[a]] = v + 0.5f * bufout;

          if (++ap_pos[a] >= AP_LEN[a])
            ap_pos[a] = 0;
        }
        // 8 feedback loops + damp filters

        if (!std::isfinite(wet)) {
          for (int cb = 0; cb < VERB_COMBS; ++cb) {
            comb_lp[cb] = 0.0f;
            for (int z = 0; z < COMB_MAX; ++z)
              comb_buf[cb][z] = 0.0f;
          }
          for (int a = 0; a < VERB_APS; ++a)
            for (int z = 0; z < AP_MAX; ++z)
              ap_buf[a][z] = 0.0f;
          wet = 0.0f;
        }

        l += verb_mix * wet;

        // ---- right engine: own state, same lengths (ST-4 adds +23) ----
        const float vin_r = r * 0.2f;
        float wet_r = 0.0f;

        for (int cb = 0; cb < VERB_COMBS; ++cb) {
          const float cout_r = comb_buf_r[cb][comb_pos_r[cb]];
          wet_r += cout_r;

          comb_lp_r[cb] =
              cout_r * (1.0f - verb_damp) + comb_lp_r[cb] * verb_damp;
          comb_buf_r[cb][comb_pos_r[cb]] = vin_r + verb_size * comb_lp_r[cb];

          if (++comb_pos_r[cb] >= COMB_LEN[cb] + STEREO_SPREAD)
            comb_pos_r[cb] = 0;
        }

        for (int a = 0; a < VERB_APS; ++a) {
          const float bufout_r = ap_buf_r[a][ap_pos_r[a]];
          const float v_r = wet_r;

          wet_r = bufout_r - v_r;
          ap_buf_r[a][ap_pos_r[a]] = v_r + 0.5f * bufout_r;

          if (++ap_pos_r[a] >= AP_LEN[a] + STEREO_SPREAD)
            ap_pos_r[a] = 0;
        }

        if (!std::isfinite(wet_r)) { // right airbag zeroes RIGHT arrays only
          for (int cb = 0; cb < VERB_COMBS; ++cb) {
            comb_lp_r[cb] = 0.0f;
            for (int z = 0; z < COMB_MAX + STEREO_SPREAD; ++z)
              comb_buf_r[cb][z] = 0.0f;
          }
          for (int a = 0; a < VERB_APS; ++a)
            for (int z = 0; z < AP_MAX + STEREO_SPREAD; ++z)
              ap_buf_r[a][z] = 0.0f;
          wet_r = 0.0f;
        }

        r += verb_mix * wet_r;
      }

      if (beat_edge) {
        beat_edge = false; // Consume the beat edge here

        if (pending == LOOP_REC) {
          lstate = LOOP_REC;
          loop_pos = 0;
          pending = -1;
        }
      }

      if (lstate == LOOP_REC) {

        // First recording: overwrite the target tape.
        track_buf[rec_track][loop_pos] = l;
        track_buf_r[rec_track][loop_pos] = r;
        ++loop_pos;

        if (loop_pos >= LOOP_MAX) {
          loop_len = LOOP_MAX;
          loop_pos = 0;
          track_virgin[rec_track] = false;
          lstate = LOOP_PLAY;
        }

      } else if (loop_live && loop_len > 0 &&
                 (lstate == LOOP_PLAY || lstate == LOOP_DUB)) {
        float loop_out_l = 0.0f;
        float loop_out_r = 0.0f;
        const bool in_fade =
            (loop_len > 3 * LOOP_FADE) && (loop_pos >= loop_len - LOOP_FADE);
        float fa = 1.0f, fb = 0.0f;
        int head = 0;

        if (in_fade) {
          const float g =
              (float)(loop_pos - (loop_len - LOOP_FADE)) / (float)LOOP_FADE;

          fa = sqrtf(1.0f - g);
          fb = sqrtf(g);

          head = loop_pos - (loop_len - LOOP_FADE);
        }

        for (int t = 0; t < NUM_TRACKS; ++t) {
          if (!track_virgin[t] &&
              !track_mute[t].load(std::memory_order_relaxed)) {
            float s_l = track_buf[t][loop_pos];
            float s_r = track_buf_r[t][loop_pos];

            if (in_fade) { // same fa/fb both sides: the seam must not pan
              s_l = fa * s_l + fb * track_buf[t][head];
              s_r = fa * s_r + fb * track_buf_r[t][head];
            }

            loop_out_l += tgl[t] * s_l;
            loop_out_r += tgr[t] * s_r;
          }
        }

        if (lstate == LOOP_DUB) {
          if (dub_overwrite) {
            track_buf[rec_track][loop_pos] = l;
            track_buf_r[rec_track][loop_pos] = r;
          } else {
            track_buf[rec_track][loop_pos] += l;
            track_buf_r[rec_track][loop_pos] += r;
          }
        }

        l += loop_lvl * loop_out_l;
        r += loop_lvl * loop_out_r;
        loop_pos = (loop_pos + 1) % loop_len;

        if (loop_pos == 0) {

          if (lstate == LOOP_DUB && dub_overwrite) {
            track_virgin[rec_track] = false;
            dub_overwrite = false;
          }

          if (pending >= 0) {
            lstate = (LoopState)pending;
            pending = -1;

            if (lstate == LOOP_DUB)
              dub_overwrite = track_virgin[rec_track];
          }
        }
      }

      if (gate_timer > 0 && --gate_timer == 0 && seq_last >= 0) {
        handle_note_off(seq_last);
        seq_last = -1;
      }

      if (arp_timer > 0 && --arp_timer == 0 && arp_last >= 0) {
        handle_note_off(arp_last);
        arp_last = -1;
      }

      tick_phase -= 1.0f;

      if (tick_phase <= 0.0f) {
        tick_phase += SAMPLE_RATE * 15.0f / bpm;

        const int step = tick;
        tick = (tick + 1) % 16; // 16 steps per bar

        if (step % 4 == 0) {
          beat_edge = true;

          if (metro_on) {
            click_env = 1.0f;
            click_phase = 0.0f;
            click_freq = (step == 0) ? 1760.0f : 880.0f;
          }
        }

        if (loop_arm && step == 0) {
          loop_arm = false;
          loop_live = true;
          loop_pos = 0;
        }

        if (seq_on_local && !seq_running && step == 0)
          seq_running = true;
        if (!seq_on_local)
          seq_running = false;

        if (seq_running) {
          if (seq_last >= 0)
            handle_note_off(seq_last);

          const int n = seq_note[step].load(std::memory_order_relaxed);

          if (n >= 0) {
            handle_note_on(n);
            seq_last = n;

            if (seq_gate >= 0.999f) {
              gate_timer = 0; // legato: legacy path, untouched
            } else {
              int gt = (int)(seq_gate * SAMPLE_RATE * 15.0f / bpm);
              if (gt < 1)
                gt = 1;
              gate_timer = gt;
            }

          } else {
            seq_last = -1;
            gate_timer = 0;
          }

        } else if (seq_last >= 0) {
          handle_note_off(seq_last);
          seq_last = -1;
          gate_timer = 0;
        }

        // ARPEGGIATOR
        if (arp && step % arp_div == 0) {

          if (arp_last >= 0) {
            handle_note_off(arp_last);
            arp_last = -1;
          }

          if (arp_count > 0) {

            const int total = arp_count * arp_oct;

            const int span =
                (arp_mode == 2 && total > 1) ? 2 * total - 2 : total;

            int pos = arp_idx % span;

            if (arp_mode == 2 && pos >= total)
              pos = span - pos;

            const int sel = (arp_mode == 1) ? (total - 1 - pos) : pos;

            const int note = arp_pool[sel % arp_count] + 12 * (sel / arp_count);

            handle_note_on(note);
            arp_last = note;

            ++arp_idx;

            if (seq_gate < 0.999f) {
              int gt = (int)(seq_gate * arp_div * SAMPLE_RATE * 15.0f / bpm);

              if (gt < 1)
                gt = 1;

              arp_timer = gt;
            } else {
              arp_timer = 0;
            }

          } else {
            arp_idx = 0;
          }
        }

        seq_step_hud.store(step, std::memory_order_relaxed);
      }

      comp_gain = 1.0f;

      if (comp_on_l) {
        const float level = std::max(fabsf(l), fabsf(r)); // linked detector
        const float k = (level > comp_env) ? COMP_ATT : COMP_REL;
        comp_env += (level - comp_env) * k;

        if (comp_env > cth) {
          const float over = comp_env - cth;
          comp_gain = (cth + over / cra) / comp_env;
        }

        l *= comp_gain;
        r *= comp_gain;
      }

      if (metro_on && click_env > 0.0005f) {
        const float click = 0.4f * click_env * sinf(click_phase);
        l += click;
        r += click; // click sits dead center

        click_phase += 2.0f * PI_F * click_freq / SAMPLE_RATE;

        if (click_phase >= 2.0f * PI_F) {
          click_phase -= 2.0f * PI_F;
        }

        click_env *= 0.9990f;
      }

      out[2 * i] = master * l;
      out[2 * i + 1] = master * r;
    }

    loop_state_hud.store(lstate, std::memory_order_relaxed);
    loop_run_hud.store(loop_live ? 2 : (loop_arm ? 1 : 0),
                       std::memory_order_relaxed);
    loop_pending_hud.store(pending, std::memory_order_relaxed);
    comp_gr_hud.store(comp_gain, std::memory_order_relaxed);
    seq_run_hud.store(seq_running ? 2 : (seq_on_local ? 1 : 0),
                      std::memory_order_relaxed);

    for (int t = 0; t < NUM_TRACKS; ++t) {
      track_hud[t].store(
          (t == rec_track && (lstate == LOOP_REC || lstate == LOOP_DUB)) ? 3
          : track_virgin[t]                                              ? 0
          : track_mute[t].load(std::memory_order_relaxed)                ? 2
                                                                         : 1,
          std::memory_order_relaxed);
    }
  }

private:
  Voice voices[6];

  bool loop_live = true;
  bool loop_arm = false;

  SpscQueue<NoteEvent> queue_;

  float track_buf[NUM_TRACKS][LOOP_MAX] = {};
  float track_buf_r[NUM_TRACKS][LOOP_MAX] = {};

  bool track_virgin[NUM_TRACKS] = {true, true, true, true};

  int rec_track = 0;
  bool dub_overwrite = false;

  int loop_len = 0;
  int loop_pos = 0;

  LoopState lstate = LOOP_EMPTY;
  int pending = -1;

  bool beat_edge = false;

  SpscQueue<LoopCmd> cmds_;

  float cutoff_smooth = 100.0f;
  float ftl_low = 0.0f;
  float flt_band = 0.0f;

  float lfo_phase = 0.5f;

  float chorus_buffer[CHORUS_LEN] = {};
  int chorus_width = 0;
  float chorus_phase = 0.0f;

  float delay_buffer[DELAY_LEN] = {};
  int delay_write = 0;

  float comp_env = 0.0f;

  float tick_phase = 0.0f;
  int tick = 0;
  int seq_last = -1;
  int gate_timer = 0;
  bool seq_running = false;

  float click_phase = 0.0f;
  float click_env = 0.0f;
  float click_freq = 880.0f;

  float comb_buf[VERB_COMBS][COMB_MAX] = {};
  float comb_lp[VERB_COMBS] = {};
  int comb_pos[VERB_COMBS] = {};
  float ap_buf[VERB_APS][AP_MAX] = {};
  int ap_pos[VERB_APS] = {};

  float delay_buffer_r[DELAY_LEN] = {};

  float comb_buf_r[VERB_COMBS][COMB_MAX + STEREO_SPREAD] = {};
  float comb_lp_r[VERB_COMBS] = {};
  int comb_pos_r[VERB_COMBS] = {};
  float ap_buf_r[VERB_APS][AP_MAX + STEREO_SPREAD] = {};
  int ap_pos_r[VERB_APS] = {};

  int arp_pool[16];
  int arp_count = 0;
  int arp_idx = 0;
  int arp_last = -1;
  int arp_timer = 0;
  bool arp_prev = false;

  uint32_t rng = 0x12345678;
  float noise_sample() {
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;

    return (rng / 2147483648.0f) - 1.0f;
  }

  void handle_note_on(int note) {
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
    voices[v].freq = 440.0f * exp2f((note - 69) / 12.0f);
    voices[v].env_state = ENV_ATTACK;
  }

  void handle_note_off(int note) {
    for (int j = 0; j < 6; ++j) {
      if (voices[j].note == note && voices[j].env_state != ENV_IDLE &&
          voices[j].env_state != ENV_RELEASE) {

        voices[j].env_state = ENV_RELEASE;
      }
    }
  }

  void arp_insert(int note) {
    if (arp_count >= 16)
      return;
    for (int i = 0; i < arp_count; ++i)
      if (arp_pool[i] == note)
        return;
    int i = arp_count++;
    while (i > 0 && arp_pool[i - 1] > note) {
      arp_pool[i] = arp_pool[i - 1];
      --i;
    }
    arp_pool[i] = note;
  }
  void arp_remove(int note) {
    for (int i = 0; i < arp_count; ++i)
      if (arp_pool[i] == note) {
        for (int j = i; j < arp_count - 1; ++j)
          arp_pool[j] = arp_pool[j + 1];
        --arp_count;
        return;
      }
  }
};
} // namespace syn
