// Host-side tests for the tremor DSP pipeline (code/*/tremor_dsp.h).
// A mocked MPU-6050 produces gravity + tremor + noise; the analyzer used by
// both firmware sketches must report the right frequency and tremor state.
//
// Build & run:  make -C tests
#include "../code/esp32s3_hardware/tremor_dsp.h"

#include <cmath>
#include <cstdio>
#include <random>
#include <string>

using tremor::SAMPLES;
using tremor::SAMPLING_HZ;

static const double G = 9.80665;

struct Vec { double x, y, z; };

static Vec norm(Vec v) {
  double n = sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
  return {v.x / n, v.y / n, v.z / n};
}

struct Signal {
  double freq = 5.0;          // tremor frequency, Hz
  double amp = 0.5;           // tremor amplitude, m/s^2
  Vec dir = {0, 0, 1};        // tremor direction
  Vec grav = {0, 0, 1};       // gravity direction in sensor frame
  double noise = 0.02;        // gaussian noise sigma, m/s^2 (per axis)
  double driftAmp = 0.0;      // slow voluntary movement, m/s^2
  double driftHz = 0.5;
  double failRate = 0.0;      // fraction of failed I2C reads (sample is held)
};

static std::mt19937 rng(12345);

// Fill one analysis window starting at time t0, quantised like the MPU (+-2g).
static void fillWindow(const Signal &s, double t0, float *bx, float *by, float *bz) {
  std::normal_distribution<double> n(0.0, 1.0);
  std::uniform_real_distribution<double> u(0.0, 1.0);
  Vec d = norm(s.dir), g = norm(s.grav);
  const double lsb = G / 16384.0;
  float px = 0, py = 0, pz = 0;
  for (uint16_t i = 0; i < SAMPLES; i++) {
    double t = t0 + i / SAMPLING_HZ;
    double m = s.amp * sin(2 * M_PI * s.freq * t) +
               s.driftAmp * sin(2 * M_PI * s.driftHz * t);
    double v[3] = {G * g.x + m * d.x + s.noise * n(rng),
                   G * g.y + m * d.y + s.noise * n(rng),
                   G * g.z + m * d.z + s.noise * n(rng)};
    float q[3];
    for (int a = 0; a < 3; a++) {
      double c = std::max(-32768.0, std::min(32767.0, std::round(v[a] / lsb)));
      q[a] = (float)(c * lsb);
    }
    if (i > 0 && u(rng) < s.failRate) { q[0] = px; q[1] = py; q[2] = pz; }
    bx[i] = px = q[0];
    by[i] = py = q[1];
    bz[i] = pz = q[2];
  }
}

// Run `windows` consecutive windows through a fresh analyzer, return the last.
static tremor::Result run(const Signal &s, int windows = 4) {
  static tremor::Analyzer an;  // large buffers: keep off the stack
  an.reset();
  static float bx[SAMPLES], by[SAMPLES], bz[SAMPLES];
  tremor::Result r{};
  for (int w = 0; w < windows; w++) {
    fillWindow(s, w * SAMPLES / SAMPLING_HZ, bx, by, bz);
    r = an.process(bx, by, bz);
  }
  return r;
}

static int total = 0, failed = 0;

static void expect(const std::string &name, bool ok, const tremor::Result &r) {
  total++;
  if (!ok) failed++;
  printf("[%s] %-52s shown=%5.2f Hz raw=%5.2f amp=%.3f tremor=%d\n",
         ok ? "PASS" : "FAIL", name.c_str(), r.shownFreq, r.rawFreq, r.amplitude, r.tremor);
}

static void expectTremor(const std::string &name, const Signal &s, double f) {
  tremor::Result r = run(s);
  expect(name, r.tremor && fabs(r.shownFreq - f) <= 0.15, r);
}

static void expectNoTremor(const std::string &name, const Signal &s, double f) {
  // f == 0: reading must be suppressed to 0 Hz; f > 0: frequency must match
  tremor::Result r = run(s);
  bool ok = !r.tremor && (f == 0.0 ? r.shownFreq == 0.0 : fabs(r.shownFreq - f) <= 0.15);
  expect(name, ok, r);
}

int main() {
  Signal s;

  printf("--- Detection in the 4-6 Hz band ---\n");
  for (double f : {4.2, 5.0, 5.8}) {
    s = Signal(); s.freq = f;
    expectTremor("tremor " + std::to_string(f).substr(0, 3) + " Hz, 0.5 m/s2, along gravity", s, f);
  }
  s = Signal(); s.amp = 2.0; s.noise = 0.05;
  expectTremor("strong tremor 5 Hz, 2.0 m/s2", s, 5.0);
  s = Signal(); s.amp = 0.25;
  expectTremor("weak tremor 5 Hz, 0.25 m/s2", s, 5.0);

  printf("--- Orientation independence ---\n");
  s = Signal(); s.dir = {1, 0, 0};
  expectTremor("tremor perpendicular to gravity (X)", s, 5.0);
  s = Signal(); s.dir = {0, 1, 0};
  expectTremor("tremor perpendicular to gravity (Y)", s, 5.0);
  s = Signal(); s.dir = {1, 1, 1};
  expectTremor("tremor diagonal", s, 5.0);
  s = Signal(); s.grav = {1, 0, 1};
  expectTremor("sensor tilted 45 deg", s, 5.0);
  s = Signal(); s.grav = {0, -1, 0}; s.dir = {1, 0, 0};
  expectTremor("sensor on its side, tremor along X", s, 5.0);

  printf("--- Rejection outside the band / below noise floor ---\n");
  s = Signal(); s.amp = 0.0;
  expectNoTremor("rest, sensor still", s, 0.0);
  s = Signal(); s.amp = 0.05;
  expectNoTremor("micro-vibration 5 Hz, 0.05 m/s2", s, 0.0);
  s = Signal(); s.freq = 8.0;
  expectNoTremor("essential-like tremor 8 Hz", s, 8.0);
  s = Signal(); s.freq = 2.5;
  expectNoTremor("slow 2.5 Hz movement", s, 2.5);
  s = Signal(); s.freq = 3.5;
  expectNoTremor("3.5 Hz (just below band)", s, 3.5);
  s = Signal(); s.freq = 6.5;
  expectNoTremor("6.5 Hz (just above band)", s, 6.5);
  s = Signal(); s.amp = 0.0; s.driftAmp = 1.5;
  expectNoTremor("voluntary 0.5 Hz movement only", s, 0.0);

  printf("--- Robustness ---\n");
  s = Signal(); s.driftAmp = 1.0;
  expectTremor("5 Hz tremor + 0.5 Hz voluntary drift 1.0 m/s2", s, 5.0);
  s = Signal(); s.driftAmp = 1.0; s.driftHz = 1.0; s.dir = {1, 0, 0};
  expectTremor("5 Hz tremor (X) + 1 Hz drift 1.0 m/s2", s, 5.0);
  s = Signal(); s.noise = 0.15;
  expectTremor("5 Hz tremor with heavy noise (0.15)", s, 5.0);
  s = Signal(); s.failRate = 0.05;
  expectTremor("5 Hz tremor, 5% failed I2C reads", s, 5.0);

  printf("--- EMA smoothing ---\n");
  {
    static tremor::Analyzer an;
    static float bx[SAMPLES], by[SAMPLES], bz[SAMPLES];
    Signal a; a.freq = 8.0;
    Signal b; b.freq = 5.0;
    tremor::Result r{};
    for (int w = 0; w < 3; w++) { fillWindow(a, w * 2.56, bx, by, bz); r = an.process(bx, by, bz); }
    int settle = 0;
    for (int w = 3; w < 12; w++) {
      fillWindow(b, w * 2.56, bx, by, bz);
      r = an.process(bx, by, bz);
      settle++;
      if (r.tremor) break;
    }
    expect("8 Hz -> 5 Hz: enters tremor band within 3 windows", r.tremor && settle <= 3, r);
    Signal c; c.amp = 0.0;
    fillWindow(c, 40.0, bx, by, bz);
    r = an.process(bx, by, bz);
    expect("tremor stops -> reading drops to 0 Hz at once", r.shownFreq == 0.0 && !r.tremor, r);
  }

  printf("--- Frequency accuracy sweep 2.5..11.5 Hz ---\n");
  {
    double worst = 0, worstF = 0;
    tremor::Result wr{};
    for (double f = 2.5; f <= 11.5 + 1e-9; f += 0.1) {
      Signal sw; sw.freq = f; sw.dir = {1, 2, 3};
      tremor::Result r = run(sw, 1);
      double e = fabs(r.rawFreq - f);
      if (e > worst) { worst = e; worstF = f; wr = r; }
    }
    char name[80];
    snprintf(name, sizeof name, "max error %.3f Hz (at %.1f Hz) <= 0.10 Hz", worst, worstF);
    expect(name, worst <= 0.10, wr);
  }

  printf("\n%d/%d tests passed\n", total - failed, total);
  return failed ? 1 : 0;
}
