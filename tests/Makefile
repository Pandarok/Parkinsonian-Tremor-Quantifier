# Host-side tests for the tremor DSP pipeline.
#   make -C tests        # fetch arduinoFFT, build and run the tests
#   make -C tests clean
ARDUINOFFT_TAG := v2.0.4
DEPS     := .deps
FFT_DIR  := $(DEPS)/arduinoFFT
CXX      ?= g++
CXXFLAGS := -std=c++17 -O2 -Wall -Wextra -I$(FFT_DIR)/src

.PHONY: test clean

test: dsp_test check_headers_identical
	./dsp_test

check_headers_identical:
	@cmp -s ../code/esp32s3_hardware/tremor_dsp.h ../code/wokwi_simulation/tremor_dsp.h \
	  && echo "[PASS] tremor_dsp.h copies are identical" \
	  || (echo "[FAIL] code/esp32s3_hardware/tremor_dsp.h and code/wokwi_simulation/tremor_dsp.h differ"; exit 1)

$(FFT_DIR)/src/arduinoFFT.cpp:
	git clone --quiet --depth 1 --branch $(ARDUINOFFT_TAG) https://github.com/kosme/arduinoFFT.git $(FFT_DIR)

dsp_test: dsp_test.cpp ../code/esp32s3_hardware/tremor_dsp.h $(FFT_DIR)/src/arduinoFFT.cpp
	$(CXX) $(CXXFLAGS) dsp_test.cpp $(FFT_DIR)/src/arduinoFFT.cpp -o $@

clean:
	rm -rf dsp_test $(DEPS)
