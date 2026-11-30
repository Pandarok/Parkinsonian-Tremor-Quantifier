// tremor_dsp.h — shared tremor-analysis pipeline.
//
// Used by both firmware sketches and by the host-side tests in /tests.
// The copies in code/esp32s3_hardware/ and code/wokwi_simulation/ must stay
// identical (the test suite checks this).
//
// Pipeline for one window of SAMPLES 3-axis accelerometer readings:
//   1. Remove the mean of each axis separately. This removes gravity whatever
//      the sensor orientation, while keeping the oscillation itself.
//      (Taking |a| first would turn tremor perpendicular to gravity into a
//      tiny signal at twice the real frequency.)
//   2. Hamming window + FFT for each axis; sum the power spectra of the three
//      axes, which gives an orientation-independent spectrum.
//   3. Search the peak only inside [BAND_MIN_HZ, BAND_MAX_HZ], so slow
//      voluntary movement (< 2 Hz) cannot mask the tremor.
//   4. Parabolic interpolation for sub-bin frequency accuracy.
//   5. Noise-floor threshold and exponential moving average.
#pragma once

#include <math.h>
#include <stdint.h>
#include <arduinoFFT.h>  // v2.x

namespace tremor {

const uint16_t SAMPLES = 128;            // FFT size (power of two)
const double SAMPLING_HZ = 50.0;         // sampling rate
const uint32_t SAMPLE_PERIOD_US = 20000; // 1e6 / SAMPLING_HZ

const double BAND_MIN_HZ = 2.0;     // peak search band
const double BAND_MAX_HZ = 12.0;
const double TREMOR_MIN_HZ = 4.0;   // Parkinsonian resting tremor band
const double TREMOR_MAX_HZ = 6.0;
const double AMP_THRESHOLD = 0.15;  // m/s^2, below this the reading is 0 Hz
const double EMA_ALPHA = 0.4;       // weight of the newest reading

struct Result {
  double rawFreq;    // peak frequency of this window, Hz
  double amplitude;  // estimated oscillation amplitude at the peak, m/s^2
  double shownFreq;  // smoothed frequency to display (0 = no tremor signal)
  bool tremor;       // shownFreq inside the tremor band
};

class Analyzer {
 public:
  Analyzer() : fft_(re_, im_, SAMPLES, SAMPLING_HZ) {}

  // ax, ay, az: SAMPLES readings each, in m/s^2.
  Result process(const float *ax, const float *ay, const float *az) {
    for (uint16_t k = 0; k < SAMPLES / 2; k++) power_[k] = 0.0;
    accumulateAxis(ax);
    accumulateAxis(ay);
    accumulateAxis(az);

    const uint16_t kMin = (uint16_t)ceil(BAND_MIN_HZ * SAMPLES / SAMPLING_HZ);
    uint16_t kMax = (uint16_t)floor(BAND_MAX_HZ * SAMPLES / SAMPLING_HZ);
    if (kMax > SAMPLES / 2 - 2) kMax = SAMPLES / 2 - 2;

    uint16_t k = kMin;
    double peakPow = -1.0;
    for (uint16_t i = kMin; i <= kMax; i++) {
      if (power_[i] > peakPow) { peakPow = power_[i]; k = i; }
    }

    const double a = sqrt(power_[k - 1]);
    const double b = sqrt(power_[k]);
    const double c = sqrt(power_[k + 1]);
    double delta = 0.0;
    const double denom = a - 2.0 * b + c;
    if (denom != 0.0) delta = 0.5 * (a - c) / denom;
    if (delta > 0.5) delta = 0.5;
    if (delta < -0.5) delta = -0.5;

    Result r;
    r.rawFreq = (k + delta) * SAMPLING_HZ / SAMPLES;
    r.amplitude = 2.0 * b / (SAMPLES * 0.54);  // 0.54 = Hamming coherent gain

    if (r.amplitude < AMP_THRESHOLD) {
      shown_ = 0.0;
    } else if (shown_ == 0.0) {
      shown_ = r.rawFreq;
    } else {
      shown_ = (1.0 - EMA_ALPHA) * shown_ + EMA_ALPHA * r.rawFreq;
    }
    r.shownFreq = shown_;
    r.tremor = (shown_ >= TREMOR_MIN_HZ && shown_ <= TREMOR_MAX_HZ);
    return r;
  }

  void reset() { shown_ = 0.0; }

 private:
  void accumulateAxis(const float *v) {
    double mean = 0.0;
    for (uint16_t i = 0; i < SAMPLES; i++) mean += v[i];
    mean /= SAMPLES;
    for (uint16_t i = 0; i < SAMPLES; i++) {
      re_[i] = v[i] - mean;
      im_[i] = 0.0;
    }
    fft_.windowing(FFTWindow::Hamming, FFTDirection::Forward);
    fft_.compute(FFTDirection::Forward);
    fft_.complexToMagnitude();
    for (uint16_t k = 0; k < SAMPLES / 2; k++) power_[k] += re_[k] * re_[k];
  }

  double re_[SAMPLES];
  double im_[SAMPLES];
  double power_[SAMPLES / 2];
  ArduinoFFT<double> fft_;
  double shown_ = 0.0;
};

}  // namespace tremor
