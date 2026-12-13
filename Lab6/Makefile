CXX      = g++
CXXFLAGS = -std=c++17 -Wall -O2
TARGET =lab6
SRCS = main.cpp feedback.cpp output.cpp
OBJS = $(SRCS:.cpp=.o)
all: $(TARGET)
$(TARGET): $(OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $^
%.o: %.cpp scheduler.hpp
	$(CXX) $(CXXFLAGS) -c $< -o $@
clean:
	rm -f $(TARGET) $(OBJS)
.PHONY: all clean
