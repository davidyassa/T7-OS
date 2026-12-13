#pragma once

#include <cstddef>
#include <iosfwd>
#include <vector>

namespace lab6 {

// Keep processes in input order, including ties in arrival time.
struct Process {
    char name;
    int arrival;
    int serviceOrPriority;  // Service for 1–7, starting priority for 8.
};

struct Policy {
    int id;
    int quantum = 0;  // Used by RR (2) and Aging (8).
};

struct Schedule {
    Schedule(int horizon, std::size_t processCount)
        : running(horizon, -1), finish(processCount, -1) {}

    // running[t] is the input index on the CPU during [t, t+1), or -1 if idle.
    std::vector<int> running;
    // finish[i] is the exclusive completion time, or -1 if unfinished.
    std::vector<int> finish;
};

Schedule simulateFB1(const std::vector<Process>& processes, int horizon);
Schedule simulateFB2i(const std::vector<Process>& processes, int horizon);
// Aging runs for the full horizon with a positive quantum and no finish times.
Schedule simulateAging(const std::vector<Process>& processes, int horizon, int quantum);

void printTrace(std::ostream& out, Policy policy,
                const std::vector<Process>& processes, const Schedule& schedule);
// Stats applies to service-time policies (1–7).
void printStats(std::ostream& out, Policy policy,
                const std::vector<Process>& processes, const Schedule& schedule);

}  // namespace lab6
