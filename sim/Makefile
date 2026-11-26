# Placa virtual (Ruta A): la App portable de firmware/hart_diy/src/app sobre el modelo
# eléctrico de la placa. 'make test' corre todos los guiones de pruebas/.
CXX ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wno-unused-parameter
FW = ../firmware/hart_diy
CORE_SRC = $(wildcard $(FW)/src/hart/*.cpp)
APP_SRC = $(wildcard $(FW)/src/app/*.cpp)
SIM_SRC = placa_virtual.cpp modelo_placa.cpp kv_archivo.cpp json_mini.cpp canal_hart.cpp
HDRS = $(wildcard *.h devices/*.h $(FW)/src/hart/*.h $(FW)/src/app/*.h $(FW)/src/hal/*.h) $(FW)/config.h
GUIONES = $(sort $(wildcard pruebas/*.txt))

all: placa_virtual

placa_virtual: $(SIM_SRC) $(APP_SRC) $(CORE_SRC) $(HDRS)
	$(CXX) $(CXXFLAGS) -o $@ $(SIM_SRC) $(APP_SRC) $(CORE_SRC) -lm -pthread

test: placa_virtual
	@fallas=0; for g in $(GUIONES); do ./placa_virtual --script $$g || fallas=1; done; exit $$fallas

clean:
	rm -f placa_virtual placa_virtual.exe

.PHONY: all test clean
