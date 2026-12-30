# Golden-render test for the grain engine, built for the computer.
#   make -C tools test     render and compare with tools/golden/
#   make -C tools golden   record a new reference (only after a change meant to alter the sound)

CXX ?= c++
SRC_DIR = ../src
BUILD = build
# -ffp-contract=off: no fused multiply-add, so reorganised code computes the same
CXXFLAGS = -std=c++17 -O2 -ffp-contract=off -Wall -Wno-unused-private-field \
	-Ihost -I$(SRC_DIR) -I$(SRC_DIR)/core

ENGINE = $(SRC_DIR)/core/generator.cpp $(SRC_DIR)/core/vox.cpp $(SRC_DIR)/core/buffer.cpp \
	$(SRC_DIR)/core/adenv.cpp $(SRC_DIR)/core/hann.cpp $(SRC_DIR)/core/config.cpp

$(BUILD)/render_grains: render_grains.cpp $(ENGINE) $(wildcard $(SRC_DIR)/core/*.h) $(wildcard host/*.h)
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) render_grains.cpp $(ENGINE) -o $@

$(BUILD)/overdub_forward: overdub_forward.cpp $(wildcard $(SRC_DIR)/core/*.h)
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -fsanitize=float-divide-by-zero,float-cast-overflow -fno-sanitize-recover=all $(filter %.cpp,$^) -o $@

.PHONY: test-forward
test-forward: $(BUILD)/overdub_forward
	./$<

test: test-forward

test: $(BUILD)/render_grains
	./$(BUILD)/render_grains golden check

golden: $(BUILD)/render_grains
	./$(BUILD)/render_grains golden record

clean:
	rm -rf $(BUILD)

.PHONY: test golden clean

$(BUILD)/overdub_reverse: overdub_reverse.cpp $(SRC_DIR)/core/buffer.cpp $(SRC_DIR)/core/hann.cpp $(wildcard $(SRC_DIR)/core/*.h)
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) $(filter %.cpp,$^) -o $@

.PHONY: test-reverse
test-reverse: $(BUILD)/overdub_reverse
	./$<

test: test-reverse
