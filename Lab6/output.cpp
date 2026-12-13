#include "scheduler.hpp"

#include <iomanip>
#include <ostream>
#include <sstream>
#include <string>

namespace lab6 {

namespace {

std::string policyName(Policy policy) {
    const char* const names[] = {"", "FCFS", "RR", "SPN", "SRT", "HRRN", "FB-1", "FB-2i", "Aging"};
    if (policy.id == 2) {
        return "RR-" + std::to_string(policy.quantum);
    }
    return names[policy.id];
}

}  // namespace

void printTrace(std::ostream& out, Policy policy,
                const std::vector<Process>& processes, const Schedule& schedule) {
    std::ostringstream trace;
    const std::size_t horizon = schedule.running.size();
    const std::string separator(6 + 2 * (horizon + 1), '-');

    trace << std::left << std::setw(6) << policyName(policy);
    for (std::size_t time = 0; time <= horizon; ++time) {
        trace << time % 10 << ' ';
    }
    trace << '\n' << separator << '\n';

    // A row is blank outside the process's lifetime. During it, '*' means running and '.' means waiting.
    for (std::size_t i = 0; i < processes.size(); ++i) {
        trace << std::setw(6) << processes[i].name;
        for (std::size_t tick = 0; tick < horizon; ++tick) {
            int time = static_cast<int>(tick);
            char marker = ' ';
            if (schedule.running[tick] == static_cast<int>(i)) {
                marker = '*';
            } else if (processes[i].arrival <= time &&
                       (schedule.finish[i] == -1 || time < schedule.finish[i])) {
                marker = '.';
            }
            trace << '|' << marker;
        }
        // The final label marks the end of the last CPU tick.
        trace << "| \n";
    }
    out << trace.str() << separator << "\n\n";
}

void printStats(std::ostream& out, Policy policy,
                const std::vector<Process>& processes, const Schedule& schedule) {
    std::ostringstream stats;
    stats << policyName(policy) << '\n' << std::fixed << std::setprecision(2);

    const auto row = [&](const char* label, auto writeCell) {
        stats << std::left << std::setw(11) << label << std::right << '|';
        for (std::size_t i = 0; i < processes.size(); ++i) {
            writeCell(i);
            stats << '|';
        }
    };

    std::vector<int> turnaround(processes.size(), -1);
    std::vector<double> normalized(processes.size());
    double totalTurnaround = 0;
    double totalNormalized = 0;
    std::size_t finished = 0;
    for (std::size_t i = 0; i < processes.size(); ++i) {
        if (schedule.finish[i] == -1) {
            continue;
        }
        turnaround[i] = schedule.finish[i] - processes[i].arrival;
        normalized[i] = static_cast<double>(turnaround[i]) / processes[i].serviceOrPriority;
        totalTurnaround += turnaround[i];
        totalNormalized += normalized[i];
        ++finished;
    }

    // Show a mean only when every process has a completion time.
    const auto writeMean = [&](double total) {
        if (finished != 0 && finished == processes.size()) {
            stats << std::setw(5) << total / finished;
        } else {
            stats << "    -";
        }
        stats << "|\n";
    };

    row("Process", [&](std::size_t i) { stats << "  " << processes[i].name << "  "; });
    stats << '\n';
    row("Arrival", [&](std::size_t i) { stats << std::setw(3) << processes[i].arrival << "  "; });
    stats << '\n';
    row("Service", [&](std::size_t i) { stats << std::setw(3) << processes[i].serviceOrPriority << "  "; });
    stats << " Mean|\n";
    row("Finish", [&](std::size_t i) { stats << std::setw(3) << schedule.finish[i] << "  "; });
    stats << "-----|\n";
    row("Turnaround", [&](std::size_t i) { stats << std::setw(3) << turnaround[i] << "  "; });
    writeMean(totalTurnaround);
    row("NormTurn", [&](std::size_t i) {
        if (turnaround[i] == -1) {
            stats << "    -";
        } else {
            stats << std::setw(5) << normalized[i];
        }
    });
    writeMean(totalNormalized);
    out << stats.str() << '\n';
}

}  // namespace lab6
