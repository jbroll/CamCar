# Makefile for CamCar project

PYTHON=python3
ARDUINO_CLI=arduino-cli

# What the firmware does: car (camera, motors, joystick UI; default), camera
# (camera only) or presence (camera that reports whether someone is in the room).
# Any profile builds for any TARGET.
PROFILE ?= car

# Board target: s3 (Freenove ESP32-S3-WROOM CAM, default) or cam (AI-Thinker
# ESP32-CAM). Override per-invocation, e.g. `make upload TARGET=cam`.
TARGET ?= s3
ifeq ($(TARGET),cam)
  # min_spiffs gives dual 1.9MB OTA app slots on the AI-Thinker's 4MB flash
  # (binary ~1.4MB fits with headroom), enabling the same web /update OTA as
  # the S3. One-time USB flash needed to lay down the OTA table.
  # FlashMode=dio: some AI-Thinker modules ship a flash chip without the QIE
  # bit, and a QIO build boot-loops in flash init ("Failed to set QIE bit").
  # DIO boots everywhere; flash-speed cost is negligible.
  BOARD = esp32:esp32:esp32cam:PartitionScheme=min_spiffs,FlashMode=dio
  PORT ?= /dev/ttyUSB0
else
  BOARD = esp32:esp32:esp32s3:PSRAM=opi,FlashSize=16M,PartitionScheme=custom
  PORT ?= /dev/ttyACM0
endif

# The esp32 core's "custom" PartitionScheme reads ./partitions.csv from the
# sketch dir. Keep the source of truth in partitions/ and copy it in at build
# time (the root copy is a gitignored build artifact). S3 target only; the
# AI-Thinker CAM keeps its default scheme.
PARTITION_SRC := partitions/camcar_ota_16MB.csv
ifeq ($(TARGET),cam)
# The cam uses a built-in scheme (min_spiffs). A sketch-dir partitions.csv would
# OVERRIDE the FQBN PartitionScheme in the esp32 core, so a leftover one from a
# prior S3 build must be removed first.
PARTITION_DEP := no-partitions-csv
else
PARTITION_DEP := partitions.csv
endif
BAUD=115200

INO_FILE=CamCar.ino

WEBROOT=webroot
WEBROOT_FILES := $(wildcard $(WEBROOT)/*)
CAR_ONLY_FILES := $(addprefix $(WEBROOT)/, joystick.js drive.js drive.css)
PRESENCE_ONLY_FILES := $(addprefix $(WEBROOT)/, presence.js presence.css)
ifneq ($(PROFILE),car)
WEBROOT_FILES := $(filter-out $(CAR_ONLY_FILES), $(WEBROOT_FILES))
endif
ifneq ($(PROFILE),presence)
WEBROOT_FILES := $(filter-out $(PRESENCE_ONLY_FILES), $(WEBROOT_FILES))
endif
GEN=src/gen
GEN_FILES := $(patsubst $(WEBROOT)/%, $(GEN)/%_file.cpp, $(WEBROOT_FILES))
GEN_ENTRIES := $(GEN)/file-entries.cpp
ENV_FILE := .env
GEN_SECRETS := $(GEN)/secrets.h
GEN_PROFILE := $(GEN)/profile.h

# One folder per combination, so that builds don't overwrite each other.
OUT := build/$(TARGET)-$(PROFILE)

.PHONY: all clean build build-all install upload monitor test test-unit upload-ota

# Functional tests run against a *live* board over the network. Override the
# target with HOST, e.g. `make test HOST=camcar-840d8e.local` (the AI-Thinker)
# or `make test HOST=192.168.1.240`. Extra flags via TESTFLAGS, e.g.
# `make test TESTFLAGS="--with-xclk --clients 8"`.
HOST ?= camcar-f0f5bd.local
TESTFLAGS ?=

all: build

install:
	$(ARDUINO_CLI) core update-index
	$(ARDUINO_CLI) core install esp32:esp32
	$(ARDUINO_CLI) lib install ESP32Servo
	$(ARDUINO_CLI) lib install "Async TCP"
	$(ARDUINO_CLI) lib install "ESP Async WebServer"

# Vendored, in-repo libraries not in the Arduino registry (e.g. Micro-RTSP,
# patched for runtime resolution changes). Each subdir is a library.
VENDOR_LIBS := libraries

partitions.csv: $(PARTITION_SRC)
	cp $(PARTITION_SRC) partitions.csv

.PHONY: no-partitions-csv
no-partitions-csv:
	rm -f partitions.csv

build: gen-sources $(PARTITION_DEP)
	$(ARDUINO_CLI) compile --fqbn $(BOARD) --libraries $(VENDOR_LIBS) \
	  --build-path $(CURDIR)/$(OUT)/work --output-dir $(OUT) $(INO_FILE)

build-all:
	$(MAKE) build TARGET=s3 PROFILE=car
	$(MAKE) build TARGET=s3 PROFILE=camera
	$(MAKE) build TARGET=s3 PROFILE=presence
	$(MAKE) build TARGET=cam PROFILE=car
	$(MAKE) build TARGET=cam PROFILE=camera
	$(MAKE) build TARGET=cam PROFILE=presence

upload: build
	$(ARDUINO_CLI) upload --fqbn $(BOARD) --port $(PORT) --input-dir $(OUT) $(INO_FILE)

# Wireless firmware update over WiFi: build, then POST the binary to the live
# board's /update endpoint (device password, no username). Override as needed:
#   make upload-ota HOST=camcar-f0f5bd.local DEVICE_PASS=secret
DEVICE_PASS ?= camcar

upload-ota: build
	curl --fail --progress-bar --user ":$(DEVICE_PASS)" \
	  -F firmware=@$(OUT)/$(INO_FILE).bin http://$(HOST)/update
	@echo "\nFirmware posted; board rebooting into new image."

monitor:
	$(ARDUINO_CLI) monitor --port $(PORT) --config "baudrate=$(BAUD),dtr=off,rts=off"

try: upload monitor

clean:
	rm -rf $(GEN)
	rm -rf build/
	rm -f *.bin
	rm -f *.elf
	rm -f partitions.csv

ports:
	$(ARDUINO_CLI) board list

.PHONY: FORCE
FORCE:

$(GEN_PROFILE): FORCE
	@./scripts/gen-profile.sh $(PROFILE)

$(GEN)/%_file.cpp: $(WEBROOT)/% $(GEN_PROFILE) scripts/file-entry.sh
	./scripts/file-entry.sh $< $(PROFILE)

$(GEN_ENTRIES): $(GEN_FILES)
	./scripts/file-system.sh

# Regenerate when .env changes; with no .env present this builds once with
# empty credential defaults (firmware then falls back to SoftAP setup mode).
$(GEN_SECRETS): $(wildcard $(ENV_FILE)) scripts/gen-secrets.sh $(GEN_PROFILE)
	./scripts/gen-secrets.sh

gen-sources: $(GEN_FILES) $(GEN_ENTRIES) $(GEN_SECRETS)

# Detector tests that run on this computer.
test-unit:
	mkdir -p build
	$(CXX) -std=c++17 -Wall -Wextra -O1 -o build/presence_test tests/unit/presence_test.cpp
	build/presence_test

# Functional tests against a live board (see HOST/TESTFLAGS above). Stdlib-only
# (plus ffmpeg for the RTSP tests, which skip cleanly if it is absent), so no
# venv or pip install is required.
test:
	DEVICE_PASS='$(DEVICE_PASS)' $(PYTHON) tests/functional.py --host $(HOST) $(TESTFLAGS)

