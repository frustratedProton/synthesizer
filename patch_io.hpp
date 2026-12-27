#pragma once

#include "core/synth.hpp"
#include "raylib.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#ifdef _WIN32
#include <direct.h>
static void ensure_patch_dir() { _mkdir("patches"); }
#else
#include <sys/stat.h>
static void ensure_patch_dir() { mkdir("patches", 0755); }
#endif

static void save_patch(syn::Synth &synth, const char *path) {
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
  fprintf(f, "delay_pingpong %d\n",
          (int)p.delay_pingpong.load(std::memory_order_relaxed));
  fprintf(f, "bpm %.6g\n", p.bpm.load(std::memory_order_relaxed));
  fprintf(f, "gate %.6g\n", p.seq_gate.load(std::memory_order_relaxed));
  fprintf(f, "arp_on %d\n", (int)p.arp_on.load(std::memory_order_relaxed));
  fprintf(f, "arp_mode %d\n", p.arp_mode.load(std::memory_order_relaxed));
  fprintf(f, "arp_oct %d\n", p.arp_oct.load(std::memory_order_relaxed));
  fprintf(f, "arp_div %d\n", p.arp_div.load(std::memory_order_relaxed));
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

static bool load_patch(syn::Synth &synth, const char *path) {
  FILE *f = fopen(path, "r");
  if (!f)
    return false;

  char key[64];
  int ver = 0;
  if (fscanf(f, "%63s %d", key, &ver) != 2 || strcmp(key, "SYNTHPATCH") != 0) {
    fclose(f);
    return false;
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
    else if (!strcmp(key, "delay_pingpong"))
      p.delay_pingpong.store(iv != 0, std::memory_order_relaxed);
    else if (!strcmp(key, "bpm"))
      p.bpm.store(v, std::memory_order_relaxed);
    else if (!strcmp(key, "gate"))
      p.seq_gate.store(std::clamp(v, 0.05f, 1.0f), std::memory_order_relaxed);
    else if (!strcmp(key, "arp_on"))
      p.arp_on.store(iv != 0, std::memory_order_relaxed);
    else if (!strcmp(key, "arp_mode"))
      p.arp_mode.store(std::clamp(iv, 0, 2), std::memory_order_relaxed);
    else if (!strcmp(key, "arp_oct"))
      p.arp_oct.store(std::clamp(iv, 1, 3), std::memory_order_relaxed);
    else if (!strcmp(key, "arp_div"))
      p.arp_div.store(iv == 2 ? 2 : iv == 4 ? 4 : 1, std::memory_order_relaxed);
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
  }

  fclose(f);
  return true;
}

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
