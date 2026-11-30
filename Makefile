# Unspilt build.
#   make                 host build (Linux, gcc): offline tools and unit tests
#   make test            run the C unit tests and the C-vs-Python equivalence check
#   make qnx ARCH=x86_64 QNX 8.0 build for the QEMU target   (needs: source qnxsdp-env.sh)
#   make qnx ARCH=aarch64le                for the Raspberry Pi 4
#
# QNX builds use qcc from QNX SDP 8.0 (gcc 12 backend): -Vgcc_ntox86_64 / -Vgcc_ntoaarch64le.

ARCH    ?= x86_64
COMMON  := src/common/emg_features.c src/common/lda.c src/common/grip_controller.c src/common/unsp_stream.c
CFLAGS  ?= -O2 -g -Wall -Wextra -Werror -std=gnu11
INC     := -Isrc/common

HOST_OUT := build/host
QNX_OUT  := build/qnx-$(ARCH)

.PHONY: all host test qnx clean

all: host

host: $(HOST_OUT)/offline_replay $(HOST_OUT)/test_controller $(HOST_OUT)/test_faults $(HOST_OUT)/train_model $(HOST_OUT)/test_grips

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

test: host
	$(HOST_OUT)/test_controller
	$(HOST_OUT)/test_faults
	$(HOST_OUT)/test_grips
	./scripts/check_equivalence.sh $(HOST_OUT)/offline_replay
	./scripts/check_trainer.sh $(HOST_OUT)

# ---- QNX 8.0 ----
QCC_V_x86_64   := gcc_ntox86_64
QCC_V_aarch64le := gcc_ntoaarch64le
QCC            := qcc -V$(QCC_V_$(ARCH))
QNX_BINS       := emgd decoder handd offline_replay emgctl train_model calibrate unspilt-web secprobe handtest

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
