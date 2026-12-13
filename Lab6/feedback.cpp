#include "scheduler.hpp"

#include <algorithm>
#include <deque>
#include <limits>
#include <map>

namespace lab6 {

namespace {

Schedule simulateFeedback(const std::vector<Process>& processes, int horizon, bool growingQuantum) {
    Schedule schedule(horizon, processes.size());
    std::vector<int> remaining;
    remaining.reserve(processes.size());
    for (const Process& process : processes) {
        remaining.push_back(process.serviceOrPriority);
    }

    // The smallest level has the highest priority. Each level is a FIFO queue.
    std::map<int, std::deque<int>> ready;
    std::size_t nextArrival = 0;
    const auto admitArrivals = [&](int time) {
        while (nextArrival < processes.size() && processes[nextArrival].arrival <= time) {
            // New arrivals start at the highest priority.
            ready[0].push_back(static_cast<int>(nextArrival));
            ++nextArrival;
        }
    };

    for (int time = 0; time < horizon;) {
        admitArrivals(time);
        if (ready.empty()) {
            if (nextArrival == processes.size()) {
                break;
            }
            time = processes[nextArrival].arrival;
            continue;
        }

        auto queue = ready.begin();
        const int level = queue->first;
        const int current = queue->second.front();
        queue->second.pop_front();
        if (queue->second.empty()) {
            ready.erase(queue);
        }

        int quantum = 1;
        if (growingQuantum) {
            // The quantum is 2^level. If it would overflow, the horizon already bounds the slice.
            quantum = level < std::numeric_limits<int>::digits ? 1 << level : horizon - time;
        }
        const int slice = std::min({quantum, remaining[current], horizon - time});
        std::fill(schedule.running.begin() + time, schedule.running.begin() + time + slice, current);
        time += slice;
        remaining[current] -= slice;

        if (remaining[current] == 0) {
            schedule.finish[current] = time;
        } else if (time < horizon) {
            // Count new arrivals when deciding whether another process is ready.
            admitArrivals(time);
            // A process keeps its level when it has the CPU to itself.
            const int nextLevel = ready.empty() ? level : level + 1;
            ready[nextLevel].push_back(current);
        }
    }

    return schedule;
}

}  // namespace

Schedule simulateFB1(const std::vector<Process>& processes, int horizon) {
    return simulateFeedback(processes, horizon, false);
}

Schedule simulateFB2i(const std::vector<Process>& processes, int horizon) {
    return simulateFeedback(processes, horizon, true);
}

Schedule simulateAging(const std::vector<Process>& processes, int horizon, int quantum) {
    Schedule schedule(horizon, processes.size());
    std::vector<long long> priority(processes.size());
    std::deque<int> ready;
    std::size_t nextArrival = 0;
    int current = -1;

    for (int time = 0; time < horizon;) {
        while (nextArrival < processes.size() && processes[nextArrival].arrival <= time) {
            priority[nextArrival] = processes[nextArrival].serviceOrPriority;
            ready.push_back(static_cast<int>(nextArrival));
            ++nextArrival;
        }

        if (ready.empty() && current == -1) {
            if (nextArrival == processes.size()) {
                break;
            }
            time = processes[nextArrival].arrival;
            continue;
        }

        // Age the waiting queue, then reset and requeue the last runner.
        for (int process : ready) {
            ++priority[process];
        }
        if (current != -1) {
            priority[current] = processes[current].serviceOrPriority;
            ready.push_back(current);
        }

        // max_element keeps the first highest priority. The last runner goes
        // behind waiting processes, so equal priorities get round-robin turns.
        const auto next = std::max_element(ready.begin(), ready.end(), [&](int a, int b) {
            return priority[a] < priority[b];
        });
        current = *next;
        ready.erase(next);

        const int end = time + std::min(quantum, horizon - time);
        std::fill(schedule.running.begin() + time, schedule.running.begin() + end, current);
        time = end;
    }

    return schedule;
}

}  // namespace lab6
