# Unspilt build.
#   make                 host build (Linux, gcc): offline tools and unit tests
#   make test-unit       the C unit tests only: needs nothing but a C compiler
#   make test            the unit tests, then the C-vs-Python equivalence check over every
#                        exported stream (needs streams/, see README, How to run it, step 1; and Python
#                        with requirements.txt, taken from .venv when there is one)
#   make qnx ARCH=x86_64 QNX 8.0 build for the QEMU target   (needs: source qnxsdp-env.sh)
#   make qnx ARCH=aarch64le                for the Raspberry Pi 4
#
# QNX builds use qcc from QNX SDP 8.0 (gcc 12 backend): -Vgcc_ntox86_64 / -Vgcc_ntoaarch64le.

ARCH    ?= x86_64
COMMON  := src/common/emg_features.c src/common/lda.c src/common/grip_controller.c src/common/unsp_stream.c \
           src/common/decision_gate.c
PYTHON  ?= $(if $(wildcard .venv/bin/python),.venv/bin/python,python3)
export PYTHON
CFLAGS  ?= -O2 -g -Wall -Wextra -Werror -std=gnu11
INC     := -Isrc/common

HOST_OUT := build/host
QNX_OUT  := build/qnx-$(ARCH)

.PHONY: all host test test-unit qnx clean

all: host

host: $(HOST_OUT)/offline_replay $(HOST_OUT)/test_controller $(HOST_OUT)/test_faults $(HOST_OUT)/train_model $(HOST_OUT)/test_grips \
      $(HOST_OUT)/test_gate \
      $(HOST_OUT)/test_screen $(HOST_OUT)/screen_preview

# The Pi's own screen (src/screen/): the words are tested on the host, and screen_preview draws
# the same frames to images (python3 host/screen_assets.py makes the fonts and paintings first).
SCREEN_SRC := src/screen/render.c src/screen/narrate.c
SCREEN_INC := -Isrc/screen -Ithird_party/stb

$(HOST_OUT)/test_screen: tests/test_screen.c src/screen/narrate.c src/screen/narrate.h
	@mkdir -p $(HOST_OUT)
	$(CC) $(CFLAGS) -Isrc/screen -o $@ tests/test_screen.c src/screen/narrate.c -lm

# stb_truetype is third-party code: built on its own, with its warnings off
build/obj-host/stb_impl.o: src/screen/stb_impl.c third_party/stb/stb_truetype.h
	@mkdir -p build/obj-host
	$(CC) -O2 -w -Ithird_party/stb -c -o $@ $<

$(HOST_OUT)/screen_preview: src/tools/screen_preview.c $(SCREEN_SRC) src/screen/*.h build/obj-host/stb_impl.o
	@mkdir -p $(HOST_OUT)
	$(CC) $(CFLAGS) $(SCREEN_INC) -o $@ src/tools/screen_preview.c $(SCREEN_SRC) build/obj-host/stb_impl.o -lm

$(HOST_OUT)/test_grips: tests/test_grips.c src/handd/hand_output.c src/handd/hand_output.h src/common/grip_controller.c
	@mkdir -p $(HOST_OUT)
	$(CC) $(CFLAGS) $(INC) -Isrc/handd -o $@ tests/test_grips.c src/handd/hand_output.c src/common/grip_controller.c

$(HOST_OUT)/train_model: src/tools/train_model.c src/common/lda_train.c $(COMMON) src/common/*.h
	@mkdir -p $(HOST_OUT)
	$(CC) $(CFLAGS) $(INC) -o $@ src/tools/train_model.c src/common/lda_train.c $(COMMON) -lm

$(HOST_OUT)/test_faults: tests/test_faults.c src/decoder/faults.c src/decoder/faults.h
	@mkdir -p $(HOST_OUT)
	$(CC) $(CFLAGS) -Isrc/decoder -o $@ tests/test_faults.c src/decoder/faults.c

$(HOST_OUT)/offline_replay: src/tools/offline_replay.c $(COMMON) src/common/*.h
	@mkdir -p $(HOST_OUT)
	$(CC) $(CFLAGS) $(INC) -o $@ src/tools/offline_replay.c $(COMMON) -lm

$(HOST_OUT)/test_controller: tests/test_controller.c src/common/grip_controller.c src/common/*.h
	@mkdir -p $(HOST_OUT)
	$(CC) $(CFLAGS) $(INC) -o $@ tests/test_controller.c src/common/grip_controller.c

$(HOST_OUT)/test_gate: tests/test_gate.c src/common/decision_gate.c src/common/*.h
	@mkdir -p $(HOST_OUT)
	$(CC) $(CFLAGS) $(INC) -o $@ tests/test_gate.c src/common/decision_gate.c -lm

test-unit: host
	$(HOST_OUT)/test_controller
	$(HOST_OUT)/test_gate
	$(HOST_OUT)/test_screen
	$(HOST_OUT)/test_faults
	$(HOST_OUT)/test_grips

test: test-unit
	@test -n "$$(ls streams/s*.unsp 2>/dev/null)" || { echo "make test: no streams/ here. The unit tests above passed; the equivalence check needs the exported streams (README, How to run it, step 1)."; exit 1; }
	./scripts/check_equivalence.sh $(HOST_OUT)/offline_replay
	./scripts/check_trainer.sh $(HOST_OUT)

# ---- QNX 8.0 ----
QCC_V_x86_64   := gcc_ntox86_64
QCC_V_aarch64le := gcc_ntoaarch64le
QCC            := qcc -V$(QCC_V_$(ARCH))
QNX_BINS       := emgd decoder handd offline_replay emgctl train_model calibrate unspilt-web secprobe handtest unspilt-screen

build/obj-$(ARCH)/stb_impl.o: src/screen/stb_impl.c third_party/stb/stb_truetype.h
	@mkdir -p build/obj-$(ARCH)
	$(QCC) -O2 -w -Ithird_party/stb -c -o $@ $<

$(QNX_OUT)/unspilt-screen: src/screen/unspilt_screen.c $(SCREEN_SRC) src/screen/*.h src/common/*.h build/obj-$(ARCH)/stb_impl.o
	@mkdir -p $(QNX_OUT)
	$(QCC) $(CFLAGS) $(INC) $(SCREEN_INC) -o $@ src/screen/unspilt_screen.c $(SCREEN_SRC) build/obj-$(ARCH)/stb_impl.o -lscreen -lm

$(QNX_OUT)/handtest: src/tools/handtest.c src/handd/hand_output.c src/handd/hand_output.h src/common/grip_controller.c src/common/*.h
	@mkdir -p $(QNX_OUT)
	$(QCC) $(CFLAGS) $(INC) -Isrc/handd -o $@ src/tools/handtest.c src/handd/hand_output.c src/common/grip_controller.c

$(QNX_OUT)/secprobe: src/tools/secprobe.c
	@mkdir -p $(QNX_OUT)
	$(QCC) $(CFLAGS) -o $@ src/tools/secprobe.c

$(QNX_OUT)/calibrate: src/tools/calibrate.c src/common/lda_train.c $(COMMON) src/common/*.h
	@mkdir -p $(QNX_OUT)
	$(QCC) $(CFLAGS) $(INC) -o $@ src/tools/calibrate.c src/common/lda_train.c $(COMMON) -lm

$(QNX_OUT)/unspilt-web: src/tools/unspilt_web.c src/common/*.h
	@mkdir -p $(QNX_OUT)
	$(QCC) $(CFLAGS) $(INC) -o $@ src/tools/unspilt_web.c -lsocket -lm

$(QNX_OUT)/train_model: src/tools/train_model.c src/common/lda_train.c $(COMMON) src/common/*.h
	@mkdir -p $(QNX_OUT)
	$(QCC) $(CFLAGS) $(INC) -o $@ src/tools/train_model.c src/common/lda_train.c $(COMMON) -lm

qnx: $(addprefix $(QNX_OUT)/,$(QNX_BINS))

$(QNX_OUT)/emgd: src/emgd/*.c src/emgd/*.h $(COMMON) src/common/*.h
	@mkdir -p $(QNX_OUT)
	$(QCC) $(CFLAGS) $(INC) -Isrc/emgd -o $@ src/emgd/*.c $(COMMON) -lm

$(QNX_OUT)/decoder: src/decoder/*.c src/decoder/*.h $(COMMON) src/common/*.h
	@mkdir -p $(QNX_OUT)
	$(QCC) $(CFLAGS) $(INC) -Isrc/decoder -o $@ src/decoder/*.c $(COMMON) -lm

$(QNX_OUT)/handd: src/handd/*.c src/handd/*.h $(COMMON) src/common/*.h
	@mkdir -p $(QNX_OUT)
	$(QCC) $(CFLAGS) $(INC) -Isrc/handd -o $@ src/handd/*.c $(COMMON) -lm -lslog2

$(QNX_OUT)/emgctl: src/tools/emgctl.c src/common/emg_dcmd.h
	@mkdir -p $(QNX_OUT)
	$(QCC) $(CFLAGS) $(INC) -o $@ src/tools/emgctl.c

$(QNX_OUT)/offline_replay: src/tools/offline_replay.c $(COMMON) src/common/*.h
	@mkdir -p $(QNX_OUT)
	$(QCC) $(CFLAGS) $(INC) -o $@ src/tools/offline_replay.c $(COMMON) -lm

clean:
	rm -rf build
