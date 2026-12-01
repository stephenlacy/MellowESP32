// Light state and frame rendering
#pragma once
#include <math.h>
#include <stddef.h>
#include <stdint.h>

namespace mellow {

struct Rgb {
  uint8_t r, g, b;
};

struct State {
  bool power = false;
  bool rainbow = false;
  float hue = 0;                 // 0-360
  float sat = 0;                 // 0-100
  int brightness = 100;          // 0-100
  bool poweredByRainbow = false; // rainbow switched the light on
                                 // rainbow off turns it off
};

// Rainbow switch.
inline void setRainbow(State &s, bool on) {
  if (on) {
    if (!s.power) {
      s.power = true;
      s.poweredByRainbow = true;
    }
  } else if (s.poweredByRainbow) {
    s.power = false;
  }
  if (!on)
    s.poweredByRainbow = false;
  s.rainbow = on;
}

inline void takeLightControl(State &s) {
  s.rainbow = false;
  s.poweredByRainbow = false;
}

// A colour chosen for the light leaves rainbow mode
inline void pickColor(State &s, float hue, float sat) {
  s.hue = hue;
  s.sat = sat;
  s.power = true;
  takeLightControl(s);
}

const uint32_t FADE_MS = 600;
const uint32_t REFRESH_MS = 1000; // resend interval while nothing is changing
const uint32_t RAINBOW_CYCLE_MS = 5120; // one trip round the wheel

// h 0-360, s and v 0-100
inline Rgb hsvToRgb(float h, float s, float v) {
  h = fmodf(h, 360.0f);
  if (h < 0)
    h += 360.0f;
  s /= 100.0f;
  v /= 100.0f;
  float c = v * s;
  float x = c * (1 - fabsf(fmodf(h / 60.0f, 2.0f) - 1));
  float m = v - c;
  float r = 0, g = 0, b = 0;
  switch ((int)(h / 60.0f)) {
  case 0:
    r = c;
    g = x;
    break;
  case 1:
    r = x;
    g = c;
    break;
  case 2:
    g = c;
    b = x;
    break;
  case 3:
    g = x;
    b = c;
    break;
  case 4:
    r = x;
    b = c;
    break;
  default:
    r = c;
    b = x;
    break;
  }
  return {(uint8_t)lroundf((r + m) * 255), (uint8_t)lroundf((g + m) * 255),
          (uint8_t)lroundf((b + m) * 255)};
}

inline void rgbToHsv(Rgb c, float &h, float &s, float &v) {
  float r = c.r / 255.0f, g = c.g / 255.0f, b = c.b / 255.0f;
  float mx = fmaxf(r, fmaxf(g, b)), mn = fminf(r, fminf(g, b));
  float d = mx - mn;
  if (d == 0)
    h = 0;
  else if (mx == r)
    h = 60 * fmodf((g - b) / d, 6.0f);
  else if (mx == g)
    h = 60 * ((b - r) / d + 2);
  else
    h = 60 * ((r - g) / d + 4);
  if (h < 0)
    h += 360;
  s = mx == 0 ? 0 : d / mx * 100;
  v = mx * 100;
}

// Colour wheel from the v1: r - g - b - back to r
inline Rgb wheel(uint8_t pos) {
  if (pos < 85)
    return {(uint8_t)(pos * 3), (uint8_t)(255 - pos * 3), 0};
  if (pos < 170) {
    pos -= 85;
    return {(uint8_t)(255 - pos * 3), 0, (uint8_t)(pos * 3)};
  }
  pos -= 170;
  return {0, (uint8_t)(pos * 3), (uint8_t)(255 - pos * 3)};
}

const uint32_t CHANNEL_MILLIAMPS = 20; // one colour channel at full brightness

// Estimated strip draw for a frame, prob can remove this
inline uint32_t estimateMilliamps(const Rgb *frame, size_t n) {
  uint32_t sum = 0;
  for (size_t i = 0; i < n; i++)
    sum += frame[i].r + frame[i].g + frame[i].b;
  return sum * CHANNEL_MILLIAMPS / 255;
}

// Factor (0-1) to dim a frame by so it stays within maxMilliamps
inline float currentScale(const Rgb *frame, size_t n, uint32_t maxMilliamps) {
  uint32_t ma = estimateMilliamps(frame, n);
  return ma <= maxMilliamps ? 1.0f : (float)maxMilliamps / ma;
}

inline uint8_t scaled(uint8_t v, float k) { return (uint8_t)(v * k); }

class Renderer {
public:
  // frame and from are caller-owned buffers of n pixels
  Renderer(Rgb *frame, Rgb *from, size_t n) : frame(frame), from(from), n(n) {
    for (size_t i = 0; i < n; i++)
      frame[i] = from[i] = {0, 0, 0};
  }

  const State &state() const { return st; }

  void set(const State &next, uint32_t now) {
    render(now);
    for (size_t i = 0; i < n; i++)
      from[i] = frame[i];
    st = next;
    fadeStart = now;
    fading = true;
  }

  bool render(uint32_t now) {
    bool animated = st.power && st.rainbow;
    if (!fading && !animated && now - lastSend < REFRESH_MS)
      return false;
    lastSend = now;

    uint32_t elapsed = now - fadeStart;
    if (fading && elapsed >= FADE_MS)
      fading = false;
    float p = fading ? (float)elapsed / FADE_MS : 1.0f;

    for (size_t i = 0; i < n; i++) {
      Rgb t = target(i, now);
      frame[i] = {mix(from[i].r, t.r, p), mix(from[i].g, t.g, p),
                  mix(from[i].b, t.b, p)};
    }
    return true;
  }

private:
  Rgb target(size_t i, uint32_t now) const {
    if (!st.power)
      return {0, 0, 0};
    if (!st.rainbow)
      return hsvToRgb(st.hue, st.sat, st.brightness);
    uint32_t shift =
        (uint64_t)(now % RAINBOW_CYCLE_MS) * 256 / RAINBOW_CYCLE_MS;
    Rgb w = wheel((uint8_t)(i * 256 / n + shift));
    return {scale(w.r), scale(w.g), scale(w.b)};
  }

  uint8_t scale(uint8_t v) const { return (uint8_t)(v * st.brightness / 100); }

  static uint8_t mix(uint8_t a, uint8_t b, float p) {
    return (uint8_t)lroundf(a + (b - a) * p);
  }

  Rgb *frame;
  Rgb *from;
  size_t n;
  State st;
  uint32_t fadeStart = 0;
  uint32_t lastSend = 0;
  bool fading = false;
};

} // namespace mellow
