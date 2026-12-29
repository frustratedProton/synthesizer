#include "core/synth.hpp"
#include "patch_io.hpp"
#include "raylib.h"
#include "ui.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>

#ifdef _WIN32
extern "C" __declspec(dllimport) short __stdcall GetAsyncKeyState(int vKey);

static bool key_physically_down(int rl_key) {
  const int vk = (rl_key == KEY_COMMA) ? 0xBC : rl_key;
  return (GetAsyncKeyState(vk) & 0x8000) != 0;
}
#else
static bool key_physically_down(int rl_key) { return IsKeyDown(rl_key); }
#endif

static syn::Synth synth;

constexpr int SAMPLE_SIZE = 32;
constexpr int CHANNELS = 2;
constexpr int BUFFER_SIZE = 256;

struct KeyNote {
  int key;
  int semitone;
};

constexpr KeyNote KEYS[] = {
    {KEY_Z, 0},      {KEY_S, 1},    {KEY_X, 2},    {KEY_D, 3},
    {KEY_C, 4},      {KEY_V, 5},    {KEY_G, 6},    {KEY_B, 7},
    {KEY_H, 8},      {KEY_N, 9},    {KEY_J, 10},   {KEY_M, 11},
    {KEY_COMMA, 12}, {KEY_Q, 12},   {KEY_TWO, 13}, {KEY_W, 14},
    {KEY_THREE, 15}, {KEY_E, 16},   {KEY_R, 17},   {KEY_FIVE, 18},
    {KEY_T, 19},     {KEY_SIX, 20}, {KEY_Y, 21},   {KEY_SEVEN, 22},
    {KEY_U, 23},     {KEY_I, 24},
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

static void audio_callback(void *buffer, unsigned int frames) {
  synth.process((float *)buffer, (int)frames);
}

enum {
  UI_BTN_METRO = 0,
  UI_SLD_BPM,
  UI_SLD_LOOP,
  UI_BTN_LOOPRUN,

  UI_BTN_TRK_0,
  UI_BTN_TRK_1,
  UI_BTN_TRK_2,
  UI_BTN_TRK_3,

  UI_BTN_MUTE_0,
  UI_BTN_MUTE_1,
  UI_BTN_MUTE_2,
  UI_BTN_MUTE_3,

  UI_BTN_CLR_0,
  UI_BTN_CLR_1,
  UI_BTN_CLR_2,
  UI_BTN_CLR_3,

  UI_BTN_SEQ_RUN,
  UI_BTN_SEQ_EDIT,
  UI_SLD_GATE,

  UI_BTN_ARP,
  UI_BTN_ARPMODE,
  UI_BTN_ARPOCT,
  UI_BTN_ARPDIV,

  UI_SLD_LVL_0,
  UI_SLD_LVL_1,
  UI_SLD_LVL_2,
  UI_SLD_LVL_3,

  UI_SLD_PAN_0,
  UI_SLD_PAN_1,
  UI_SLD_PAN_2,
  UI_SLD_PAN_3,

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

  UI_BTN_WAVE_0,
  UI_BTN_WAVE_1,
  UI_BTN_WAVE_2,
  UI_BTN_BLEP,
  UI_SLD_PW,
  UI_SLD_SUB,
  UI_SLD_NOISE,

  UI_BTN_FILT,
  UI_SLD_CUT,
  UI_SLD_RES,
  UI_SLD_ENVAMT,

  UI_BTN_LFODEST,
  UI_SLD_LFORATE,
  UI_SLD_LFOAMT,

  UI_BTN_CHOR,
  UI_SLD_CHMIX,

  UI_BTN_DELAY,
  UI_SLD_DTIME,
  UI_SLD_DFB,
  UI_SLD_DMIX,
  UI_BTN_PONG,

  UI_SLD_MASTER,
};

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

constexpr float VB_Y = 66.0f;
constexpr float VB_BTN_Y = VB_Y + 30.0f;
constexpr float VB_FY = VB_Y + 62.0f;
constexpr float VB_FH = 130.0f;
constexpr float VB_FW = 34.0f;
constexpr float RACK_Y = 300.0f;

static void vband_bar(float x, float w, const char *title) {
  DrawRectangle((int)x, (int)VB_Y, (int)w, 22, J_RED);
  DrawText(title, (int)x + 8, (int)VB_Y + 4, 14, J_TEXT);
}

static bool vfader(int id, float x, const char *name, float lo, float hi,
                   float *v) {
  const bool ch = ui_vslider(id, {x, VB_FY, VB_FW, VB_FH}, lo, hi, v);
  const int tw = MeasureText(name, 10);
  DrawText(name, (int)(x + VB_FW / 2 - tw * 0.5), (int)(VB_FY + VB_FH + 8), 10,
           J_TEXT);
  return ch;
}

static void vval(float x, const char *s) {
  const int tw = MeasureText(s, 10);
  DrawText(s, (int)(x + VB_FW / 2 - tw * 0.5), (int)(VB_FY + VB_FH + 22), 10,
           J_LED);
}

static bool hfader(int id, Rectangle r, float lo, float hi, float *v,
                   const char *name) {
  const bool ch = ui_slider(id, r, lo, hi, v);
  const int tw = MeasureText(name, 10);
  DrawText(name, (int)(r.x + r.width / 2 - tw * 0.5), (int)(r.y + r.height + 7),
           10, J_TEXT);
  return ch;
}

static void draw_voice_band(float &att_t, float &dec_t, float &sus_v,
                            float &rel_t) {

  // LFO STUFF
  vband_bar(10, 140, "LFO");
  {
    const int ld = synth.params.lfo_dest.load(std::memory_order_relaxed);
    const char *dn = ld == 0 ? "PITCH" : ld == 1 ? "CUT" : "PW";
    if (ui_button(UI_BTN_LFODEST, {18, VB_BTN_Y, 80, 24}, dn, true))
      synth.params.lfo_dest.store((ld + 1) % 3, std::memory_order_relaxed);

    const float lr = synth.params.lfo_rate.load(std::memory_order_relaxed);
    float lt = exp_unmap(lr, 0.1f, 20.0f);
    if (vfader(UI_SLD_LFORATE, 30, "RATE", 0.0f, 1.0f, &lt))
      synth.params.lfo_rate.store(exp_map(lt, 0.1f, 20.0f),
                                  std::memory_order_relaxed);
    vval(30, TextFormat("%.1f", exp_map(lt, 0.1f, 20.0f)));

    float la = synth.params.lfo_amt.load(std::memory_order_relaxed);
    if (vfader(UI_SLD_LFOAMT, 88, "AMT", 0.0f, 1.0f, &la))
      synth.params.lfo_amt.store(la, std::memory_order_relaxed);
    vval(88, TextFormat("%.0f", la * 100));
  }

  // DCO stuff
  vband_bar(164, 230, "DCO");
  {
    const int wv = synth.params.wave.load(std::memory_order_relaxed);
    if (ui_button(UI_BTN_WAVE_1, {168, VB_BTN_Y, 50, 24}, "SAW", wv == 1))
      synth.params.wave.store(1, std::memory_order_relaxed);
    if (ui_button(UI_BTN_WAVE_2, {222, VB_BTN_Y, 50, 24}, "SQR", wv == 2))
      synth.params.wave.store(2, std::memory_order_relaxed);
    if (ui_button(UI_BTN_WAVE_0, {276, VB_BTN_Y, 50, 24}, "SIN", wv == 0))
      synth.params.wave.store(0, std::memory_order_relaxed);

    const bool bl = synth.params.blep.load(std::memory_order_relaxed);
    if (ui_button(UI_BTN_BLEP, {330, VB_BTN_Y, 50, 24}, "BLEP", bl))
      synth.params.blep.store(!bl, std::memory_order_relaxed);

    float pw = synth.params.pulse_width.load(std::memory_order_relaxed);
    if (vfader(UI_SLD_PW, 196, "PW", 0.05f, 0.95f, &pw))
      synth.params.pulse_width.store(pw, std::memory_order_relaxed);
    vval(196, TextFormat("%.0f", pw * 100));

    float sub = synth.params.sub_lvl.load(std::memory_order_relaxed);
    if (vfader(UI_SLD_SUB, 252, "SUB", 0.0f, 1.0f, &sub))
      synth.params.sub_lvl.store(sub, std::memory_order_relaxed);
    vval(252, TextFormat("%.0f", sub * 100));

    float noi = synth.params.noise_lvl.load(std::memory_order_relaxed);
    if (vfader(UI_SLD_NOISE, 308, "NOISE", 0.0f, 1.0f, &noi))
      synth.params.noise_lvl.store(noi, std::memory_order_relaxed);
    vval(308, TextFormat("%.0f", noi * 100));
  }

  // VCF stuff
  vband_bar(408, 180, "VCF");
  {
    const bool fo = synth.params.filter_on.load(std::memory_order_relaxed);
    if (ui_button(UI_BTN_FILT, {416, VB_BTN_Y, 60, 24}, "FILT", fo))
      synth.params.filter_on.store(!fo, std::memory_order_relaxed);

    const float cut = synth.params.cutoff.load(std::memory_order_relaxed);
    float ct = exp_unmap(cut, 40.0f, 9000.0f);
    if (vfader(UI_SLD_CUT, 428, "FREQ", 0.0f, 1.0f, &ct))
      synth.params.cutoff.store(exp_map(ct, 40.0f, 9000.0f),
                                std::memory_order_relaxed);
    vval(428, TextFormat("%.0f", exp_map(ct, 40.0f, 9000.0f)));

    const float qv = synth.params.q.load(std::memory_order_relaxed);
    float res = (1.6f - qv) / 1.55f;
    if (vfader(UI_SLD_RES, 480, "RES", 0.0f, 1.0f, &res))
      synth.params.q.store(1.6f - 1.55f * res, std::memory_order_relaxed);
    vval(480, TextFormat("%.0f", res * 100));

    float ea = synth.params.env_amount.load(std::memory_order_relaxed);
    if (vfader(UI_SLD_ENVAMT, 532, "ENV", 0.0f, 6000.0f, &ea))
      synth.params.env_amount.store(ea, std::memory_order_relaxed);
    vval(532, TextFormat("%.0f", ea));
  }

  // ENV stuff
  vband_bar(602, 220, "ENV");
  {
    if (vfader(UI_SLD_ATT, 618, "A", 0.0f, 1.0f, &att_t))
      synth.params.attack_k.store(time_to_k(exp_map(att_t, 0.001f, 2.0f)),
                                  std::memory_order_relaxed);
    vval(618, TextFormat("%.0f", exp_map(att_t, 0.001f, 2.0f) * 1000));

    if (vfader(UI_SLD_DEC, 670, "D", 0.0f, 1.0f, &dec_t))
      synth.params.decay_k.store(time_to_k(exp_map(dec_t, 0.010f, 3.0f)),
                                 std::memory_order_relaxed);
    vval(670, TextFormat("%.0f", exp_map(dec_t, 0.010f, 3.0f) * 1000));

    if (vfader(UI_SLD_SUS, 722, "S", 0.0f, 1.0f, &sus_v))
      synth.params.sustain.store(sus_v, std::memory_order_relaxed);
    vval(722, TextFormat("%.0f", sus_v * 100));

    if (vfader(UI_SLD_REL, 774, "R", 0.0f, 1.0f, &rel_t))
      synth.params.release_k.store(time_to_k(exp_map(rel_t, 0.010f, 5.0f)),
                                   std::memory_order_relaxed);
    vval(774, TextFormat("%.0f", exp_map(rel_t, 0.010f, 5.0f) * 1000));
  }

  // chorus
  vband_bar(836, 120, "CHORUS");
  {
    const bool ch = synth.params.chorus_on.load(std::memory_order_relaxed);
    if (ui_button(UI_BTN_CHOR, {844, VB_BTN_Y, 60, 24}, "ON", ch, J_CREAM))
      synth.params.chorus_on.store(!ch, std::memory_order_relaxed);

    float cm = synth.params.chorus_mix.load(std::memory_order_relaxed);
    if (vfader(UI_SLD_CHMIX, 878, "MIX", 0.0f, 1.0f, &cm))
      synth.params.chorus_mix.store(cm, std::memory_order_relaxed);
    vval(878, TextFormat("%.0f", cm * 100));
  }

  // VCA stuff
  vband_bar(970, 90, "VCA");
  {
    float mst = synth.params.master.load(std::memory_order_relaxed);
    if (vfader(UI_SLD_MASTER, 998, "LEVEL", 0.0f, 1.0f, &mst))
      synth.params.master.store(mst, std::memory_order_relaxed);
    vval(998, TextFormat("%.0f", mst * 100));
  }

  // pizazz
  DrawText("JUNO-X06", 1092, (int)(VB_Y + 56), 30, J_TEXT);
  DrawRectangle(1092, (int)(VB_Y + 92), 152, 4, J_RED);
}

int main() {
  char patch_name[32] = "init";

  int octave = 0;
  int sel = 0;

  bool seq_edit = false;
  int seq_cursor = 0;

  float att_t = exp_unmap(0.0045f, 0.001f, 2.0f);
  float dec_t = exp_unmap(0.045f, 0.010f, 3.0f);
  float sus_v = 0.6f;
  float rel_t = exp_unmap(0.113f, 0.010f, 5.0f);

  int held_note[NUM_KEYS];

  for (int k = 0; k < NUM_KEYS; ++k)
    held_note[k] = -1;

  InitWindow(1280, 560, "SYNTH");
  SetTargetFPS(60);

  InitAudioDevice();
  SetAudioStreamBufferSizeDefault(BUFFER_SIZE);

  AudioStream stream = LoadAudioStream(syn::SAMPLE_RATE, SAMPLE_SIZE, CHANNELS);

  SetAudioStreamCallback(stream, audio_callback);
  PlayAudioStream(stream);

  while (!WindowShouldClose()) {
    const bool typing = (ui_focus != -1);

    if (!typing) {
      if (IsKeyPressed(KEY_UP) && octave < 4)
        ++octave;
      if (IsKeyPressed(KEY_DOWN) && octave > -2)
        --octave;

      if (IsKeyPressed(KEY_SPACE)) {
        if (seq_edit) {
          synth.seq_note[seq_cursor].store(-1, std::memory_order_relaxed);
          seq_cursor = (seq_cursor + 1) % 16;
        } else {
          synth.loop_toggle(sel);
        }
      }
    }

    const bool focused = IsWindowFocused();

    for (int k = 0; k < NUM_KEYS; ++k) {
      const bool down = focused && !typing && key_physically_down(KEYS[k].key);

      if (down && held_note[k] < 0) {
        const int note = 60 + KEYS[k].semitone + 12 * octave;

        held_note[k] = note;
        synth.note_on(note);

        if (seq_edit) {
          synth.seq_note[seq_cursor].store(note, std::memory_order_relaxed);
          seq_cursor = (seq_cursor + 1) % 16;
        }
      }

      if (!down && held_note[k] >= 0) {
        synth.note_off(held_note[k]);
        held_note[k] = -1;
      }
    }

    const int ls = synth.loop_state_hud.load(std::memory_order_relaxed);
    const int lp = synth.loop_pending_hud.load(std::memory_order_relaxed);
    const int playhead = synth.seq_step_hud.load(std::memory_order_relaxed);
    const int seq_run_state = synth.seq_run_hud.load(std::memory_order_relaxed);

    char track_strip[64] = "TRK: ";
    int offset = 5;

    for (int t = 0; t < syn::NUM_TRACKS; ++t) {
      const int st = synth.track_hud[t].load(std::memory_order_relaxed);
      const char symbol = st == 0 ? '.' : st == 1 ? '#' : st == 2 ? 'M' : 'R';

      offset +=
          snprintf(track_strip + offset, sizeof(track_strip) - offset, "%s%c%s",
                   t == sel ? "[" : " ", symbol, t == sel ? "]" : " ");
    }

    char seq_strip[96] = "SEQ: ";
    int seq_offset = 5;

    for (int s = 0; s < 16; ++s) {
      const int note = synth.seq_note[s].load(std::memory_order_relaxed);
      char symbol = (note >= 0) ? '#' : '.';

      if (s == playhead)
        symbol = '*';

      if (seq_edit && s == seq_cursor)
        seq_offset += snprintf(seq_strip + seq_offset,
                               sizeof(seq_strip) - seq_offset, "[%c]", symbol);
      else
        seq_offset += snprintf(seq_strip + seq_offset,
                               sizeof(seq_strip) - seq_offset, "%c", symbol);
    }

    const char *loop_text =
        lp == syn::LOOP_REC ? "LOOP: REC QUEUED (on the beat)"
        : (lp == syn::LOOP_DUB && ls == syn::LOOP_PLAY)
            ? "LOOP: PLAYING -> dub at loop top"
        : (lp == syn::LOOP_PLAY && ls == syn::LOOP_DUB)
            ? "LOOP: OVERDUB -> out at loop top"
        : ls == syn::LOOP_REC  ? "LOOP: REC [SPACE]=set [CLR]=clear"
        : ls == syn::LOOP_PLAY ? "LOOP: PLAYING [SPACE]=dub"
        : ls == syn::LOOP_DUB  ? "LOOP: OVERDUB [SPACE]=done [CLR]=clear"
                               : "LOOP: empty [SPACE]=rec";

    const Color loop_color = lp >= 0                ? YELLOW
                             : ls == syn::LOOP_REC  ? RED
                             : ls == syn::LOOP_PLAY ? GREEN
                             : ls == syn::LOOP_DUB  ? ORANGE
                                                    : GRAY;

    BeginDrawing();
    ClearBackground(J_PANEL);

    DrawText(TextFormat("OCT %+d (UP/DOWN)", octave), 10, 14, 18, GRAY);

    const char *run_text = seq_run_state == 2   ? "RUN"
                           : seq_run_state == 1 ? "ARM"
                                                : "STOP";

    const Color run_color = seq_run_state == 2   ? GREEN
                            : seq_run_state == 1 ? YELLOW
                                                 : RAYWHITE;

    DrawText(TextFormat("%s  %s %s", seq_strip, run_text,
                        seq_edit ? "EDIT" : "PLAY"),
             200, 14, 18, run_color);

    DrawText(track_strip, 10, 40, 18, RAYWHITE);
    DrawText(loop_text, 200, 40, 18, loop_color);

    draw_voice_band(att_t, dec_t, sus_v, rel_t);

    Layout LA;
    LA.begin(10, RACK_Y, 410);

    // METRO + BPM
    LA.section("TRANSPORT");
    {
      const bool metro = synth.params.metro_on.load(std::memory_order_relaxed);
      if (ui_button(UI_BTN_METRO, LA.item(64), "METRO", metro))
        synth.params.metro_on.store(!metro, std::memory_order_relaxed);

      float bpm_value = synth.params.bpm.load(std::memory_order_relaxed);
      LA.label("BPM");
      if (ui_slider(UI_SLD_BPM, LA.item(110, 18), 40.0f, 240.0f, &bpm_value))
        synth.params.bpm.store(bpm_value, std::memory_order_relaxed);
      LA.value(TextFormat("%.0f", bpm_value), J_LED, 40);
    }

    // PLAY/STOP
    LA.row();
    {
      float loop_value = synth.loop_lvl.load(std::memory_order_relaxed);
      LA.label("LOOP");
      if (ui_slider(UI_SLD_LOOP, LA.item(110, 18), 0.0f, 1.0f, &loop_value))
        synth.loop_lvl.store(loop_value, std::memory_order_relaxed);
      LA.value(TextFormat("%.0f%%", loop_value * 100), J_LED, 44);

      const int lrh = synth.loop_run_hud.load(std::memory_order_relaxed);
      const char *lrt = lrh == 2 ? "PLAY" : lrh == 1 ? "ARM" : "STOP";
      if (ui_button(UI_BTN_LOOPRUN, LA.item(60), lrt, lrh == 2))
        synth.loop_run.store(lrh == 0, std::memory_order_relaxed);
    }

    // SEQUENCER STUFF
    LA.row();
    {
      const bool running = synth.seq_on.load(std::memory_order_relaxed);
      if (ui_button(UI_BTN_SEQ_RUN, LA.item(70), "SEQ RUN", running))
        synth.seq_on.store(!running, std::memory_order_relaxed);

      if (ui_button(UI_BTN_SEQ_EDIT, LA.item(70), "SEQ EDIT", seq_edit))
        seq_edit = !seq_edit;

      float gate_value = synth.params.seq_gate.load(std::memory_order_relaxed);
      LA.label("GATE");
      if (ui_slider(UI_SLD_GATE, LA.item(90, 18), 0.05f, 1.0f, &gate_value))
        synth.params.seq_gate.store(gate_value, std::memory_order_relaxed);
      LA.value(TextFormat("%.0f%%", gate_value * 100), J_LED, 44);
    }

    // ARP STUFF
    LA.row();
    {
      const bool ar = synth.params.arp_on.load(std::memory_order_relaxed);
      if (ui_button(UI_BTN_ARP, LA.item(50), "ARP", ar))
        synth.params.arp_on.store(!ar, std::memory_order_relaxed);

      const int am = synth.params.arp_mode.load(std::memory_order_relaxed);
      const char *mn = am == 0 ? "UP" : am == 1 ? "DOWN" : "UPDN";
      if (ui_button(UI_BTN_ARPMODE, LA.item(64), mn, true))
        synth.params.arp_mode.store((am + 1) % 3, std::memory_order_relaxed);

      const int ao = synth.params.arp_oct.load(std::memory_order_relaxed);
      if (ui_button(UI_BTN_ARPOCT, LA.item(54), TextFormat("OCT%d", ao), true))
        synth.params.arp_oct.store(ao % 3 + 1, std::memory_order_relaxed);

      const int ad = synth.params.arp_div.load(std::memory_order_relaxed);
      if (ui_button(UI_BTN_ARPDIV, LA.item(54),
                    ad == 1   ? "1/16"
                    : ad == 2 ? "1/8"
                              : "1/4",
                    true))
        synth.params.arp_div.store(ad == 1   ? 2
                                   : ad == 2 ? 4
                                             : 1,
                                   std::memory_order_relaxed);
    }

    // PATCH STUFF
    LA.row();
    LA.section("PATCH");
    {
      ui_textbox(UI_TXT_NAME, LA.item(150), patch_name, sizeof(patch_name));

      if (ui_button(UI_BTN_SAVE, LA.item(50), "SAVE", false)) {
        if (patch_name[0] != 0) {
          ensure_patch_dir();
          save_patch(synth, TextFormat("patches/%s.txt", patch_name));
        }
      }
      if (ui_button(UI_BTN_LOAD, LA.item(50), "LOAD", false)) {
        if (load_patch(synth, TextFormat("patches/%s.txt", patch_name)))
          reseed_adsr(att_t, dec_t, sus_v, rel_t);
      }
      if (ui_button(UI_BTN_PREV, LA.item(26), "<", false)) {
        patch_step(patch_name, sizeof(patch_name), -1);
        if (load_patch(synth, TextFormat("patches/%s.txt", patch_name)))
          reseed_adsr(att_t, dec_t, sus_v, rel_t);
      }
      if (ui_button(UI_BTN_NEXT, LA.item(26), ">", false)) {
        patch_step(patch_name, sizeof(patch_name), +1);
        if (load_patch(synth, TextFormat("patches/%s.txt", patch_name)))
          reseed_adsr(att_t, dec_t, sus_v, rel_t);
      }
    }

    Layout LB;
    LB.begin(440, RACK_Y, 400);

    LB.section("TRACKS");
    for (int t = 0; t < syn::NUM_TRACKS; ++t) {
      if (ui_button(UI_BTN_TRK_0 + t, LB.item(90), TextFormat("TRK %d", t + 1),
                    sel == t))
        sel = t;
    }

    // TRACK CONTROLS
    LB.row();
    for (int t = 0; t < syn::NUM_TRACKS; ++t) {
      Rectangle cell = LB.item(90);
      const Rectangle rm{cell.x, cell.y, 50.0f, cell.height};
      const Rectangle rc{cell.x + 54.0f, cell.y, 36.0f, cell.height};

      const bool muted = synth.track_mute[t].load(std::memory_order_relaxed);
      if (ui_button(UI_BTN_MUTE_0 + t, rm, "MUTE", muted))
        synth.track_mute[t].store(!muted, std::memory_order_relaxed);
      if (ui_button(UI_BTN_CLR_0 + t, rc, "CLR", false))
        synth.loop_clear(t);
    }

    LB.row();
    for (int t = 0; t < syn::NUM_TRACKS; ++t) {
      float lvl = synth.track_lvl[t].load(std::memory_order_relaxed);
      if (hfader(UI_SLD_LVL_0 + t, LB.item(90, 18), 0.0f, 1.5f, &lvl, "LVL"))
        synth.track_lvl[t].store(lvl, std::memory_order_relaxed);
    }
    LB.row();
    LB.pad(12);

    for (int t = 0; t < syn::NUM_TRACKS; ++t) {
      float pan = synth.track_pan[t].load(std::memory_order_relaxed);
      if (hfader(UI_SLD_PAN_0 + t, LB.item(90, 18), 0.0f, 1.0f, &pan, "PAN"))
        synth.track_pan[t].store(pan, std::memory_order_relaxed);
    }

    // FX STUFF
    Layout LC;
    LC.begin(860, RACK_Y, 410);

    LC.section("FX");

    // DISTORTION STUFF
    {
      const bool dist = synth.params.dist_on.load(std::memory_order_relaxed);
      if (ui_button(UI_BTN_DIST, LC.item(56), "DIST", dist))
        synth.params.dist_on.store(!dist, std::memory_order_relaxed);

      float drive = synth.params.drive.load(std::memory_order_relaxed);
      if (hfader(UI_SLD_DRIVE, LC.item(64, 18), 1.0f, 8.0f, &drive, "DRIVE"))
        synth.params.drive.store(drive, std::memory_order_relaxed);
      LC.value(TextFormat("%.2f", drive), J_LED, 44);
    }

    // DELAY STUFF
    LC.pad(12);
    LC.row();
    {
      const bool dl = synth.params.delay_on.load(std::memory_order_relaxed);
      if (ui_button(UI_BTN_DELAY, LC.item(56), "DELAY", dl))
        synth.params.delay_on.store(!dl, std::memory_order_relaxed);

      float dtm = synth.params.delay_time.load(std::memory_order_relaxed);
      if (hfader(UI_SLD_DTIME, LC.item(64, 18), 0.05f, 1.9f, &dtm, "TIME"))
        synth.params.delay_time.store(dtm, std::memory_order_relaxed);

      float dfb = synth.params.delay_feedback.load(std::memory_order_relaxed);
      if (hfader(UI_SLD_DFB, LC.item(64, 18), 0.0f, 0.95f, &dfb, "FB"))
        synth.params.delay_feedback.store(dfb, std::memory_order_relaxed);

      float dmx = synth.params.delay_mix.load(std::memory_order_relaxed);
      if (hfader(UI_SLD_DMIX, LC.item(64, 18), 0.0f, 1.0f, &dmx, "MIX"))
        synth.params.delay_mix.store(dmx, std::memory_order_relaxed);

      const bool pg =
          synth.params.delay_pingpong.load(std::memory_order_relaxed);
      if (ui_button(UI_BTN_PONG, LC.item(48), "PONG", pg))
        synth.params.delay_pingpong.store(!pg, std::memory_order_relaxed);
    }

    // COMPRESSOR STFF
    LC.pad(12);
    LC.row();
    {
      const bool comp = synth.params.comp_on.load(std::memory_order_relaxed);
      if (ui_button(UI_BTN_COMP, LC.item(56), "COMP", comp))
        synth.params.comp_on.store(!comp, std::memory_order_relaxed);

      float th = synth.params.comp_thresh.load(std::memory_order_relaxed);
      if (hfader(UI_SLD_CTH, LC.item(64, 18), 0.1f, 1.0f, &th, "TH"))
        synth.params.comp_thresh.store(th, std::memory_order_relaxed);

      float ra = synth.params.comp_ratio.load(std::memory_order_relaxed);
      if (hfader(UI_SLD_CRA, LC.item(64, 18), 1.0f, 10.0f, &ra, "RATIO"))
        synth.params.comp_ratio.store(ra, std::memory_order_relaxed);

      const float gr = synth.comp_gr_hud.load(std::memory_order_relaxed);
      Rectangle m = LC.item(100, 18);
      DrawRectangleRec(m, J_SLOT);
      DrawRectangle((int)m.x, (int)m.y, (int)(m.width * (1.0f - gr)),
                    (int)m.height, J_LED);
      DrawRectangleLinesEx(m, 1, J_HAIR);

      const int tw = MeasureText("GR", 10);
      DrawText("GR", (int)(m.x + m.width / 2 - tw * 0.5),
               (int)(m.y + m.height + 7), 10, J_TEXT);
    }

    // REVERB STUFF
    LC.pad(12);
    LC.row();
    {
      const bool verb = synth.params.reverb_on.load(std::memory_order_relaxed);
      if (ui_button(UI_BTN_VERB, LC.item(56), "VERB", verb))
        synth.params.reverb_on.store(!verb, std::memory_order_relaxed);

      float mix = synth.params.reverb_mix.load(std::memory_order_relaxed);
      if (hfader(UI_SLD_VMIX, LC.item(64, 18), 0.0f, 1.0f, &mix, "MIX"))
        synth.params.reverb_mix.store(mix, std::memory_order_relaxed);

      float size = synth.params.reverb_size.load(std::memory_order_relaxed);
      if (hfader(UI_SLD_VSIZE, LC.item(64, 18), 0.2f, 0.98f, &size, "SIZE"))
        synth.params.reverb_size.store(size, std::memory_order_relaxed);

      float damp = synth.params.reverb_damp.load(std::memory_order_relaxed);
      if (hfader(UI_SLD_VDAMP, LC.item(64, 18), 0.0f, 0.95f, &damp, "DAMP"))
        synth.params.reverb_damp.store(damp, std::memory_order_relaxed);
    }

    EndDrawing();
  }

  UnloadAudioStream(stream);
  CloseAudioDevice();
  CloseWindow();

  return 0;
}
