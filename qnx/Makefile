# RiderSOS - QNX 8.0 build. Requires the QNX SDP 8.0 environment:
#   source ~/qnx800/qnxsdp-env.sh
#   make                 # x86_64 (QEMU)
#   make ARCH=aarch64le  # Raspberry Pi 5 / automotive Arm SoCs
#
# SPDX-License-Identifier: MIT
ARCH ?= x86_64
ifeq ($(ARCH),x86_64)
  QCC_TARGET := gcc_ntox86_64
else ifeq ($(ARCH),aarch64le)
  QCC_TARGET := gcc_ntoaarch64le
else
  $(error ARCH must be x86_64 or aarch64le)
endif

CC      := qcc -V$(QCC_TARGET)
CFLAGS  ?= -O2 -g
CFLAGS  += -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Werror=implicit-function-declaration
OUT     := ../build/$(ARCH)
COMMON  := $(wildcard common/*.h)
DET     := common/detect.c
SIM     := common/sim.c

BINS := imud crashd sosd watchd webd infod ridesim crashlab hog

all: $(addprefix $(OUT)/,$(BINS))

$(OUT):
	mkdir -p $@

$(OUT)/imud: imud/imud.c $(COMMON) | $(OUT)
	$(CC) $(CFLAGS) -o $@ $< -lsocket -lm

$(OUT)/crashd: crashd/crashd.c $(DET) $(COMMON) | $(OUT)
	$(CC) $(CFLAGS) -o $@ $< $(DET) -lm -lslog2

$(OUT)/sosd: sosd/sosd.c common/sha256.c $(DET) $(COMMON) | $(OUT)
	$(CC) $(CFLAGS) -o $@ $< common/sha256.c $(DET) -lm -lslog2

$(OUT)/watchd: watchd/watchd.c $(COMMON) | $(OUT)
	$(CC) $(CFLAGS) -o $@ $<

$(OUT)/webd: webd/webd.c $(DET) $(SIM) $(COMMON) | $(OUT)
	$(CC) $(CFLAGS) -o $@ $< $(DET) $(SIM) -lsocket -lm

$(OUT)/infod: infod/infod.c $(COMMON) | $(OUT)
	$(CC) $(CFLAGS) -o $@ $< -lm

$(OUT)/ridesim: tools/ridesim.c $(SIM) $(COMMON) | $(OUT)
	$(CC) $(CFLAGS) -o $@ $< $(SIM) -lsocket -lm

$(OUT)/crashlab: tools/crashlab.c $(DET) $(SIM) $(COMMON) | $(OUT)
	$(CC) $(CFLAGS) -o $@ $< $(DET) $(SIM) -lm

$(OUT)/hog: tools/hog.c | $(OUT)
	$(CC) $(CFLAGS) -o $@ $<

lab: $(OUT)/crashlab

clean:
	rm -rf $(OUT)

.PHONY: all clean lab
