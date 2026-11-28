CXX     = g++
WARN    = -Wall -Wextra -Wpedantic
CXXFLAGS  =  -std=c++17 $(WARN) -g
LDFLAGS =
LDLIBS  =

SRC_DIR   = src
INC_DIR   = include
BUILD_DIR = build

TARGET = $(BUILD_DIR)/rr_sim

SRC = $(wildcard $(SRC_DIR)/*.cpp)
OBJ = $(SRC:$(SRC_DIR)/%.cpp=$(BUILD_DIR)/%.o)
DEP = $(OBJ:.o=.d)

CPPFLAGS += -I$(INC_DIR) -MMD -MP

.PHONY: all clean run debug

all: $(TARGET)

$(TARGET): $(OBJ)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS) $(LDLIBS)

$(BUILD_DIR)/%.o: $(SRC_DIR)/%.cpp | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c -o $@ $<

$(BUILD_DIR):
	mkdir -p $@

-include $(DEP)

run: $(TARGET)
	./$(TARGET)

debug: clean
	$(MAKE) $(TARGET) CXXFLAGS="$(CXXFLAGS) -O0 -DDEBUG -fsanitize=address,undefind"
			  LDFLAGS="$(LDFLAGS) -fsanitize=address,undefind"

clean:
	rm -rf $(BUILD_DIR)
