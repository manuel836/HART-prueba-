# Pruebas del núcleo HART en PC (Linux/macOS/WSL o Windows con g++ de WinLibs/MSYS2)
CXX ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wno-unused-parameter
CORE = ../firmware/hart_diy/src/hart
SRC = $(CORE)/hart_fsk_tx.cpp $(CORE)/hart_fsk_rx.cpp $(CORE)/hart_link.cpp $(CORE)/hart_app.cpp $(CORE)/hart_describe.cpp \
      $(CORE)/hart_write.cpp $(CORE)/hart_write_guard.cpp $(CORE)/hart_trim.cpp $(CORE)/loop_power.cpp

all: hart_tests hart_decode sketch_check

hart_tests: test_main.cpp sim_channel.h sim_device.h $(SRC) $(CORE)/*.h
	$(CXX) $(CXXFLAGS) -o $@ test_main.cpp $(SRC) -lm

hart_decode: ../tools/hart_decode.cpp $(SRC) $(CORE)/*.h
	$(CXX) $(CXXFLAGS) -o $@ ../tools/hart_decode.cpp $(SRC) -lm

test: hart_tests sketch_check
	./hart_tests
	./sketch_check

# El sketch + núcleo junto a las macros de Arduino-ESP32 (OUTPUT, HIGH, DISABLED, B0...)
sketch_check: arduino_stub/sketch_main.cpp arduino_stub/Arduino.h ../firmware/hart_diy/hart_diy.ino ../firmware/hart_diy/config.h $(SRC) $(CORE)/*.h
	$(CXX) $(CXXFLAGS) -Iarduino_stub -I../firmware/hart_diy -o $@ arduino_stub/sketch_main.cpp $(SRC) -lm

clean:
	rm -f hart_tests hart_decode sketch_check hart_tests.exe hart_decode.exe sketch_check.exe

.PHONY: all test clean
