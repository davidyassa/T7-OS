# Lab 4 - POSIX bounded-buffer producer/consumer
# make
# ./consumer 40
# ./producer NATURALGAS 7.1 0.5 200 40


CXX ?= g++
CPPFLAGS += -D_POSIX_C_SOURCE=200809L
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wpedantic -Wshadow
LDLIBS += -pthread -lrt

.PHONY: all clean help
.DELETE_ON_ERROR:

all: producer consumer

producer: producer.cpp
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(LDFLAGS) $< -o $@ $(LDLIBS)

consumer: consumer.cpp
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(LDFLAGS) $< -o $@ $(LDLIBS)

clean:
	$(RM) producer consumer

help:
	@echo 'Build: make'
	@echo 'Terminal 1: ./consumer 40'
	@echo 'Terminal 2: ./producer NATURALGAS 7.1 0.5 200 40'
	@echo 'Every process must use the same buffer size. Ctrl+C stops one.'
	@echo 'If the consumer was kill -9ed: rm /dev/shm/*os_lab4_*'
