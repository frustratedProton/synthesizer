#include "core/synth.hpp"
#include "raylib.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>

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

#ifdef _WIN32
#include <direct.h>
static void ensure_patch_dir() { _mkdir("patches"); }
#else
#include <sys/stat.h>
static void ensure_patch_dir() { mkdir("patches", 0755); }
#endif

// step to the prev/next .txt in patches/ (dir = -1 or +1)
static void patch_step(char *name, int cap, int dir) {
  FilePathList fl = LoadDirectoryFilesEx("patches", ".txt", false);
  if (fl.count == 0) {
    UnloadDirectoryFiles(fl);
    return;
  }
  int cur = -1;
  for (unsigned int i = 0; i < fl.count; ++i) {
    if (strcmp(GetFileNameWithoutExt(fl.paths[i]), name) == 0) {
      cur = (int)i;
      break;
    }
  }
  const int next = (cur < 0) ? 0 : (cur + (int)fl.count + dir) % (int)fl.count;
  snprintf(name, cap, "%s", GetFileNameWithoutExt(fl.paths[next]));
  UnloadDirectoryFiles(fl);
}

constexpr int SAMPLE_SIZE = 32;
constexpr int CHANNELS = 2; // stereo audio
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

static float k_to_time(float k) {
  return -1.0f / (syn::SAMPLE_RATE * logf(1.0f - k));
}

static float time_to_k(float seconds) {
  return 1.0f - expf(-1.0f / (syn::SAMPLE_RATE * seconds));
}

static float exp_map(float t, float lo, float hi) {
  return lo * powf(hi / lo, t);
}

static float exp_unmap(float s, float lo, float hi) {
  return logf(s / lo) / logf(hi / lo);
}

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

  UI_SLD_ATT,
  UI_SLD_DEC,
  UI_SLD_SUS,
  UI_SLD_REL,

  UI_BTN_SAVE,
  UI_BTN_LOAD,

  UI_TXT_NAME,
  UI_BTN_PREV,
  UI_BTN_NEXT,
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

struct Layout {
  float x = 10.0f, y = 0.0f;
  static constexpr float GAP = 10.0f;
  static constexpr float ROW_H = 24.0f;
  static constexpr float ROW_GAP = 8.0f;

  void begin(float start_y) {
    x = 10.0f;
    y = start_y;
  }

  Rectangle item(float w, float h = ROW_H) {
    Rectangle r = {x, y + (ROW_H - h) * 0.5f, w, h};
    x += w + GAP;
    return r;
  }

  void label(const char *s, Color c = RAYWHITE) {
    DrawText(s, (int)x, (int)(y + (ROW_H - 14) * 0.5f), 14, c);
    x += MeasureText(s, 14) + GAP;
  }

  void value(const char *s, Color c = GREEN, float w = 64.0f) {
    DrawText(s, (int)x, (int)(y + (ROW_H - 14) * 0.5f), 14, c);
    x += w;
  }

  void row() {
    x = 10.0f;
    y += ROW_H + ROW_GAP;
  }

  void section(const char *title) {
    x = 10.0f;
    y += 6.0f;
    DrawLine(10, (int)y, 870, (int)y, DARKGRAY);
    DrawText(title, 14, (int)y + 5, 12, GRAY);
    y += 24.0f;
  }
};

static int ui_focus = -1;

static void ui_textbox(int id, Rectangle r, char *buf, int cap) {
  Vector2 mouse = GetMousePosition();
  const bool hovered = CheckCollisionPointRec(mouse, r);

  if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
    if (hovered)
      ui_focus = id;
    else if (ui_focus == id)
      ui_focus = -1;
  }

  const bool focused_box = (ui_focus == id);

  if (focused_box) {
    int c{};
    while ((c = GetCharPressed()) != 0) {
      const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                      (c >= '0' && c <= '9') || c == '-' || c == '_';
      const int len = (int)strlen(buf);
      if (ok && len < cap - 1) {
        buf[len] = (char)c;
        buf[len + 1] = 0;
      }
    }
    if (IsKeyPressed(KEY_BACKSPACE)) {
      const int len = (int)strlen(buf);
      if (len > 0)
        buf[len - 1] = 0;
    }
    if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_ESCAPE))
      ui_focus = -1;
  }

  DrawRectangleRec(r, focused_box ? Color{40, 40, 60, 255} : DARKGRAY);
  DrawRectangleLinesEx(r, 1, focused_box ? GREEN : RAYWHITE);
  DrawText(buf, (int)r.x + 6, (int)(r.y + (r.height - 14) / 2), 14, RAYWHITE);

  if (focused_box && ((int)(GetTime() * 2) & 1)) // blinking caret
    DrawText("_", (int)(r.x + 8 + MeasureText(buf, 14)),
             (int)(r.y + (r.height - 14) / 2), 14, GREEN);
}

static void save_patch(const char *path) {
  FILE *f = fopen(path, "w");
  if (!f)
    return;

  fprintf(f, "SYNTHPATCH 1\n");

  auto &p = synth.params;
  fprintf(f, "wave %d\n", p.wave.load(std::memory_order_relaxed));
  fprintf(f, "blep %d\n", (int)p.blep.load(std::memory_order_relaxed));
  fprintf(f, "pulse_width %.6g\n",
          p.pulse_width.load(std::memory_order_relaxed));
  fprintf(f, "attack_k %.6g\n", p.attack_k.load(std::memory_order_relaxed));
  fprintf(f, "decay_k %.6g\n", p.decay_k.load(std::memory_order_relaxed));
  fprintf(f, "sustain %.6g\n", p.sustain.load(std::memory_order_relaxed));
  fprintf(f, "release_k %.6g\n", p.release_k.load(std::memory_order_relaxed));
  fprintf(f, "cutoff %.6g\n", p.cutoff.load(std::memory_order_relaxed));
  fprintf(f, "q %.6g\n", p.q.load(std::memory_order_relaxed));
  fprintf(f, "filter_on %d\n",
          (int)p.filter_on.load(std::memory_order_relaxed));
  fprintf(f, "env_amount %.6g\n", p.env_amount.load(std::memory_order_relaxed));
  fprintf(f, "lfo_rate %.6g\n", p.lfo_rate.load(std::memory_order_relaxed));
  fprintf(f, "lfo_amt %.6g\n", p.lfo_amt.load(std::memory_order_relaxed));
  fprintf(f, "lfo_dest %d\n", p.lfo_dest.load(std::memory_order_relaxed));
  fprintf(f, "sub_lvl %.6g\n", p.sub_lvl.load(std::memory_order_relaxed));
  fprintf(f, "noise_lvl %.6g\n", p.noise_lvl.load(std::memory_order_relaxed));
  fprintf(f, "chorus_on %d\n",
          (int)p.chorus_on.load(std::memory_order_relaxed));
  fprintf(f, "chorus_mix %.6g\n", p.chorus_mix.load(std::memory_order_relaxed));
  fprintf(f, "delay_on %d\n", (int)p.delay_on.load(std::memory_order_relaxed));
  fprintf(f, "delay_time %.6g\n", p.delay_time.load(std::memory_order_relaxed));
  fprintf(f, "delay_feedback %.6g\n",
          p.delay_feedback.load(std::memory_order_relaxed));
  fprintf(f, "delay_mix %.6g\n", p.delay_mix.load(std::memory_order_relaxed));
  fprintf(f, "bpm %.6g\n", p.bpm.load(std::memory_order_relaxed));
  fprintf(f, "dist_on %d\n", (int)p.dist_on.load(std::memory_order_relaxed));
  fprintf(f, "drive %.6g\n", p.drive.load(std::memory_order_relaxed));
  fprintf(f, "comp_on %d\n", (int)p.comp_on.load(std::memory_order_relaxed));
  fprintf(f, "comp_thresh %.6g\n",
          p.comp_thresh.load(std::memory_order_relaxed));
  fprintf(f, "comp_ratio %.6g\n", p.comp_ratio.load(std::memory_order_relaxed));
  fprintf(f, "reverb_on %d\n",
          (int)p.reverb_on.load(std::memory_order_relaxed));
  fprintf(f, "reverb_mix %.6g\n", p.reverb_mix.load(std::memory_order_relaxed));
  fprintf(f, "reverb_size %.6g\n",
          p.reverb_size.load(std::memory_order_relaxed));
  fprintf(f, "reverb_damp %.6g\n",
          p.reverb_damp.load(std::memory_order_relaxed));
  fprintf(f, "master %.6g\n", p.master.load(std::memory_order_relaxed));

  for (int s = 0; s < 16; ++s)
    fprintf(f, "seq%d %d\n", s,
            synth.seq_note[s].load(std::memory_order_relaxed));

  fclose(f);
}

static bool load_patch(const char *path) {
  FILE *f = fopen(path, "r");
  if (!f)
    return false; // no file = no-op, never a crash

  char key[64];
  int ver = 0;
  if (fscanf(f, "%63s %d", key, &ver) != 2 || strcmp(key, "SYNTHPATCH") != 0) {
    fclose(f);
    return false; // not our file
  }

  auto &p = synth.params;
  float v;

  while (fscanf(f, "%63s %f", key, &v) == 2) {
    const int iv = (int)v;

    if (!strcmp(key, "wave"))
      p.wave.store(iv, std::memory_order_relaxed);
    else if (!strcmp(key, "blep"))
      p.blep.store(iv != 0, std::memory_order_relaxed);
    else if (!strcmp(key, "pulse_width"))
      p.pulse_width.store(v, std::memory_order_relaxed);
    else if (!strcmp(key, "attack_k"))
      p.attack_k.store(v, std::memory_order_relaxed);
    else if (!strcmp(key, "decay_k"))
      p.decay_k.store(v, std::memory_order_relaxed);
    else if (!strcmp(key, "sustain"))
      p.sustain.store(v, std::memory_order_relaxed);
    else if (!strcmp(key, "release_k"))
      p.release_k.store(v, std::memory_order_relaxed);
    else if (!strcmp(key, "cutoff"))
      p.cutoff.store(v, std::memory_order_relaxed);
    else if (!strcmp(key, "q"))
      p.q.store(v, std::memory_order_relaxed);
    else if (!strcmp(key, "filter_on"))
      p.filter_on.store(iv != 0, std::memory_order_relaxed);
    else if (!strcmp(key, "env_amount"))
      p.env_amount.store(v, std::memory_order_relaxed);
    else if (!strcmp(key, "lfo_rate"))
      p.lfo_rate.store(v, std::memory_order_relaxed);
    else if (!strcmp(key, "lfo_amt"))
      p.lfo_amt.store(v, std::memory_order_relaxed);
    else if (!strcmp(key, "lfo_dest"))
      p.lfo_dest.store(iv, std::memory_order_relaxed);
    else if (!strcmp(key, "sub_lvl"))
      p.sub_lvl.store(v, std::memory_order_relaxed);
    else if (!strcmp(key, "noise_lvl"))
      p.noise_lvl.store(v, std::memory_order_relaxed);
    else if (!strcmp(key, "chorus_on"))
      p.chorus_on.store(iv != 0, std::memory_order_relaxed);
    else if (!strcmp(key, "chorus_mix"))
      p.chorus_mix.store(v, std::memory_order_relaxed);
    else if (!strcmp(key, "delay_on"))
      p.delay_on.store(iv != 0, std::memory_order_relaxed);
    else if (!strcmp(key, "delay_time"))
      p.delay_time.store(v, std::memory_order_relaxed);
    else if (!strcmp(key, "delay_feedback"))
      p.delay_feedback.store(v, std::memory_order_relaxed);
    else if (!strcmp(key, "delay_mix"))
      p.delay_mix.store(v, std::memory_order_relaxed);
    else if (!strcmp(key, "bpm"))
      p.bpm.store(v, std::memory_order_relaxed);
    else if (!strcmp(key, "dist_on"))
      p.dist_on.store(iv != 0, std::memory_order_relaxed);
    else if (!strcmp(key, "drive"))
      p.drive.store(v, std::memory_order_relaxed);
    else if (!strcmp(key, "comp_on"))
      p.comp_on.store(iv != 0, std::memory_order_relaxed);
    else if (!strcmp(key, "comp_thresh"))
      p.comp_thresh.store(v, std::memory_order_relaxed);
    else if (!strcmp(key, "comp_ratio"))
      p.comp_ratio.store(v, std::memory_order_relaxed);
    else if (!strcmp(key, "reverb_on"))
      p.reverb_on.store(iv != 0, std::memory_order_relaxed);
    else if (!strcmp(key, "reverb_mix"))
      p.reverb_mix.store(v, std::memory_order_relaxed);
    else if (!strcmp(key, "reverb_size"))
      p.reverb_size.store(v, std::memory_order_relaxed);
    else if (!strcmp(key, "reverb_damp"))
      p.reverb_damp.store(v, std::memory_order_relaxed);
    else if (!strcmp(key, "master"))
      p.master.store(v, std::memory_order_relaxed);
    else if (!strncmp(key, "seq", 3)) {
      const int s = atoi(key + 3);
      if (s >= 0 && s < 16)
        synth.seq_note[s].store(iv, std::memory_order_relaxed);
    }
    // unknown key: silently skipped — future patches load in old builds
  }

  fclose(f);
  return true;
}

static void reseed_adsr(float &att_t, float &dec_t, float &sus_v,
                        float &rel_t) {
  att_t = std::clamp(exp_unmap(k_to_time(synth.params.attack_k.load(
                                   std::memory_order_relaxed)),
                               0.001f, 2.0f),
                     0.0f, 1.0f);
  dec_t = std::clamp(
      exp_unmap(k_to_time(synth.params.decay_k.load(std::memory_order_relaxed)),
                0.010f, 3.0f),
      0.0f, 1.0f);
  sus_v = std::clamp(synth.params.sustain.load(std::memory_order_relaxed), 0.0f,
                     1.0f);
  rel_t = std::clamp(exp_unmap(k_to_time(synth.params.release_k.load(
                                   std::memory_order_relaxed)),
                               0.010f, 5.0f),
                     0.0f, 1.0f);
}

int main() {
  char patch_name[32] = "init";

  int octave = 0;
  int sel = 0;

  // sequence ui stuff
  bool seq_edit = false;
  int seq_cursor = 0;

  // values are from older envelope defaults
  float att_t = exp_unmap(0.0045f, 0.001f, 2.0f);
  float dec_t = exp_unmap(0.045f, 0.010f, 3.0f);
  float sus_v = 0.6f;
  float rel_t = exp_unmap(0.113f, 0.010f, 5.0f);

  int held_note[NUM_KEYS];

  for (int k = 0; k < NUM_KEYS; ++k) {
    held_note[k] = -1;
  }

  InitWindow(880, 900, "SYNTH");
  SetTargetFPS(60);

  InitAudioDevice();
  SetAudioStreamBufferSizeDefault(BUFFER_SIZE);

  AudioStream stream = LoadAudioStream(syn::SAMPLE_RATE, SAMPLE_SIZE, CHANNELS);

  // Register audio callback
  SetAudioStreamCallback(stream, audio_callback);

  PlayAudioStream(stream);

  while (!WindowShouldClose()) {
    const bool typing = (ui_focus != -1);
    const float dt = GetFrameTime();

    if (!typing) {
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
        const bool muted =
            synth.track_mute[sel].load(std::memory_order_relaxed);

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
    }

    const bool focused = IsWindowFocused();

    for (int k = 0; k < NUM_KEYS; ++k) {
      const bool down = focused && !typing && key_physically_down(KEYS[k].key);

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

    Layout L;
    L.begin(360);

    L.section("TRANSPORT");

    {
      const bool metro = synth.params.metro_on.load(std::memory_order_relaxed);

      if (ui_button(UI_BTN_METRO, L.item(80), "METRO", metro)) {
        synth.params.metro_on.store(!metro, std::memory_order_relaxed);
      }

      float bpm_value = synth.params.bpm.load(std::memory_order_relaxed);

      L.label("BPM");

      if (ui_slider(UI_SLD_BPM, L.item(150, 18), 40.0f, 240.0f, &bpm_value)) {
        synth.params.bpm.store(bpm_value, std::memory_order_relaxed);
      }

      L.value(TextFormat("%.0f", bpm_value), GREEN, 45);

      L.label("LOOP");

      float loop_value = synth.loop_lvl.load(std::memory_order_relaxed);

      if (ui_slider(UI_SLD_LOOP, L.item(150, 18), 0.0f, 1.0f, &loop_value)) {
        synth.loop_lvl.store(loop_value, std::memory_order_relaxed);
      }

      L.value(TextFormat("%.0f%%", loop_value * 100), GREEN, 48);
    }

    L.row();

    L.section("TRACKS");

    // Track selection row
    for (int t = 0; t < syn::NUM_TRACKS; ++t) {

      const bool selected = sel == t;

      if (ui_button(UI_BTN_TRK_0 + t, L.item(200), TextFormat("TRK %d", t + 1),
                    selected)) {
        sel = t;
      }
    }

    L.row();

    // Mute row
    for (int t = 0; t < syn::NUM_TRACKS; ++t) {

      const bool muted = synth.track_mute[t].load(std::memory_order_relaxed);

      if (ui_button(UI_BTN_MUTE_0 + t, L.item(200), "MUTE", muted)) {
        synth.track_mute[t].store(!muted, std::memory_order_relaxed);
      }
    }

    L.row();

    // Level faders row
    for (int t = 0; t < syn::NUM_TRACKS; ++t) {

      float lvl = synth.track_lvl[t].load(std::memory_order_relaxed);

      if (ui_slider(UI_SLD_LVL_0 + t, L.item(200, 18), 0.0f, 1.5f, &lvl)) {
        synth.track_lvl[t].store(lvl, std::memory_order_relaxed);
      }
    }

    L.row();

    L.section("SEQ");

    {
      const bool running = synth.seq_on.load(std::memory_order_relaxed);

      if (ui_button(UI_BTN_SEQ_RUN, L.item(110), "SEQ RUN", running)) {
        synth.seq_on.store(!running, std::memory_order_relaxed);
      }

      if (ui_button(UI_BTN_SEQ_EDIT, L.item(110), "SEQ EDIT", seq_edit)) {
        seq_edit = !seq_edit;
      }
    }

    L.row();

    L.section("FX");

    // DIST + DRIVE
    {
      const bool dist = synth.params.dist_on.load(std::memory_order_relaxed);

      if (ui_button(UI_BTN_DIST, L.item(70), "DIST", dist)) {
        synth.params.dist_on.store(!dist, std::memory_order_relaxed);
      }

      float drive = synth.params.drive.load(std::memory_order_relaxed);

      L.label("DRIVE");

      if (ui_slider(UI_SLD_DRIVE, L.item(160, 18), 1.0f, 8.0f, &drive)) {
        synth.params.drive.store(drive, std::memory_order_relaxed);
      }

      L.value(TextFormat("%.2f", drive), GREEN, 50);
    }

    L.row();

    // COMPRESSOR
    {
      const bool comp = synth.params.comp_on.load(std::memory_order_relaxed);

      if (ui_button(UI_BTN_COMP, L.item(70), "COMP", comp)) {
        synth.params.comp_on.store(!comp, std::memory_order_relaxed);
      }

      float th = synth.params.comp_thresh.load(std::memory_order_relaxed);

      L.label("TH");

      if (ui_slider(UI_SLD_CTH, L.item(120, 18), 0.1f, 1.0f, &th)) {
        synth.params.comp_thresh.store(th, std::memory_order_relaxed);
      }

      float ra = synth.params.comp_ratio.load(std::memory_order_relaxed);

      L.label("RAT");

      if (ui_slider(UI_SLD_CRA, L.item(120, 18), 1.0f, 10.0f, &ra)) {
        synth.params.comp_ratio.store(ra, std::memory_order_relaxed);
      }

      const float gr = synth.comp_gr_hud.load(std::memory_order_relaxed);

      L.label("GR");

      Rectangle m = L.item(180, 18);

      DrawRectangleRec(m, DARKGRAY);

      DrawRectangle((int)m.x, (int)m.y, (int)(m.width * (1.0f - gr)),
                    (int)m.height, ORANGE);

      DrawRectangleLinesEx(m, 1, RAYWHITE);
    }

    L.row();

    // REVERB
    {
      const bool verb = synth.params.reverb_on.load(std::memory_order_relaxed);

      if (ui_button(UI_BTN_VERB, L.item(70), "VERB", verb)) {
        synth.params.reverb_on.store(!verb, std::memory_order_relaxed);
      }

      float mix = synth.params.reverb_mix.load(std::memory_order_relaxed);

      L.label("MIX");

      if (ui_slider(UI_SLD_VMIX, L.item(100, 18), 0.0f, 1.0f, &mix)) {
        synth.params.reverb_mix.store(mix, std::memory_order_relaxed);
      }

      L.value(TextFormat("%.0f%%", mix * 100), GREEN, 45);

      float size = synth.params.reverb_size.load(std::memory_order_relaxed);

      L.label("SIZE");

      if (ui_slider(UI_SLD_VSIZE, L.item(100, 18), 0.2f, 0.98f, &size)) {
        synth.params.reverb_size.store(size, std::memory_order_relaxed);
      }

      L.value(TextFormat("%.2f", size), GREEN, 45);

      float damp = synth.params.reverb_damp.load(std::memory_order_relaxed);

      L.label("DAMP");

      if (ui_slider(UI_SLD_VDAMP, L.item(100, 18), 0.0f, 0.95f, &damp)) {
        synth.params.reverb_damp.store(damp, std::memory_order_relaxed);
      }

      L.value(TextFormat("%.2f", damp), GREEN, 45);
    }

    L.row();

    L.section("ENVELOPE");

    {
      // ATTACK
      L.label("ATT");

      if (ui_slider(UI_SLD_ATT, L.item(90, 18), 0.0f, 1.0f, &att_t)) {
        synth.params.attack_k.store(time_to_k(exp_map(att_t, 0.001f, 2.0f)),
                                    std::memory_order_relaxed);
      }

      const float as = exp_map(att_t, 0.001f, 2.0f);

      L.value(TextFormat("%.0fms", as * 1000), GREEN, 58);

      // DECAY
      L.label("DEC");

      if (ui_slider(UI_SLD_DEC, L.item(90, 18), 0.0f, 1.0f, &dec_t)) {
        synth.params.decay_k.store(time_to_k(exp_map(dec_t, 0.010f, 3.0f)),
                                   std::memory_order_relaxed);
      }

      const float ds = exp_map(dec_t, 0.010f, 3.0f);

      L.value(TextFormat("%.0fms", ds * 1000), GREEN, 58);

      // SUSTAIN
      L.label("SUS");

      if (ui_slider(UI_SLD_SUS, L.item(70, 18), 0.0f, 1.0f, &sus_v)) {
        synth.params.sustain.store(sus_v, std::memory_order_relaxed);
      }

      L.value(TextFormat("%.0f%%", sus_v * 100), GREEN, 58);

      // RELEASE
      L.label("REL");

      if (ui_slider(UI_SLD_REL, L.item(90, 18), 0.0f, 1.0f, &rel_t)) {
        synth.params.release_k.store(time_to_k(exp_map(rel_t, 0.010f, 5.0f)),
                                     std::memory_order_relaxed);
      }

      const float rs = exp_map(rel_t, 0.010f, 5.0f);

      L.value(TextFormat("%.0fms", rs * 1000), GREEN, 58);
    }

    L.row();

    L.section("PATCH");
    {
      ui_textbox(UI_TXT_NAME, L.item(200), patch_name, sizeof(patch_name));

      if (ui_button(UI_BTN_SAVE, L.item(80), "SAVE", false)) {
        if (patch_name[0] != 0) { // empty name = no-op
          ensure_patch_dir();
          save_patch(TextFormat("patches/%s.txt", patch_name));
        }
      }

      if (ui_button(UI_BTN_LOAD, L.item(80), "LOAD", false)) {
        if (load_patch(TextFormat("patches/%s.txt", patch_name)))
          reseed_adsr(att_t, dec_t, sus_v, rel_t);
      }

      if (ui_button(UI_BTN_PREV, L.item(50), "<", false)) {
        patch_step(patch_name, sizeof(patch_name), -1);
        if (load_patch(TextFormat("patches/%s.txt", patch_name)))
          reseed_adsr(att_t, dec_t, sus_v, rel_t);
      }

      if (ui_button(UI_BTN_NEXT, L.item(50), ">", false)) {
        patch_step(patch_name, sizeof(patch_name), +1);
        if (load_patch(TextFormat("patches/%s.txt", patch_name)))
          reseed_adsr(att_t, dec_t, sus_v, rel_t);
      }
    }

    EndDrawing();
  }

  UnloadAudioStream(stream);
  CloseAudioDevice();
  CloseWindow();

  return 0;
}
