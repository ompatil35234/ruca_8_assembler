CXX = clang++
CXXFLAGS = -Wall

TARGET = r8ec
OBJECTS = build/main.o build/tokenizer.o

all: $(TARGET)

build:
	mkdir -p build

build/main.o: main.cpp common.hpp | build
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/tokenizer.o: tokenizer.cpp common.hpp | build
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(TARGET): $(OBJECTS)
	$(CXX) $(OBJECTS) -o $@

clean:
	rm -rf build $(TARGET)

.PHONY: all clean

