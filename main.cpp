#include "core/synth.hpp"
#include "raylib.h"
#include <algorithm>
#include <atomic>
#include <cstdio>

// physical key truth (Windows): bypasses the lossy message pipeline
#ifdef _WIN32
extern "C" __declspec(dllimport) short __stdcall GetAsyncKeyState(int vKey);

static bool key_physically_down(int rl_key) {
  // raylib keycodes for letters/digits ARE the Windows VK codes (ASCII).
  // comma is the one exception in our table
  const int vk = (rl_key == KEY_COMMA) ? 0xBC /*VK_OEM_COMMA*/ : rl_key;
  return (GetAsyncKeyState(vk) & 0x8000) != 0;
}
#else
// non-Windows fallback
static bool key_physically_down(int rl_key) { return IsKeyDown(rl_key); }
#endif

constexpr int SAMPLE_SIZE = 32;
constexpr int CHANNELS = 1; // mono audio
constexpr int BUFFER_SIZE = 256;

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

// Global synth shared between the main thread and audio callback
static syn::Synth synth;

// Audio callback (runs on the audio thread)
static void audio_callback(void *buffer, unsigned int frames) {
  synth.process((float *)buffer, (int)frames);
}

static int ui_active = -1;

enum {
  UI_BTN_METRO = 0,
  UI_SLD_BPM,

  UI_SLD_LOOP,

  UI_BTN_TRK_0,
  UI_BTN_TRK_1,
  UI_BTN_TRK_2,
  UI_BTN_TRK_3,

  UI_BTN_MUTE_0,
  UI_BTN_MUTE_1,
  UI_BTN_MUTE_2,
  UI_BTN_MUTE_3,

  UI_BTN_SEQ_RUN,
  UI_BTN_SEQ_EDIT,

  UI_SLD_LVL_0,
  UI_SLD_LVL_1,
  UI_SLD_LVL_2,
  UI_SLD_LVL_3,

  UI_BTN_DIST,
  UI_SLD_DRIVE,

  UI_BTN_COMP,
  UI_SLD_CTH,
  UI_SLD_CRA,

  UI_BTN_VERB,
  UI_SLD_VMIX,
  UI_SLD_VSIZE,
  UI_SLD_VDAMP,
};

static bool ui_button(int id, Rectangle r, const char *label, bool active) {
  Vector2 mouse = GetMousePosition();
  bool hovered = CheckCollisionPointRec(mouse, r);
  bool clicked = false;

  if (ui_active == -1 && hovered && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
    ui_active = id;
  }

  if (ui_active == id && !IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
    if (hovered)
      clicked = true;

    ui_active = -1;
  }

  Color bg = active ? DARKGREEN : DARKGRAY;

  if (hovered)
    bg = active ? GREEN : GRAY;

  DrawRectangleRec(r, bg);
  DrawRectangleLinesEx(r, 1, RAYWHITE);

  int tw = MeasureText(label, 12);

  DrawText(label, (int)(r.x + (r.width - tw) / 2),
           (int)(r.y + (r.height - 12) / 2), 12, RAYWHITE);

  return clicked;
}

static bool ui_slider(int id, Rectangle r, float min_val, float max_val,
                      float *value) {
  Vector2 mouse = GetMousePosition();
  bool hovered = CheckCollisionPointRec(mouse, r);
  bool changed = false;

  if (ui_active == -1 && hovered && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
    ui_active = id;
  }

  if (ui_active == id) {
    if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {

      float t = (mouse.x - r.x) / r.width;
      t = std::clamp(t, 0.0f, 1.0f);

      float new_value = min_val + t * (max_val - min_val);

      if (new_value != *value) {
        *value = new_value;
        changed = true;
      }

    } else {
      ui_active = -1;
    }
  }

  DrawRectangleRec(r, DARKGRAY);
  float t = (*value - min_val) / (max_val - min_val);
  DrawRectangleRec({r.x, r.y, r.width * t, r.height}, GREEN);
  DrawRectangleLinesEx(r, 1, RAYWHITE);

  return changed;
}

int main() {
  int octave = 0;
  int sel = 0;

  // sequence ui stuff
  bool seq_edit = false;
  int seq_cursor = 0;

  int held_note[NUM_KEYS];

  for (int k = 0; k < NUM_KEYS; ++k) {
    held_note[k] = -1;
  }

  InitWindow(720, 680, "SYNTH");
  SetTargetFPS(60);

  InitAudioDevice();
  SetAudioStreamBufferSizeDefault(BUFFER_SIZE);

  AudioStream stream = LoadAudioStream(syn::SAMPLE_RATE, SAMPLE_SIZE, CHANNELS);

  // Register audio callback
  SetAudioStreamCallback(stream, audio_callback);

  PlayAudioStream(stream);

  while (!WindowShouldClose()) {
    const float dt = GetFrameTime();

    if (IsKeyPressed(KEY_F7) || IsKeyPressed(KEY_TAB))
      synth.params.wave = (synth.params.wave + 1) % 3;
    if (IsKeyPressed(KEY_KP_1))
      synth.params.wave = 0; // sine
    if (IsKeyPressed(KEY_KP_2))
      synth.params.wave = 1; // saw
    if (IsKeyPressed(KEY_KP_3))
      synth.params.wave = 2; // square

    // pwm stuff
    if (IsKeyDown(KEY_LEFT))
      synth.params.pulse_width -= 0.3f * GetFrameTime();
    if (IsKeyDown(KEY_RIGHT))
      synth.params.pulse_width += 0.3f * GetFrameTime();
    if (synth.params.pulse_width < 0.05f)
      synth.params.pulse_width = 0.05f;
    if (synth.params.pulse_width > 0.95f)
      synth.params.pulse_width = 0.95f;

    if (IsKeyPressed(KEY_UP) && octave < 4)
      ++octave;
    if (IsKeyPressed(KEY_DOWN) && octave > -2)
      --octave;

    if (IsKeyPressed(KEY_F8))
      synth.params.blep = !synth.params.blep;

    // cutoff: - down, = up
    if (IsKeyDown(KEY_MINUS))
      synth.params.cutoff =
          synth.params.cutoff.load(std::memory_order_relaxed) *
          exp2f(-1.5f * dt);

    if (IsKeyDown(KEY_EQUAL))
      synth.params.cutoff =
          synth.params.cutoff.load(std::memory_order_relaxed) *
          exp2f(1.5f * dt);

    if (synth.params.cutoff < 40.0f)
      synth.params.cutoff = 40.0f;

    if (synth.params.cutoff > 9000.0f)
      synth.params.cutoff = 9000.0f;

    // resonance: F9 down, F10 up
    if (IsKeyDown(KEY_F9))
      synth.params.q += 1.0f * GetFrameTime();

    if (IsKeyDown(KEY_F10))
      synth.params.q -= 1.0f * GetFrameTime();

    if (synth.params.q < 0.05f)
      synth.params.q = 0.05f;

    if (synth.params.q > 1.6f)
      synth.params.q = 1.6f;

    if (IsKeyPressed(KEY_F))
      synth.params.filter_on = !synth.params.filter_on;

    if (IsKeyPressed(KEY_L)) {
      synth.params.lfo_dest = (synth.params.lfo_dest + 1) % 3;
    }
    if (IsKeyDown(KEY_RIGHT_BRACKET)) {
      synth.params.lfo_amt += 0.5f * dt;
    }
    if (IsKeyDown(KEY_LEFT_BRACKET)) {
      synth.params.lfo_amt -= 0.5f * dt;
    }
    if (synth.params.lfo_amt < 0.0f)
      synth.params.lfo_amt = 0.0f;

    if (synth.params.lfo_amt > 1.0f)
      synth.params.lfo_amt = 1.0f;

    // sub stuff
    if (IsKeyDown(KEY_F1))
      synth.params.sub_lvl -= 0.5f * dt;

    if (IsKeyDown(KEY_F2))
      synth.params.sub_lvl += 0.5f * dt;

    if (IsKeyDown(KEY_F3))
      synth.params.noise_lvl -= 0.5f * dt;

    if (IsKeyDown(KEY_F4))
      synth.params.noise_lvl += 0.5f * dt;

    if (synth.params.sub_lvl < 0.0f)
      synth.params.sub_lvl = 0.0f;

    if (synth.params.sub_lvl > 1.0f)
      synth.params.sub_lvl = 1.0f;

    if (synth.params.noise_lvl < 0.0f)
      synth.params.noise_lvl = 0.0f;

    if (synth.params.noise_lvl > 1.0f)
      synth.params.noise_lvl = 1.0f;

    // chorus stuff
    if (IsKeyPressed(KEY_SLASH))
      synth.params.chorus_on = !synth.params.chorus_on;

    if (IsKeyDown(KEY_F5))
      synth.params.chorus_mix -= 0.5f * dt;

    if (IsKeyDown(KEY_F6))
      synth.params.chorus_mix += 0.5f * dt;

    if (synth.params.chorus_mix < 0.0f)
      synth.params.chorus_mix = 0.0f;

    if (synth.params.chorus_mix > 1.0f)
      synth.params.chorus_mix = 1.0f;

    // delay stuff
    if (IsKeyPressed(KEY_PERIOD))
      synth.params.delay_on = !synth.params.delay_on;

    // F11 / F12: delay time
    if (IsKeyDown(KEY_KP_4))
      synth.params.delay_time -= 0.5f * dt;

    if (IsKeyDown(KEY_KP_5))
      synth.params.delay_time += 0.5f * dt;

    // Clamp delay time
    if (synth.params.delay_time < 0.05f)
      synth.params.delay_time = 0.05f;

    if (synth.params.delay_time > 1.9f)
      synth.params.delay_time = 1.9f;

    // ; / ': feedback
    if (IsKeyDown(KEY_SEMICOLON))
      synth.params.delay_feedback -= 0.5f * dt;

    if (IsKeyDown(KEY_APOSTROPHE))
      synth.params.delay_feedback += 0.5f * dt;

    if (synth.params.delay_feedback < 0.0f)
      synth.params.delay_feedback = 0.0f;

    if (synth.params.delay_feedback > 0.95f)
      synth.params.delay_feedback = 0.95f;

    // metronome stuff
    if (IsKeyPressed(KEY_K))
      synth.params.metro_on = !synth.params.metro_on;

    // bpm up down
    if (IsKeyDown(KEY_O))
      synth.params.bpm -= 30.0f * dt;

    if (IsKeyDown(KEY_P))
      synth.params.bpm += 30.0f * dt;

    // Clamp BPM: 40–240
    if (synth.params.bpm < 40.0f)
      synth.params.bpm = 40.0f;

    if (synth.params.bpm > 240.0f)
      synth.params.bpm = 240.0f;

    // 0 = select next track
    if (IsKeyPressed(KEY_ZERO)) {
      sel = (sel + 1) % syn::NUM_TRACKS;
    }

    // 9 = mute/unmute selected track
    if (IsKeyPressed(KEY_NINE)) {
      const bool muted = synth.track_mute[sel].load(std::memory_order_relaxed);

      synth.track_mute[sel].store(!muted, std::memory_order_relaxed);
    }

    // SPACE = toggle selected track
    if (IsKeyPressed(KEY_SPACE)) {
      if (seq_edit) {
        synth.seq_note[seq_cursor].store(-1, std::memory_order_relaxed);
        seq_cursor = (seq_cursor + 1) % 16;
      } else {
        synth.loop_toggle(sel);
      }
    }

    // A = clear selected track
    if (IsKeyPressed(KEY_A))
      synth.loop_clear(sel);

    // 4 = sequencer run/stop
    if (IsKeyPressed(KEY_FOUR)) {
      synth.seq_on.store(!synth.seq_on.load(std::memory_order_relaxed),
                         std::memory_order_relaxed);
    }

    // 8 = sequencer edit mode
    if (IsKeyPressed(KEY_EIGHT)) {
      seq_edit = !seq_edit;
    }

    const bool focused = IsWindowFocused();

    for (int k = 0; k < NUM_KEYS; ++k) {
      const bool down = focused && key_physically_down(KEYS[k].key);

      if (down && held_note[k] < 0) { // my own rising edge
        const int note = 60 + KEYS[k].semitone + 12 * octave;

        held_note[k] = note;
        synth.note_on(note);

        // record note into sequencer while editing
        if (seq_edit) {
          synth.seq_note[seq_cursor].store(note, std::memory_order_relaxed);

          seq_cursor = (seq_cursor + 1) % 16;
        }
      }

      if (!down && held_note[k] >= 0) { // my own falling edge
        synth.note_off(held_note[k]);
        held_note[k] = -1;
      }
    }

    // Waveform/HUD snapshots
    const int wave = synth.params.wave.load(std::memory_order_relaxed);
    const bool blep = synth.params.blep.load(std::memory_order_relaxed);

    const float pw = synth.params.pulse_width.load(std::memory_order_relaxed);
    const float lfo_amt = synth.params.lfo_amt.load(std::memory_order_relaxed);
    const int lfo_dest = synth.params.lfo_dest.load(std::memory_order_relaxed);

    const float sub_lvl = synth.params.sub_lvl.load(std::memory_order_relaxed);
    const float noise_lvl =
        synth.params.noise_lvl.load(std::memory_order_relaxed);

    const bool chorus_on =
        synth.params.chorus_on.load(std::memory_order_relaxed);
    const float chorus_mix =
        synth.params.chorus_mix.load(std::memory_order_relaxed);

    const float cutoff = synth.params.cutoff.load(std::memory_order_relaxed);
    const float q = synth.params.q.load(std::memory_order_relaxed);

    const bool delay_on = synth.params.delay_on.load(std::memory_order_relaxed);
    const float delay_time =
        synth.params.delay_time.load(std::memory_order_relaxed);
    const float delay_feedback =
        synth.params.delay_feedback.load(std::memory_order_relaxed);

    const float bpm = synth.params.bpm.load(std::memory_order_relaxed);
    const bool metro_on = synth.params.metro_on.load(std::memory_order_relaxed);
    const int ls = synth.loop_state_hud.load(std::memory_order_relaxed);
    const int lp = synth.loop_pending_hud.load(std::memory_order_relaxed);

    int track_status[syn::NUM_TRACKS];

    for (int t = 0; t < syn::NUM_TRACKS; ++t) {
      track_status[t] = synth.track_hud[t].load(std::memory_order_relaxed);
    }

    char track_strip[64] = "TRK: ";
    int offset = 5;

    for (int t = 0; t < syn::NUM_TRACKS; ++t) {

      const char symbol = track_status[t] == 0   ? '.'
                          : track_status[t] == 1 ? '#'
                          : track_status[t] == 2 ? 'M'
                                                 : 'R';

      offset +=
          snprintf(track_strip + offset, sizeof(track_strip) - offset, "%s%c%s",
                   t == sel ? "[" : " ", symbol, t == sel ? "]" : " ");
    }

    BeginDrawing();
    ClearBackground(BLACK);

    // Waveform
    if (wave == 0) {
      DrawText("1: Sine", 20, 20, 20, RAYWHITE);
    }

    if (wave == 1) {
      DrawText("2: Saw", 20, 20, 20, RAYWHITE);
    }

    if (wave == 2) {

      DrawText("3: Square", 20, 20, 20, RAYWHITE);

      DrawText(TextFormat("PW: %.0f%% (LEFT/RIGHT)", pw * 100), 20, 45, 20,
               RAYWHITE);
    }

    // Octave
    DrawText(TextFormat("OCT: %+d (UP/DOWN)", octave), 20, 70, 20, GRAY);

    // BLEP
    DrawText(blep ? "BLEP: ON (F8)" : "BLEP: OFF (F8)", 20, 95, 20, GRAY);

    // LFO
    DrawText(TextFormat("LFO->%s amt %.0f%% (L, [ ])",
                        lfo_dest == 0   ? "PITCH"
                        : lfo_dest == 1 ? "CUTOFF"
                                        : "PW",
                        lfo_amt * 100),
             20, 120, 20, GRAY);

    // Sub + noise
    DrawText(TextFormat("SUB %.0f%% (F1/F2)   NOISE %.0f%% (F3/F4)",
                        sub_lvl * 100, noise_lvl * 100),
             20, 145, 20, GRAY);

    // Chorus
    DrawText(TextFormat("CHORUS: %s  MIX: %.0f%% (F5/F6)",
                        chorus_on ? "ON" : "OFF", chorus_mix * 100),
             20, 170, 20, chorus_on ? GREEN : GRAY);

    // Cutoff
    DrawText(TextFormat("CUTOFF: %.0f Hz (- / =)", cutoff), 20, 195, 18,
             RAYWHITE);

    // Resonance
    const float res_percent = (1.6f - q) / 1.55f * 100.0f;

    DrawText(TextFormat("RESONANCE: %.0f%% (F9/F10)", res_percent), 20, 220, 18,
             RAYWHITE);

    DrawText(TextFormat("DELAY: %s  %.0fms  FB %.0f%% (. KP4/KP5 ;/')",
                        delay_on ? "ON" : "OFF", delay_time * 1000.0f,
                        delay_feedback * 100.0f),
             20, 245, 18, delay_on ? GREEN : GRAY);

    DrawText(TextFormat("METRO: %s  %d BPM (K, O/P)", metro_on ? "ON" : "OFF",
                        (int)(bpm + 0.5f)),
             20, 270, 18, metro_on ? GREEN : GRAY);

    // Sequencer HUD
    char seq_strip[96] = "SEQ: ";
    int seq_offset = 5;

    const int playhead = synth.seq_step_hud.load(std::memory_order_relaxed);

    const bool seq_running = synth.seq_on.load(std::memory_order_relaxed);

    for (int s = 0; s < 16; ++s) {
      const int note = synth.seq_note[s].load(std::memory_order_relaxed);

      char symbol = (note >= 0) ? '#' : '.';

      // Playhead takes priority over note/rest symbol
      if (s == playhead)
        symbol = '*';

      if (seq_edit && s == seq_cursor) {
        seq_offset += snprintf(seq_strip + seq_offset,
                               sizeof(seq_strip) - seq_offset, "[%c]", symbol);
      } else {
        seq_offset += snprintf(seq_strip + seq_offset,
                               sizeof(seq_strip) - seq_offset, "%c", symbol);
      }
    }

    DrawText(TextFormat("%s  %s  %s (4=RUN 8=EDIT)", seq_strip,
                        seq_running ? "RUN" : "STOP",
                        seq_edit ? "EDIT" : "PLAY"),
             20, 295, 18, seq_running ? GREEN : RAYWHITE);

    DrawText(track_strip, 20, 320, 18, RAYWHITE);

    const char *loop_text =
        lp == syn::LOOP_REC ? "LOOP: REC QUEUED (on the beat)"
        : (lp == syn::LOOP_DUB && ls == syn::LOOP_PLAY)
            ? "LOOP: PLAYING -> dub at loop top"
        : (lp == syn::LOOP_PLAY && ls == syn::LOOP_DUB)
            ? "LOOP: OVERDUB -> out at loop top"
        : ls == syn::LOOP_REC  ? "LOOP: REC [SPACE]=set  (A)=clear"
        : ls == syn::LOOP_PLAY ? "LOOP: PLAYING [SPACE]=dub"
        : ls == syn::LOOP_DUB  ? "LOOP: OVERDUB [SPACE]=done  (A)=clear"
                               : "LOOP: empty [SPACE]=rec";

    const Color loop_color = lp >= 0                ? YELLOW
                             : ls == syn::LOOP_REC  ? RED
                             : ls == syn::LOOP_PLAY ? GREEN
                             : ls == syn::LOOP_DUB  ? ORANGE
                                                    : GRAY;

    DrawText(loop_text, 20, 335, 18, loop_color);

    // metronome btn
    {
      const bool metro = synth.params.metro_on.load(std::memory_order_relaxed);

      if (ui_button(UI_BTN_METRO, {10, 390, 90, 30}, "METRO", metro)) {
        synth.params.metro_on.store(!metro, std::memory_order_relaxed);
      }
    }

    // BPM slider
    {
      float bpm_value = synth.params.bpm.load(std::memory_order_relaxed);

      DrawText("BPM", 120, 390, 16, RAYWHITE);

      if (ui_slider(UI_SLD_BPM, {165, 390, 220, 18}, 40.0f, 240.0f,
                    &bpm_value)) {
        synth.params.bpm.store(bpm_value, std::memory_order_relaxed);
      }

      DrawText(TextFormat("%.0f", bpm_value), 395, 390, 18, GREEN);
    }

    // loop level slider
    {
      float loop_value = synth.loop_lvl.load(std::memory_order_relaxed);
      DrawText("LOOP", 10, 435, 16, RAYWHITE);
      if (ui_slider(UI_SLD_LOOP, {65, 435, 220, 18}, 0.0f, 1.0f, &loop_value)) {
        synth.loop_lvl.store(loop_value, std::memory_order_relaxed);
      }

      DrawText(TextFormat("%.0f%%", loop_value * 100), 295, 435, 18, GREEN);
    }

    // track selection button
    {
      const int x = 10;
      const int y = 470;
      const int w = 65;
      const int h = 30;
      const int gap = 8;

      for (int t = 0; t < syn::NUM_TRACKS; ++t) {
        const float bx = (float)(x + t * (w + gap));
        if (ui_button(UI_BTN_TRK_0 + t, {bx, (float)y, (float)w, (float)h},
                      TextFormat("TRK %d", t + 1), sel == t)) {
          sel = t;
        }

        const bool mu = synth.track_mute[t].load(std::memory_order_relaxed);

        if (ui_button(UI_BTN_MUTE_0 + t,
                      {bx, (float)(y + h + 6), (float)w, 24.0f}, "MUTE", mu)) {
          synth.track_mute[t].store(!mu, std::memory_order_relaxed);
        }

        float lvl = synth.track_lvl[t].load(std::memory_order_relaxed);

        if (ui_slider(UI_SLD_LVL_0 + t,
                      {bx, (float)(y + h + 36), (float)w, 14.0f}, 0.0f, 1.5f,
                      &lvl)) {
          synth.track_lvl[t].store(lvl, std::memory_order_relaxed);
        }
      }
    }

    // Distortion controls
    {
      const bool dist = synth.params.dist_on.load(std::memory_order_relaxed);
      if (ui_button(UI_BTN_DIST, {270, 560, 100, 24}, "DIST", dist)) {
        synth.params.dist_on.store(!dist, std::memory_order_relaxed);
      }

      float drive = synth.params.drive.load(std::memory_order_relaxed);
      DrawText("DRIVE", 385, 560, 16, RAYWHITE);

      if (ui_slider(UI_SLD_DRIVE, {440, 560, 180, 18}, 1.0f, 8.0f, &drive)) {
        synth.params.drive.store(drive, std::memory_order_relaxed);
      }
      DrawText(TextFormat("%.2f", drive), 625, 560, 18, GREEN);
    }

    // sequencer btn
    {
      const bool running = synth.seq_on.load(std::memory_order_relaxed);
      if (ui_button(UI_BTN_SEQ_RUN, {10, 560, 110, 24}, "SEQ RUN", running)) {
        synth.seq_on.store(!running, std::memory_order_relaxed);
      }
      if (ui_button(UI_BTN_SEQ_EDIT, {135, 560, 110, 24}, "SEQ EDIT",
                    seq_edit)) {

        seq_edit = !seq_edit;
      }
    }

    // Compressor controls
    {
      const bool comp = synth.params.comp_on.load(std::memory_order_relaxed);
      if (ui_button(UI_BTN_COMP, {10, 600, 70, 24}, "COMP", comp)) {
        synth.params.comp_on.store(!comp, std::memory_order_relaxed);
      }

      float th = synth.params.comp_thresh.load(std::memory_order_relaxed);
      DrawText("TH", 90, 604, 14, RAYWHITE);
      if (ui_slider(UI_SLD_CTH, {115, 600, 120, 18}, 0.1f, 1.0f, &th)) {
        synth.params.comp_thresh.store(th, std::memory_order_relaxed);
      }

      float ra = synth.params.comp_ratio.load(std::memory_order_relaxed);
      DrawText("RAT", 245, 604, 14, RAYWHITE);
      if (ui_slider(UI_SLD_CRA, {280, 600, 120, 18}, 1.0f, 10.0f, &ra)) {
        synth.params.comp_ratio.store(ra, std::memory_order_relaxed);
      }

      // gain-reduction meter (read-only — audio thread writes, we just draw)
      const float gr = synth.comp_gr_hud.load(std::memory_order_relaxed);
      DrawText("GR", 410, 604, 14, RAYWHITE);
      DrawRectangle(435, 600, 180, 18, DARKGRAY);
      DrawRectangle(435, 600, (int)(180.0f * (1.0f - gr)), 18, ORANGE);
      DrawRectangleLines(435, 600, 180, 18, RAYWHITE);
    }

    // Reverb controls
    {
      const bool verb = synth.params.reverb_on.load(std::memory_order_relaxed);
      if (ui_button(UI_BTN_VERB, {10, 640, 70, 24}, "VERB", verb)) {
        synth.params.reverb_on.store(!verb, std::memory_order_relaxed);
      }

      // MIX
      float mix = synth.params.reverb_mix.load(std::memory_order_relaxed);
      DrawText("MIX", 90, 644, 14, RAYWHITE);

      if (ui_slider(UI_SLD_VMIX, {125, 640, 100, 18}, 0.0f, 1.0f, &mix)) {
        synth.params.reverb_mix.store(mix, std::memory_order_relaxed);
      }

      DrawText(TextFormat("%.0f%%", mix * 100), 230, 644, 16, GREEN);

      // SIZE
      float size = synth.params.reverb_size.load(std::memory_order_relaxed);
      DrawText("SIZE", 280, 644, 14, RAYWHITE);

      if (ui_slider(UI_SLD_VSIZE, {320, 640, 100, 18}, 0.2f, 0.98f, &size)) {
        synth.params.reverb_size.store(size, std::memory_order_relaxed);
      }

      DrawText(TextFormat("%.2f", size), 425, 644, 16, GREEN);

      // DAMP
      float damp = synth.params.reverb_damp.load(std::memory_order_relaxed);

      DrawText("DAMP", 475, 644, 14, RAYWHITE);

      if (ui_slider(UI_SLD_VDAMP, {520, 640, 100, 18}, 0.0f, 0.95f, &damp)) {
        synth.params.reverb_damp.store(damp, std::memory_order_relaxed);
      }

      DrawText(TextFormat("%.2f", damp), 625, 644, 16, GREEN);
    }

    EndDrawing();
  }

  UnloadAudioStream(stream);
  CloseAudioDevice();
  CloseWindow();

  return 0;
}
