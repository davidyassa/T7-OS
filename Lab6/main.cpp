/*Input parsing + dispatch + Policies 1-5
 * 1 FCFS
 * 2 RR
 * 3 SPN
 * 4 SRT
 * 5 HRRN
 */

#include <bits/stdc++.h>
using namespace std;

global state

string mode;
vector<pair<int,int>> algorithms; // {policy_id, quantum}  (quantum=-1 if none)
int last_instant;
int process_count;

struct Process {
    string name;
    int arrival;
    int service;    //for policies 1-7
    int priority;   //for aging
};

vector<Process> processes;

//timeline: timeline[t][p] = '*' running, '.' ready, ' ' empty
vector<vector<char>> timeline;
vector<int> finish_time;
vector<int> turnaround;
vector<double> norm_turn;

/*utility*/
void reset_state() {
    timeline.assign(last_instant + 1, vector<char>(process_count, ' '));
    finish_time.assign(process_count, -1);
    turnaround.assign(process_count, 0);
    norm_turn.assign(process_count, 0.0);
}

void fill_waiting_dots() {
    for (int p = 0; p < process_count; ++p) {
        for (int t = processes[p].arrival; t < finish_time[p]; ++t) {
            if (timeline[t][p] != '*')
                timeline[t][p] = '.';
        }
    }
}

void FCFS() {
    int time = 0;
    for (int i = 0; i < process_count; ++i) {
        int arr = processes[i].arrival;
        int srv = processes[i].service;

        if (time < arr) time = arr; // cpu idle till arrival

        for (int t = time; t < time + srv; ++t)
            if (t <= last_instant)
                timeline[t][i] = '*';

        finish_time[i] = time + srv;
        turnaround[i]  = finish_time[i] - arr;
        norm_turn[i]   = (double)turnaround[i] / srv;

        time += srv;
    }
    fill_waiting_dots();
}

void RR(int quantum) {/*round robin*/
    queue<int> q;
    vector<int> remaining(process_count);
    for (int i = 0; i < process_count; ++i)
        remaining[i] = processes[i].service;

    int time = 0;
    int next_arrival = 0;

    // push processes that arrive at time 0
    while (next_arrival < process_count && processes[next_arrival].arrival <= time) {
        q.push(next_arrival++);
    }

    while (time <= last_instant) {
        if (q.empty()) {
            // jump to next arrival if any
            if (next_arrival < process_count) {
                time = processes[next_arrival].arrival;
                while (next_arrival < process_count && processes[next_arrival].arrival <= time)
                    q.push(next_arrival++);
                continue;
            }
            break;
        }
        int p = q.front(); q.pop();
        int run = min(quantum, remaining[p]);
        for (int t = 0; t<run;++t) {
            if (time > last_instant) break;
            timeline[time][p] = '*';
            remaining[p]--;
            time++;
            // new arrivalss during this quantum
            while (next_arrival < process_count &&processes[next_arrival].arrival <= time)
                q.push(next_arrival++);
        }
        if (remaining[p]>0)
            q.push(p);
        else {
            finish_time[p]=time;
            turnaround[p]=finish_time[p]-processes[p].arrival;
            norm_turn[p]=(double)turnaround[p] /processes[p].service;
        }
    }
    fill_waiting_dots();
}

void SPN() {/*non preemptive SJF*/
    vector<bool> done(process_count, false);
    int completed = 0;
    int time = 0;

    while (completed < process_count) {
        int best = -1;
        for (int i = 0; i < process_count; ++i) {
            if (done[i] || processes[i].arrival > time) continue;
            if (best==-1||processes[i].service < processes[best].service)
                best=i;
        }
        if (best==-1) {//idle
            time++;
            continue;
        }

        int srv=processes[best].service;
        for (int t=time; t < time + srv;++t)
            if (t <= last_instant)
                timeline[t][best]='*';
        finish_time[best]= time+srv;
        turnaround[best]= finish_time[best] - processes[best].arrival;
        norm_turn[best]= (double)turnaround[best] / srv;
        done[best] =true;
        completed++;
        time += srv;
    }
    fill_waiting_dots();
}


void SRT() { /*preemptive SJF*/
    vector<int> remaining(process_count);
    for (int i = 0; i < process_count; ++i)
        remaining[i] = processes[i].service;

    vector<bool> done(process_count, false);
    int completed = 0;

    for (int time = 0; time <= last_instant && completed < process_count; ++time) {
        int best = -1;
        for (int i = 0; i < process_count; ++i) {
            if (done[i] || processes[i].arrival > time || remaining[i] == 0) continue;
            if (best == -1 || remaining[i] < remaining[best])
                best = i;
        }

        if (best == -1) continue;// idle

        timeline[time][best] = '*';
        remaining[best]--;

        if (remaining[best] == 0) {
            finish_time[best] = time + 1;
            turnaround[best]  = finish_time[best] - processes[best].arrival;
            norm_turn[best]   = (double)turnaround[best] / processes[best].service;
            done[best] = true;
            completed++;
        }
    }
    fill_waiting_dots();
}

void HRRN() {
    vector<bool> done(process_count, false);
    int completed = 0;
    int time = 0;
    while (completed<process_count){
        int best=-1;
        double best_rr=-1.0;
        for (int i = 0; i < process_count; ++i) {
            if (done[i] || processes[i].arrival > time) continue;
            int wait = time - processes[i].arrival;
            double rr = (wait + processes[i].service) * 1.0 / processes[i].service;
            if (rr >best_rr) {
                best_rr =rr;
                best = i;
            }
        }
        if (best==-1) {
            time++;
            continue;
        }
        int srv = processes[best].service;
        for (int t = time; t < time + srv; ++t)
            if (t <= last_instant)
                timeline[t][best]='*';
        finish_time[best]=time + srv;
        turnaround[best]= finish_time[best]-processes[best].arrival;
        norm_turn[best]=(double)turnaround[best] / srv;
        done[best] =true;
        completed++;
        time += srv;
    }
    fill_waiting_dots();
}
//for daviddd

void FB1()  {}
void FB2i() {}
void Aging(int q) { }

//output stuff, you should check it and polish it
void print_trace(int algo_idx, int quantum) {
    string name;
    switch (algorithms[algo_idx].first) {
        case 1: name = "FCFS"; break;
        case 2: name = "RR-" + to_string(quantum); break;
        case 3: name = "SPN"; break;
        case 4: name = "SRT"; break;
        case 5: name = "HRRN"; break;
        case 6: name = "FB-1"; break;
        case 7: name = "FB-2i"; break;
        case 8: name = "Aging"; break;
    }
    //header line
    cout << name;
    for (int t = 0; t <= last_instant; ++t)
        cout << " " << (t % 10);
    cout << " \n";
    cout << string(name.size() + 1 + (last_instant+1)*2,'-')<<"\n";
    for (int p = 0; p < process_count; ++p) {
        cout << processes[p].name << string(name.size()-processes[p].name.size() + 1, ' ');
        for (int t = 0; t<=last_instant; ++t)
            cout << "|"<<timeline[t][p];
        cout << "| \n";
    }
    cout << string(name.size()+1+(last_instant + 1) * 2, '-') << "\n\n";
}

void print_stats(int algo_idx, int quantum) {
    string name;
    switch (algorithms[algo_idx].first) {
        case 1: name = "FCFS"; break;
        case 2: name = "RR-" + to_string(quantum); break;
        case 3: name = "SPN"; break;
        case 4: name = "SRT"; break;
        case 5: name = "HRRN"; break;
        case 6: name = "FB-1"; break;
        case 7: name = "FB-2i"; break;
        case 8: name = "Aging"; break;
    }

    cout << name << "\n";
    cout << "Process    |";
    for (auto& p : processes) cout <<"  " <<p.name <<"  |";
    cout << "\n";
    cout << "arrival    |";
    for (auto& p : processes) cout <<"  " <<p.arrival <<"  |";
    cout << "\n";
    cout << "service    |";
    for (auto& p : processes) cout << "  " << p.service << "  |";
    cout << " Mean|\n";
    cout << "finish     |";
    for (int f : finish_time) cout << " " << setw(2) << f << "  |";
    cout << "-----|\n";
    cout << "turnaround |";
    double sum_tat = 0;
    for (int tat : turnaround) {
        cout << " " << setw(2) << tat << "  |";
        sum_tat += tat;
    }
    cout <<fixed<<setprecision(2)<<setw(5)<<(sum_tat / process_count)<<"|\n";
    cout << "NormTurn   |";
    double sum_nt = 0;
    for (double nt : norm_turn) {
        cout << fixed << setprecision(2) << setw(4) << nt << "|";
        sum_nt += nt;
    }
    cout << fixed << setprecision(2) << setw(5) << (sum_nt / process_count) << "|\n\n";
}

void parse_input() {
    string line;
    getline(cin, mode);
    // trim
    mode.erase(remove_if(mode.begin(), mode.end(), ::isspace), mode.end());
    getline(cin, line);
    stringstream ss(line);
    string token;
    while (getline(ss, token, ',')) {
        size_t dash = token.find('-');
        if (dash == string::npos) {
            algorithms.emplace_back(stoi(token), -1);
        } else {
            int id = stoi(token.substr(0, dash));
            int q  = stoi(token.substr(dash + 1));
            algorithms.emplace_back(id, q);
        }
    }
    cin >> last_instant;
    cin >> process_count; //no of proccesses
    cin.ignore(); // consume newline

    processes.resize(process_count);
    for (int i = 0; i < process_count; ++i) {
        getline(cin, line);
        stringstream ps(line);
        string name;
        int a, b;
        char comma;
        getline(ps, name, ',');
        ps >> a >> comma >> b;
        processes[i] = {name, a, b, b}; // service or priority
    }
}

int main() {
    ios::sync_with_stdio(false);
    cin.tie(nullptr);
    parse_input();

    for (size_t i = 0; i < algorithms.size(); ++i) {
        reset_state();
        int id = algorithms[i].first;
        int q  = algorithms[i].second;

        switch (id) {
            case 1: FCFS(); break;
            case 2: RR(q); break;
            case 3: SPN(); break;
            case 4: SRT(); break;
            case 5: HRRN(); break;
            case 6: FB1(); break;  //david
            case 7: FB2i(); break;  //david
            case 8: Aging(q); break;  //david
            default: break;
        }
        if (mode=="trace")
            print_trace(i,q);
        else
            print_stats(i,q);
    }
    return 0;
}