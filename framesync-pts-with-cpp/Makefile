CXX = g++
CXXFLAGS = -std=c++17 -Wall -O2
LDFLAGS = $(shell pkg-config --libs gstreamer-1.0 gstreamer-app-1.0)
CXXFLAGS += $(shell pkg-config --cflags gstreamer-1.0 gstreamer-app-1.0)

TARGET = framesync_pts_cpp
SRC = main.cpp

all: $(TARGET)

$(TARGET): $(SRC)
	$(CXX) $(CXXFLAGS) -o $(TARGET) $(SRC) $(LDFLAGS)

clean:
	rm -f $(TARGET)

.PHONY: all clean
