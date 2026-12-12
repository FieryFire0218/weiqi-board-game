CXX       ?= g++
CXXFLAGS  ?= -std=c++17 -O2 -Wall -Wextra -pedantic -MMD -MP
INCLUDES  := -Isrc

SRC       := src/main.cpp src/board.cpp src/stone.cpp src/remote_state.cpp
SRC += src/startup.cpp src/status_panel.cpp
OUTDIR    := bin
OBJDIR    := $(OUTDIR)/obj
TARGET    := $(OUTDIR)/sfml-app
TEST_TARGET := $(OUTDIR)/rules-test
TEST_OBJ    := $(OBJDIR)/rules_test.o

# Try pkg-config first, fall back to explicit libs
SFML_FLAGS := $(shell pkg-config --cflags --libs sfml-graphics sfml-window sfml-system sfml-network 2>/dev/null)
ifeq ($(strip $(SFML_FLAGS)),)
  SFML_FLAGS := -lsfml-graphics -lsfml-window -lsfml-system -lsfml-network
endif

OBJS := $(patsubst src/%.cpp,$(OBJDIR)/%.o,$(SRC))
DEPS := $(OBJS:.o=.d)

.PHONY: all run clean debug

all: $(TARGET)

$(TARGET): $(OBJS) | $(OUTDIR)
	$(CXX) $(OBJS) -o $@ $(SFML_FLAGS) -pthread

$(OBJDIR)/%.o: src/%.cpp | $(OBJDIR)
	$(CXX) $(CXXFLAGS) -pthread $(INCLUDES) -c $< -o $@

$(OUTDIR) $(OBJDIR):
	mkdir -p $@

.PHONY: test
test: $(TEST_TARGET)
	./$(TEST_TARGET)

$(TEST_TARGET): $(TEST_OBJ) $(OBJDIR)/board.o $(OBJDIR)/stone.o $(OBJDIR)/remote_state.o $(OBJDIR)/status_panel.o | $(OUTDIR)
	$(CXX) $(CXXFLAGS) $^ -o $@ $(SFML_FLAGS)

$(TEST_OBJ): tests/rules_test.cpp | $(OBJDIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c $< -o $@

run: $(TARGET)
	./$(TARGET)

debug: CXXFLAGS += -g -O0
debug: clean all

clean:
	rm -rf $(OBJDIR) $(TARGET) $(TEST_TARGET)

-include $(DEPS) $(TEST_OBJ:.o=.d)