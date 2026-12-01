#pragma once

#include <atomic>
#include <cmath>

namespace syn {

constexpr float SAMPLE_RATE = 44100.0f;
constexpr float MASTER_GAIN = 0.05f;
constexpr float TWO_PI = 6.283185307f; // single cycle of sin wave

class SynthCore {
public:
  void set_gate(bool on) { m_gate.store(on, std::memory_order_relaxed); }

  void process(float *out, int frames) {
    const bool gate = m_gate.load(std::memory_order_relaxed);
    const float target = gate ? 1.0f : 0.0f;
    const float step = TWO_PI * m_freq / SAMPLE_RATE;

    for (int i = 0; i < frames; ++i) {
      m_env += (target - m_env) * 0.01f;
      const float s = std::sin(m_phase) * m_env * MASTER_GAIN;

      m_phase += step;

      if (m_phase >= TWO_PI) {
        m_phase -= TWO_PI;
      }

      out[2 * i + 0] = s;
      out[2 * i + 1] = s;
    }
  }

private:
  std::atomic<bool> m_gate{false};
  float m_phase{0.0f};
  float m_env{0.0f};
  float m_freq{440.0f};
};
} // namespace syn