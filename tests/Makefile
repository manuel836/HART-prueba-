# Pruebas del núcleo HART en PC (Linux/macOS/WSL o Windows con g++ de WinLibs/MSYS2)
CXX ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wno-unused-parameter
CORE = ../firmware/hart_diy/src/hart
SRC = $(CORE)/hart_fsk_tx.cpp $(CORE)/hart_fsk_rx.cpp $(CORE)/hart_link.cpp $(CORE)/hart_app.cpp $(CORE)/hart_describe.cpp \
      $(CORE)/hart_write.cpp $(CORE)/hart_write_guard.cpp $(CORE)/hart_trim.cpp $(CORE)/loop_power.cpp \
      $(CORE)/adc_type1.cpp $(CORE)/ads1115.cpp
# Aplicación portable (S1+): src/app sobre las interfaces de src/hal
APP = ../firmware/hart_diy/src/app
HAL = ../firmware/hart_diy/src/hal
APP_SRC = $(wildcard $(APP)/*.cpp)

all: hart_tests app_tests master_tests api_tests drv_tests hart_decode sketch_check

hart_tests: test_main.cpp sim_channel.h sim_device.h ../sim/devices/sim_device.h $(SRC) $(CORE)/*.h
	$(CXX) $(CXXFLAGS) -o $@ test_main.cpp $(SRC) -lm

hart_decode: ../tools/hart_decode.cpp $(SRC) $(CORE)/*.h
	$(CXX) $(CXXFLAGS) -o $@ ../tools/hart_decode.cpp $(SRC) -lm

app_tests: test_app.cpp fakes_hal.h $(APP_SRC) $(APP)/*.h $(HAL)/*.h $(SRC) $(CORE)/*.h ../firmware/hart_diy/config.h
	$(CXX) $(CXXFLAGS) -o $@ test_app.cpp $(APP_SRC) $(SRC) -lm

master_tests: test_master.cpp fake_bus.h ../sim/devices/sim_device.h $(APP_SRC) $(APP)/*.h $(HAL)/*.h $(SRC) $(CORE)/*.h ../firmware/hart_diy/config.h
	$(CXX) $(CXXFLAGS) -o $@ test_master.cpp $(APP_SRC) $(SRC) -lm

# API web (S3): rutas, enclavamientos, en vivo, exportación; solo lecturas en el lazo
api_tests: test_api.cpp fakes_hal.h fake_bus.h thread_worker.h ../sim/devices/sim_device.h $(APP_SRC) $(APP)/*.h $(HAL)/*.h $(SRC) $(CORE)/*.h ../firmware/hart_diy/config.h
	$(CXX) $(CXXFLAGS) -o $@ test_api.cpp $(APP_SRC) $(SRC) -lm -pthread

# Lo portable de los drivers del ESP32 (S6): bloques TYPE1 del ADC, tasa real, ADS1115
drv_tests: test_drivers.cpp $(SRC) $(CORE)/*.h ../firmware/hart_diy/config.h
	$(CXX) $(CXXFLAGS) -o $@ test_drivers.cpp $(SRC) -lm

test: hart_tests app_tests master_tests api_tests drv_tests sketch_check app_macro_check
	./hart_tests
	./app_tests
	./master_tests
	./api_tests
	./drv_tests
	./sketch_check

# El sketch + núcleo junto a las macros de Arduino-ESP32 (OUTPUT, HIGH, DISABLED, B0...)
sketch_check: arduino_stub/sketch_main.cpp arduino_stub/Arduino.h ../firmware/hart_diy/hart_diy.ino ../firmware/hart_diy/config.h $(SRC) $(CORE)/*.h $(APP)/core_selftest.*
	$(CXX) $(CXXFLAGS) -Iarduino_stub -I../firmware/hart_diy -o $@ arduino_stub/sketch_main.cpp $(APP)/core_selftest.cpp $(SRC) -lm

# src/app compilado con las macros de Arduino-ESP32: una colisión de nombres falla aquí, en la PC
app_macro_check:
	$(CXX) $(CXXFLAGS) -fsyntax-only -include arduino_stub/Arduino.h -Iarduino_stub $(APP_SRC)
	@echo "app_macro_check: src/app compila con las macros de Arduino-ESP32"

clean:
	rm -f hart_tests app_tests master_tests api_tests drv_tests hart_decode sketch_check
	rm -f hart_tests.exe app_tests.exe master_tests.exe api_tests.exe drv_tests.exe hart_decode.exe sketch_check.exe

.PHONY: all test clean app_macro_check
