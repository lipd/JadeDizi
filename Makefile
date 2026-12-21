# GNU Make 3.81 or newer. The engine and renderer require only C++17.
CXX ?= c++
CXXFLAGS ?= -O3
PYTHON ?= python3
BUILD := Build
INCLUDES := -ISource/Engine -ISource/IO
COMMON := -std=c++17 -Wall -Wextra $(INCLUDES)
COMPILE = $(CXX) $(CPPFLAGS) $(CXXFLAGS) $(COMMON)
ENGINE := $(BUILD)/Dizi.o
IO := $(BUILD)/Sequence.o $(BUILD)/Wav.o
CORE := $(ENGINE) $(IO)
HEADERS := $(wildcard Source/Engine/*.h Source/IO/*.h)
CHECKS := Engine State Gesture Projection Recital Stage Sequence SequenceMock
TESTS := $(addprefix $(BUILD)/test-,$(CHECKS))

.PHONY: all render tone tones pipes test test-limits test-cli sanitize clean
.DELETE_ON_ERROR:
all: render
render: $(BUILD)/jade-render

$(BUILD):
	mkdir -p "$@"

$(BUILD)/Dizi.o: Source/Engine/Dizi.cpp $(wildcard Source/Engine/*.h) Makefile | $(BUILD)
	$(COMPILE) -c $< -o "$@"

$(BUILD)/%.o: Source/IO/%.cpp $(HEADERS) Makefile | $(BUILD)
	$(COMPILE) -c $< -o "$@"

$(BUILD)/jade-render: Source/CLI/Render.cpp $(CORE) $(HEADERS)
	$(COMPILE) $< $(CORE) $(LDFLAGS) -o "$@"

$(BUILD)/test-tones: Tests/RenderTones.cpp Tests/ToneFixtures.h $(CORE) $(HEADERS)
	$(COMPILE) $< $(CORE) $(LDFLAGS) -o "$@"

tone: $(BUILD)/test-tones
	$< $(BUILD)/Tones

tones: $(BUILD)/test-tones
	$< $(BUILD)/Tones --all

pipes: $(BUILD)/test-tones
	$< $(BUILD)/Tones --pipes

$(BUILD)/test-%: Tests/%Tests.cpp $(CORE) $(HEADERS)
	$(COMPILE) -UNDEBUG $< $(CORE) $(LDFLAGS) -o "$@"

$(BUILD)/test-State: Tests/StateTests.cpp Source/AU/AUQueue.h $(HEADERS) | $(BUILD)
	$(COMPILE) -UNDEBUG -ISource/AU -pthread $< $(LDFLAGS) -o "$@"

$(BUILD)/test-SequenceMock: Tests/SequenceTests.cpp $(IO) $(HEADERS)
	$(COMPILE) -UNDEBUG -DSEQUENCE_MOCK $< $(IO) $(LDFLAGS) -o "$@"

test: $(TESTS)
	@set -e; for t in $(TESTS); do echo "== $$t"; "$$t"; done

test-cli: $(BUILD)/jade-render $(BUILD)/test-tones
	Tests/CLITests.sh "$(BUILD)"

test-limits: $(BUILD)/test-Limit
	$<

sanitize:
	$(MAKE) BUILD=Build/sanitize CXXFLAGS="-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all" test

.PHONY: check-source test-source test-l10n source
check-source:
	$(PYTHON) -B Tools/source_archive.py

test-l10n:
	$(PYTHON) -B Tests/LocalizationTests.py

test-source:
	$(PYTHON) -B Tests/SourceArchiveTests.py

source:
	$(PYTHON) -B Tools/source_archive.py --zip --tar

clean:
	$(RM) -r Build

ifeq ($(shell uname -s),Darwin)
include Tools/mac.mk
endif
