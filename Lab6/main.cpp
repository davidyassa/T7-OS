// Input parsing, policy dispatch, and schedulers for policies 1–5.

#include "scheduler.hpp"
#include <cctype>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>
#include <queue>
#include <algorithm>
#include <climits>

namespace lab6 {
// FCFS runs each process to completion in arrival order. Input order breaks ties.
Schedule simulateFCFS(const std::vector<Process>& processes, int horizon) {
    Schedule schedule(horizon, processes.size());
    int time = 0;
    for (std::size_t i = 0; i < processes.size(); ++i) {
        if (time < processes[i].arrival)
            time = processes[i].arrival;
        if (time >= horizon)
            break;
        // Record only ticks before the horizon and keep the full completion time.
        const int end = std::min(time + processes[i].serviceOrPriority, horizon);
        std::fill(schedule.running.begin() + time, schedule.running.begin() + end,
                  static_cast<int>(i));
        schedule.finish[i] = time + processes[i].serviceOrPriority;
        time = schedule.finish[i];
    }
    return schedule;
}
// Round robin gives each ready process up to one quantum per turn.
Schedule simulateRR(const std::vector<Process>&processes,int horizon,int quantum){
    Schedule schedule(horizon, processes.size());
    std::vector<int> remaining(processes.size());
    for (std::size_t i=0;i<processes.size();++i)
        remaining[i] =processes[i].serviceOrPriority;
    std::queue<int> q;
    std::size_t nextArrival = 0;
    int time = 0;
    auto admit = [&](int t) {
        while (nextArrival<processes.size()&&processes[nextArrival].arrival <= t){
            q.push(static_cast<int>(nextArrival));
            ++nextArrival;
        }
    };
    admit(0);
    while (time<horizon) {
        if (q.empty()){
            if (nextArrival==processes.size())
                break;
            time =processes[nextArrival].arrival;
            admit(time);
            continue;
        }
        int p = q.front();
        q.pop();
        int slice = std::min({quantum, remaining[p], horizon-time});
        std::fill(schedule.running.begin()+time,
                  schedule.running.begin()+time +slice,p);
        remaining[p] -=slice;
        time += slice;
        // Arrivals through the end of this slice join the queue before the runner returns.
        admit(time);
        if (remaining[p] == 0)
            schedule.finish[p] = time;
        else if (time < horizon)
            q.push(p);
    }
    return schedule;
}
// SPN chooses the shortest ready job and runs it to completion.
// A strict comparison keeps the first job in input order when service times tie.
Schedule simulateSPN(const std::vector<Process>& processes,int horizon) {
    Schedule schedule(horizon,processes.size());
    std::vector<bool> done(processes.size(),false);
    int completed=0;
    int time =0;
    while (completed < static_cast<int>(processes.size())&&time<horizon) {
        int best = -1;
        for (std::size_t i = 0; i<processes.size(); ++i) {
            if (done[i] || processes[i].arrival > time)
                continue;
            if (best == -1 ||
                processes[i].serviceOrPriority < processes[best].serviceOrPriority)
                best = static_cast<int>(i);
        }
        if (best == -1) {
            // Leave the intervening ticks idle and resume at the next arrival.
            int next=INT_MAX;
            for (std::size_t i = 0;i<processes.size();++i)
                if (!done[i]&&processes[i].arrival > time)
                    next = std::min(next, processes[i].arrival);
            if (next==INT_MAX)
                break;
            time= next;
            continue;
        }
        const int srv=processes[best].serviceOrPriority;
        const int end =std::min(time+ srv,horizon);
        std::fill(schedule.running.begin()+time,
                  schedule.running.begin() + end,best);
        schedule.finish[best] = time + srv;
        done[best]=true;
        ++completed;
        time +=srv;
    }
    return schedule;
}
// SRT picks the shortest remaining job at every tick, so new arrivals can preempt.
// Equal remaining times are resolved in input order.
Schedule simulateSRT(const std::vector<Process>& processes, int horizon) {
    Schedule schedule(horizon, processes.size());
    std::vector<int> remaining(processes.size());
    for (std::size_t i = 0; i < processes.size(); ++i)
        remaining[i] = processes[i].serviceOrPriority;

    for (int time = 0; time < horizon; ++time) {
        int best = -1;
        for (std::size_t i = 0; i < processes.size(); ++i) {
            if (processes[i].arrival > time || remaining[i] <= 0)
                continue;
            if (best == -1 || remaining[i] < remaining[best])
                best = static_cast<int>(i);
        }
        if (best == -1)
            continue;
        schedule.running[time]=best;
        --remaining[best];
        if (remaining[best]==0)
            schedule.finish[best] = time + 1;  // This tick ends at time + 1.
    }
    return schedule;
}

// HRRN runs the ready job with the highest response ratio to completion.
// The ratio is (waiting time + service time) / service time. Input order breaks ties.
Schedule simulateHRRN(const std::vector<Process>& processes,int horizon) {
    Schedule schedule(horizon, processes.size());
    std::vector<bool> done(processes.size(),false);
    int completed =0;
    int time=0;
    while (completed<static_cast<int>(processes.size()) && time < horizon) {
        int best =-1;
        double bestRR =-1.0;
        for (std::size_t i = 0; i<processes.size(); ++i) {
            if (done[i] || processes[i].arrival > time)
                continue;
            const int wait = time - processes[i].arrival;
            const double rr =(wait + processes[i].serviceOrPriority)* 1.0 /processes[i].serviceOrPriority;
            if (rr > bestRR) {
                bestRR=rr;
                best =static_cast<int>(i);
            }
        }
        if (best==-1) {
            int next =INT_MAX;
            for (std::size_t i = 0;i<processes.size();++i)
                if (!done[i] && processes[i].arrival >time)
                    next = std::min(next, processes[i].arrival);
            if (next == INT_MAX)
                break;
            time = next;
            continue;
        }
        const int srv=processes[best].serviceOrPriority;
        const int end =std::min(time + srv, horizon);
        std::fill(schedule.running.begin()+time,
                  schedule.running.begin()+end, best);
        schedule.finish[best]=time + srv;
        done[best]=true;
        ++completed;
        time += srv;
    }
    return schedule;
}

}  // namespace lab6
static std::string trim(const std::string& s) {
    std::size_t b=0;
    while (b < s.size() && std::isspace(static_cast<unsigned char>(s[b]))) ++b;
    std::size_t e = s.size();
    while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1])))--e;
    return s.substr(b, e-b);
}

int main() {
    using namespace lab6;

    std::string mode;
    std::getline(std::cin, mode);
    mode = trim(mode);

    // Each policy entry is an ID, optionally followed by a hyphen and a quantum.
    std::string policyLine;
    std::getline(std::cin, policyLine);
    std::vector<Policy> policies;
    {
        std::stringstream ss(policyLine);
        std::string token;
        while (std::getline(ss, token, ',')) {
            token = trim(token);
            if (token.empty()) continue;
            const auto dash = token.find('-');
            Policy p;
            if (dash == std::string::npos){
                p.id = std::stoi(token);
                p.quantum =0;
            } else {
                p.id =std::stoi(token.substr(0, dash));
                p.quantum = std::stoi(token.substr(dash + 1));
            }
            policies.push_back(p);
        }
    }

    int horizon = 0;
    int n = 0;
    std::cin >> horizon >> n;
    std::cin.ignore();  // Skip the newline before reading process records.
    std::vector<Process> processes(n);
    for (int i = 0; i < n; ++i) {
        std::string line;
        std::getline(std::cin, line);
        std::stringstream ps(line);
        std::string nameStr;
        int a = 0, b = 0;
        char comma;
        std::getline(ps, nameStr, ',');
        nameStr = trim(nameStr);
        ps >> a >> comma >> b;
        processes[i].name = nameStr.empty() ? '?' : nameStr[0];
        processes[i].arrival = a;
        processes[i].serviceOrPriority = b;
    }

    for (const Policy& pol : policies) {
        Schedule schedule(horizon, processes.size());
        switch (pol.id) {
            case 1: schedule=simulateFCFS(processes, horizon); break;
            case 2: schedule=simulateRR(processes, horizon, pol.quantum); break;
            case 3: schedule= simulateSPN(processes, horizon); break;
            case 4: schedule=simulateSRT(processes, horizon); break;
            case 5: schedule=simulateHRRN(processes, horizon); break;
            case 6: schedule=simulateFB1(processes, horizon); break;
            case 7: schedule =simulateFB2i(processes, horizon); break;
            case 8: schedule =simulateAging(processes, horizon, pol.quantum); break;
            default: break;
        }

        if (mode == "trace")
            printTrace(std::cout, pol, processes, schedule);
        else
            printStats(std::cout, pol, processes, schedule);
    }
    return 0;
}
