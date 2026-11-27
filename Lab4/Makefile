# Lab 4 - POSIX bounded-buffer producer/consumer (Linux, C++17).
# Build: make
# Terminal 1: ./consumer 40
# Terminal 2: ./producer NATURALGAS 7.1 0.5 200 40
# More terminals/background jobs may run the same producer for other commodities.
# All processes use the same N. Producers started first wait for the consumer.
# The example's mean is 7.1 (the assignment's prose saying 0.5 is a typo).

CXX ?= g++
CPPFLAGS += -D_POSIX_C_SOURCE=200809L
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow
LDLIBS += -pthread -lrt

.PHONY: all clean help ipc-clean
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
	@echo 'Run up to 20 producers, all with the same buffer size.'
	@echo 'Ctrl+C/SIGTERM stops a process. Consumer exit removes its POSIX IPC objects.'
	@echo 'After SIGKILL: stop ALL lab processes, then run make ipc-clean.'
	@echo 'Prices use the supplied mean/stddev; averages use the latest 1 to 5 readings.'
	@echo 'Up/down arrows compare against the prior price/average; unchanged values have no arrow.'

# Linux recovery only. NEVER run while any lab producer/consumer is active.
# Ordinary shutdown cleans up automatically. These names are scoped to your UID.
ipc-clean:
	@echo 'Removing lab IPC objects for this UID; all lab processes must be stopped.'
	$(RM) /dev/shm/os_lab4_$$(id -u) /dev/shm/sem.os_lab4_$$(id -u)_mutex /dev/shm/sem.os_lab4_$$(id -u)_empty /dev/shm/sem.os_lab4_$$(id -u)_full
