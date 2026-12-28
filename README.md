# Basic Synth

A Juno-style subtractive synthesizer + live looper, written from scratch in C++
with [raylib](https://www.raylib.com/) as the only dependency.

## Features

- **6-voice synth engine** — saw / pulse (PWM) / sine with PolyBLEP
  anti-aliasing, square sub-oscillator, noise, ADSR envelope,
  Chamberlin state-variable filter, assignable LFO (pitch / cutoff / PW)
- **Stereo FX chain** — BBD-style chorus, dual-tape delay with ping-pong,
  Freeverb reverb, tanh distortion, master compressor with GR meter
- **4-track looper** — beat-quantized record/overdub, per-track
  mute / level / pan, seamless loop crossfade
- **16-step sequencer** — gate length control, quantized start (arms at
  the bar top, like real hardware)
- **Arpeggiator** — up / down / up-down, 1–3 octave range, 1/16–1/8–1/4
  divisions, held-note pool
- **Patch bank** — plain-text patch format, save/load/browse
- Played entirely with QWERTY keys (FL Studio layout) + mouse UI

## Build (Linux/Windows, w64devkit)

    cmake --build build --clean-first -j
    ./build/synth 

## References

- [Ableton Learning Synths](https://learningsynths.ableton.com)
- [Sound on Sound: Synth Secrets](https://www.soundonsound.com/series/synth-secrets-sound-sound)
- [Ross Bencina: Real-time audio programming 101](http://www.rossbencina.com/code/real-time-audio-programming-101-time-waits-for-nothing)
- [digital state-variable filter](https://www.earlevel.com/main/2003/03/02/the-digital-state-variable-filter/)
- [Freeverb](https://github.com/sinshu/freeverb)
- [musicdsp.org](https://www.musicdsp.org)