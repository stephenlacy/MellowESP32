// Host tests for MellowCore.h. Run: make test
#include "../MellowCore.h"
#include <cstdio>
#include <cstdlib>

using namespace mellow;

static int failures = 0;

#define CHECK(cond)                                                            \
  do {                                                                         \
    if (!(cond)) {                                                             \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                   \
      failures++;                                                              \
    }                                                                          \
  } while (0)

static bool eq(Rgb a, uint8_t r, uint8_t g, uint8_t b) {
  return a.r == r && a.g == g && a.b == b;
}

static const size_t N = 178;
static Rgb frame[N], from[N];

static State solid(float hue, float sat, int brightness) {
  State s;
  s.power = true;
  s.hue = hue;
  s.sat = sat;
  s.brightness = brightness;
  return s;
}

static void testHsvToRgb() {
  CHECK(eq(hsvToRgb(0, 100, 100), 255, 0, 0));
  CHECK(eq(hsvToRgb(120, 100, 100), 0, 255, 0));
  CHECK(eq(hsvToRgb(240, 100, 100), 0, 0, 255));
  CHECK(eq(hsvToRgb(360, 100, 100), 255, 0, 0));
  CHECK(eq(hsvToRgb(0, 0, 100), 255, 255, 255));
  CHECK(eq(hsvToRgb(0, 0, 50), 128, 128, 128));
  CHECK(eq(hsvToRgb(200, 80, 0), 0, 0, 0));
}

static void testRgbHsvRoundTrip() {
  const Rgb cases[] = {{255, 0, 0},   {0, 255, 0},   {0, 0, 255},
                       {255, 128, 0}, {12, 200, 77}, {255, 255, 255},
                       {40, 40, 40}};
  for (Rgb c : cases) {
    float h, s, v;
    rgbToHsv(c, h, s, v);
    Rgb back = hsvToRgb(h, s, v);
    CHECK(abs(back.r - c.r) <= 1 && abs(back.g - c.g) <= 1 &&
          abs(back.b - c.b) <= 1);
  }
}

static void testWheel() {
  CHECK(eq(wheel(0), 0, 255, 0));
  CHECK(eq(wheel(85), 255, 0, 0));
  CHECK(eq(wheel(170), 0, 0, 255));
}

// A strip wired or glitched while idle must get corrected without a state
// change
static void testIdleStripIsRefreshed() {
  Renderer r(frame, from, N);
  frame[0] = {255, 255, 255}; // junk must not survive a refresh
  CHECK(r.render(REFRESH_MS));
  CHECK(eq(frame[0], 0, 0, 0));
  CHECK(!r.render(REFRESH_MS + 20));
  CHECK(r.render(2 * REFRESH_MS));

  r.set(solid(0, 100, 100), 10000);
  r.render(10000 + FADE_MS);
  CHECK(!r.render(10000 + FADE_MS + 20));
  CHECK(r.render(10000 + FADE_MS + REFRESH_MS));
  CHECK(eq(frame[N - 1], 255, 0, 0));
}

static void testSolidFadesInThenSettles() {
  Renderer r(frame, from, N);
  r.set(solid(0, 100, 100), 1000);

  CHECK(r.render(1000));
  CHECK(eq(frame[0], 0, 0, 0));

  CHECK(r.render(1000 + FADE_MS / 2));
  CHECK(frame[0].r > 100 && frame[0].r < 155 && frame[0].g == 0);

  CHECK(r.render(1000 + FADE_MS));
  CHECK(eq(frame[0], 255, 0, 0));
  CHECK(eq(frame[N - 1], 255, 0, 0));

  // nothing left to send once the fade is done
  CHECK(!r.render(1000 + FADE_MS + 20));
}

static void testColorChangeCrossFadesFromCurrent() {
  Renderer r(frame, from, N);
  r.set(solid(0, 100, 100), 0);
  r.render(FADE_MS);

  r.set(solid(240, 100, 100), 5000);
  r.render(5000);
  CHECK(eq(frame[0], 255, 0, 0));
  r.render(5000 + FADE_MS / 2);
  CHECK(frame[0].r > 100 && frame[0].b > 100);
  r.render(5000 + FADE_MS);
  CHECK(eq(frame[0], 0, 0, 255));
}

static void testInterruptedFadeStartsFromMidpoint() {
  Renderer r(frame, from, N);
  r.set(solid(0, 100, 100), 0);
  r.set(solid(0, 100, 100), FADE_MS / 2);
  r.render(FADE_MS / 2);
  CHECK(frame[0].r > 100 && frame[0].r < 155);
}

static void testBrightnessScalesSolid() {
  Renderer r(frame, from, N);
  r.set(solid(0, 100, 50), 0);
  r.render(FADE_MS);
  CHECK(eq(frame[0], 128, 0, 0));
}

static void testPowerOffFadesToBlack() {
  Renderer r(frame, from, N);
  r.set(solid(0, 100, 100), 0);
  r.render(FADE_MS);

  State off = r.state();
  off.power = false;
  r.set(off, 2000);
  r.render(2000 + FADE_MS);
  CHECK(eq(frame[0], 0, 0, 0));
  CHECK(!r.render(2000 + FADE_MS + 20));
}

static void testRainbowKeepsAnimating() {
  Renderer r(frame, from, N);
  State s = solid(0, 100, 100);
  s.rainbow = true;
  r.set(s, 0);
  r.render(FADE_MS);

  // spread across the strip
  CHECK(!eq(frame[0], frame[N / 2].r, frame[N / 2].g, frame[N / 2].b));

  // still needs sending long after the fade, and it moves
  Rgb before = frame[0];
  CHECK(r.render(FADE_MS + 1000));
  CHECK(!eq(frame[0], before.r, before.g, before.b));

  // repeats every cycle
  r.render(10 * RAINBOW_CYCLE_MS + 700);
  Rgb a = frame[5];
  r.render(11 * RAINBOW_CYCLE_MS + 700);
  CHECK(eq(frame[5], a.r, a.g, a.b));
}

static void testRainbowBrightnessAndPower() {
  Renderer r(frame, from, N);
  State s = solid(0, 100, 50);
  s.rainbow = true;
  r.set(s, 0);
  r.render(FADE_MS);
  for (size_t i = 0; i < N; i++)
    CHECK(frame[i].r <= 127 && frame[i].g <= 127 && frame[i].b <= 127);

  s.power = false;
  r.set(s, 3000);
  r.render(3000 + FADE_MS);
  CHECK(eq(frame[0], 0, 0, 0));
  CHECK(!r.render(3000 + FADE_MS + 20));
}

static void testMillisWraparound() {
  Renderer r(frame, from, N);
  uint32_t start = 0xFFFFFFFFu - 100;
  r.set(solid(0, 100, 100), start);
  CHECK(r.render(start + FADE_MS)); // wraps past zero
  CHECK(eq(frame[0], 255, 0, 0));
}

// Full-brightness frames must be dimmed to fit the power supply
static void testCurrentIsCapped() {
  static Rgb f[N];

  for (size_t i = 0; i < N; i++)
    f[i] = {0, 0, 0};
  CHECK(estimateMilliamps(f, N) == 0);
  CHECK(currentScale(f, N, 2000) == 1.0f);

  // one channel full on is 20 mA per pixel
  for (size_t i = 0; i < N; i++)
    f[i] = {255, 0, 0};
  CHECK(estimateMilliamps(f, N) == N * 20);
  CHECK(currentScale(f, N, N * 20) == 1.0f);

  // white is 60 mA per pixel: 10680 mA for the strip, far over a 2 A supply
  for (size_t i = 0; i < N; i++)
    f[i] = {255, 255, 255};
  CHECK(estimateMilliamps(f, N) == N * 60);
  float k = currentScale(f, N, 2000);
  CHECK(k < 1.0f);
  for (size_t i = 0; i < N; i++)
    f[i] = {scaled(255, k), scaled(255, k), scaled(255, k)};
  uint32_t ma = estimateMilliamps(f, N);
  CHECK(ma <= 2000 && ma > 1800);
}

// Bug: rainbow on then off from an off light left it on in full white
static void testRainbowOffRestoresOff() {
  State s;
  setRainbow(s, true);
  CHECK(s.power && s.rainbow);
  setRainbow(s, false);
  CHECK(!s.rainbow);
  CHECK(!s.power);
}

static void testRainbowOffRestoresColor() {
  State s = solid(0, 100, 60);
  setRainbow(s, true);
  setRainbow(s, false);
  CHECK(s.power && !s.rainbow);
  CHECK(s.hue == 0 && s.sat == 100 && s.brightness == 60);
}

static void testPickingColorKeepsLightOnAfterRainbow() {
  State s;
  setRainbow(s, true);
  pickColor(s, 240, 100);
  CHECK(s.power && !s.rainbow && s.hue == 240);
  setRainbow(s, true);
  setRainbow(s, false);
  CHECK(s.power);
}

int main() {
  testRainbowOffRestoresOff();
  testRainbowOffRestoresColor();
  testPickingColorKeepsLightOnAfterRainbow();
  testCurrentIsCapped();
  testHsvToRgb();
  testRgbHsvRoundTrip();
  testWheel();
  testIdleStripIsRefreshed();
  testSolidFadesInThenSettles();
  testColorChangeCrossFadesFromCurrent();
  testInterruptedFadeStartsFromMidpoint();
  testBrightnessScalesSolid();
  testPowerOffFadesToBlack();
  testRainbowKeepsAnimating();
  testRainbowBrightnessAndPower();
  testMillisWraparound();
  if (failures) {
    printf("%d failure(s)\n", failures);
    return 1;
  }
  printf("all tests passed\n");
  return 0;
}
