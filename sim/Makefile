# Placa virtual (Ruta A): la App portable de firmware/hart_diy/src/app sobre el modelo
# eléctrico de la placa. 'make test' corre todos los guiones de pruebas/.
CXX ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wno-unused-parameter
FW = ../firmware/hart_diy
CORE_SRC = $(wildcard $(FW)/src/hart/*.cpp)
APP_SRC = $(wildcard $(FW)/src/app/*.cpp)
SIM_SRC = placa_virtual.cpp modelo_placa.cpp kv_archivo.cpp json_mini.cpp canal_hart.cpp phy_analogica.cpp
HDRS = $(wildcard *.h devices/*.h ../tests/sim_channel.h $(FW)/src/hart/*.h $(FW)/src/app/*.h $(FW)/src/hal/*.h) $(FW)/config.h
# Servidor web (cpp-httplib): su propia unidad de compilación, se compila una sola vez
WEB_OBJ = servidor_web.o
LIBS = -lm -pthread
ifeq ($(OS),Windows_NT)
  LIBS += -lws2_32
endif
GUIONES = $(sort $(wildcard pruebas/*.txt))

all: placa_virtual

placa_virtual: $(SIM_SRC) $(APP_SRC) $(CORE_SRC) $(HDRS) $(WEB_OBJ)
	$(CXX) $(CXXFLAGS) -o $@ $(SIM_SRC) $(APP_SRC) $(CORE_SRC) $(WEB_OBJ) $(LIBS)

$(WEB_OBJ): servidor_web.cpp servidor_web.h third_party/cpp-httplib/httplib.h
	$(CXX) $(CXXFLAGS) -c -o $@ servidor_web.cpp

# Capturas que deja pruebas/s2_ruido.txt ('cap 1' + 'sim captura') y lo que debe decodificar
CAP_STX = capturas/s2_autoprueba.txt
CAP_ACK = capturas/s2_banco.txt capturas/s2_ruido_alto.txt

test: guiones capturas persistencia

# Los ajustes y la calibración sobreviven a reiniciar placa_virtual (otro proceso, mismo --kv)
PERSIST_KV = capturas/kv_persistencia.json
persistencia: placa_virtual
	@mkdir -p capturas && rm -f $(PERSIST_KV)
	@./placa_virtual --kv $(PERSIST_KV) --script pruebas/persistencia/1_guardar.txt
	@test -f $(PERSIST_KV) || { echo "FALLA: no se creo $(PERSIST_KV)"; exit 1; }
	@./placa_virtual --kv $(PERSIST_KV) --script pruebas/persistencia/2_verificar.txt

guiones: placa_virtual
	@fallas=0; for g in $(GUIONES); do ./placa_virtual --script $$g || fallas=1; done; exit $$fallas

# tools/hart_decode (el núcleo del firmware en C++) debe decodificar las capturas sin errores
capturas: guiones ../tests/hart_decode
	@for c in $(CAP_STX) $(CAP_ACK); do \
	  echo "== tools/hart_decode $$c"; ../tests/hart_decode $$c > $$c.decod || exit 1; \
	  grep -E "OK  |^bytes" $$c.decod; \
	  grep -q "tramas con error 0" $$c.decod || { echo "FALLA: tramas con error en $$c"; exit 1; }; \
	done
	@for c in $(CAP_STX); do grep -q "OK  STX" $$c.decod || { echo "FALLA: no se decodifico el eco en $$c"; exit 1; }; done
	@for c in $(CAP_ACK); do grep -q "OK  ACK" $$c.decod || { echo "FALLA: no se decodifico la respuesta en $$c"; exit 1; }; done
	@echo "capturas: tools/hart_decode decodifica las 3 capturas"

# Lo mismo con tools/analyze_capture.py (requiere numpy, scipy, matplotlib)
capturas-py:
	@test -f capturas/s2_banco.txt || $(MAKE) --no-print-directory guiones
	@for c in $(CAP_STX) $(CAP_ACK); do \
	  echo "== tools/analyze_capture.py $$c"; python3 ../tools/analyze_capture.py $$c > $$c.py.txt || exit 1; \
	  grep -E "OK  |^bytes|AVISO" $$c.py.txt; \
	  grep -q "OK  " $$c.py.txt || { echo "FALLA: analyze_capture.py no decodifico $$c"; exit 1; }; \
	  ! grep -q "ERR " $$c.py.txt || { echo "FALLA: tramas con error en $$c"; exit 1; }; \
	done
	@for c in $(CAP_ACK); do grep -q "OK  ACK" $$c.py.txt || { echo "FALLA: sin respuesta decodificada en $$c"; exit 1; }; done
	@echo "capturas-py: tools/analyze_capture.py decodifica las 3 capturas"

# El servidor web REAL (cpp-httplib) en tiempo real, con peticiones HTTP (Python sin extras)
web-test: placa_virtual
	python3 prueba_web.py

# La página: web/index.html -> ../firmware/hart_diy/src/app/ui_page.h (la cabecera va en el repo)
ui-check:
	python3 ../tools/gen_ui_page.py --check

../tests/hart_decode:
	$(MAKE) -C ../tests hart_decode

clean:
	rm -f placa_virtual placa_virtual.exe $(WEB_OBJ)
	rm -rf capturas

.PHONY: all test guiones capturas persistencia capturas-py web-test ui-check clean
