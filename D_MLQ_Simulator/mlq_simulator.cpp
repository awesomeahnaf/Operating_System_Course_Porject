/*
 * mlq_simulator.cpp
 * CSC413/CSE315 - Design of Operating Systems
 * Part D: Time-Sliced Multilevel Queue (MLQ) Simulator
 *
 * Three priority queues, each with its own scheduling algorithm:
 *   Q1 (System)      : 40% of CPU time slice window, Shortest Job First (SJF)
 *   Q2 (Interactive)  : 40% of CPU time slice window, Round Robin (RR)
 *   Q3 (Batch)        : 20% of CPU time slice window, First-Come First-Served (FCFS)
 *
 * The CPU cycles through the queues, giving each queue a fixed number of time
 * units per "global time slice window" (default 10 units: 4/4/2), instead of
 * draining a queue completely before moving on. This repeats until all
 * processes in all queues have completed.
 *
 * Outputs a Gantt chart and a table of Waiting Time, Turnaround Time, and
 * Response Time per process.
 *
 * Build: make
 * Run:   ./mlq_simulator
 */

#include <iostream>
#include <vector>
#include <queue>
#include <algorithm>
#include <iomanip>
#include <climits>

struct Process {
    int pid;
    int arrival_time;
    int burst_time;
    int remaining_time;
    int priority; // 0-10 = Q1, 11-20 = Q2, 21-30 = Q3

    int start_time = -1;      // time first got the CPU (-1 = never scheduled yet)
    int completion_time = -1;
    bool in_ready_queue = false; // has it been pushed into its queue's ready structure
};

struct GanttEntry {
    int pid;      // -1 = CPU idle
    int start;
    int end;
    char queue;   // '1', '2', '3', or '-' for idle
};

static const int GLOBAL_WINDOW = 10; // total units in one full cycle through Q1,Q2,Q3
static const int Q1_SLICE = 4;       // 40%
static const int Q2_SLICE = 4;       // 40%
static const int Q3_SLICE = 2;       // 20%
static const int RR_QUANTUM = 2;     // quantum used inside Q2's Round Robin

class MLQSimulator {
public:
    std::vector<Process> all_processes;
    std::vector<GanttEntry> gantt;

    void add_process(int pid, int arrival, int burst, int priority) {
        Process p;
        p.pid = pid;
        p.arrival_time = arrival;
        p.burst_time = burst;
        p.remaining_time = burst;
        p.priority = priority;
        all_processes.push_back(p);
    }

    void run() {
        int current_time = 0;
        int n = (int)all_processes.size();
        int completed = 0;

        // Find earliest arrival to start the clock sensibly
        int earliest = INT_MAX;
        for (auto& p : all_processes) earliest = std::min(earliest, p.arrival_time);
        current_time = std::max(0, earliest);

        while (completed < n) {
            bool did_work_this_cycle = false;

            // ---- Q1: System, SJF, gets Q1_SLICE units this cycle ----
            did_work_this_cycle |= run_queue_slice(current_time, 1, Q1_SLICE, /*sjf=*/true);

            // ---- Q2: Interactive, RR, gets Q2_SLICE units this cycle ----
            did_work_this_cycle |= run_queue_round_robin_slice(current_time, 2, Q2_SLICE, RR_QUANTUM);

            // ---- Q3: Batch, FCFS, gets Q3_SLICE units this cycle ----
            did_work_this_cycle |= run_queue_slice(current_time, 3, Q3_SLICE, /*sjf=*/false);

            completed = 0;
            for (auto& p : all_processes) if (p.remaining_time == 0) completed++;

            if (!did_work_this_cycle && completed < n) {
                // No process was ready anywhere in this whole cycle -> CPU idle, jump time
                int next_arrival = INT_MAX;
                for (auto& p : all_processes)
                    if (p.remaining_time > 0 && p.arrival_time > current_time)
                        next_arrival = std::min(next_arrival, p.arrival_time);
                if (next_arrival == INT_MAX) break; // safety
                gantt.push_back({-1, current_time, next_arrival, '-'});
                current_time = next_arrival;
            }
        }
    }

    void print_gantt_chart() {
        std::cout << "\n=== Gantt Chart ===\n";
        for (auto& g : gantt) {
            if (g.pid == -1)
                std::cout << "| IDLE ";
            else
                std::cout << "| P" << g.pid << "(Q" << g.queue << ") ";
        }
        std::cout << "|\n";
        for (auto& g : gantt) {
            std::cout << g.start << "\t";
        }
        std::cout << (gantt.empty() ? 0 : gantt.back().end);
        std::cout << "\n";
    }

    void print_metrics() {
        std::cout << "\n=== Process Metrics ===\n";
        std::cout << std::left
                   << std::setw(6) << "PID"
                   << std::setw(10) << "Arrival"
                   << std::setw(8) << "Burst"
                   << std::setw(12) << "Completion"
                   << std::setw(10) << "Waiting"
                   << std::setw(14) << "Turnaround"
                   << std::setw(10) << "Response" << "\n";

        double total_wait = 0, total_turn = 0, total_resp = 0;
        int n = (int)all_processes.size();

        // sort a copy by pid for readable output
        std::vector<Process> sorted = all_processes;
        std::sort(sorted.begin(), sorted.end(), [](const Process& a, const Process& b) {
            return a.pid < b.pid;
        });

        for (auto& p : sorted) {
            int turnaround = p.completion_time - p.arrival_time;
            int waiting = turnaround - p.burst_time;
            int response = p.start_time - p.arrival_time;
            total_wait += waiting;
            total_turn += turnaround;
            total_resp += response;

            std::cout << std::left
                       << std::setw(6) << p.pid
                       << std::setw(10) << p.arrival_time
                       << std::setw(8) << p.burst_time
                       << std::setw(12) << p.completion_time
                       << std::setw(10) << waiting
                       << std::setw(14) << turnaround
                       << std::setw(10) << response << "\n";
        }

        std::cout << std::fixed << std::setprecision(2);
        std::cout << "\nAverage Waiting Time:    " << (total_wait / n) << "\n";
        std::cout << "Average Turnaround Time: " << (total_turn / n) << "\n";
        std::cout << "Average Response Time:   " << (total_resp / n) << "\n";
    }

private:
    int queue_number_for_priority(int priority) {
        if (priority <= 10) return 1;
        if (priority <= 20) return 2;
        return 3;
    }

    /* Runs a non-RR queue (Q1=SJF or Q3=FCFS) for up to `slice_budget` time
     * units starting at current_time. Returns true if any work was done. */
    bool run_queue_slice(int& current_time, int queue_num, int slice_budget, bool sjf) {
        int budget_left = slice_budget;
        bool did_work = false;

        while (budget_left > 0) {
            // Gather ready processes for this queue that have arrived and aren't done
            std::vector<Process*> ready;
            for (auto& p : all_processes) {
                if (queue_number_for_priority(p.priority) == queue_num &&
                    p.remaining_time > 0 && p.arrival_time <= current_time) {
                    ready.push_back(&p);
                }
            }
            if (ready.empty()) break;

            Process* chosen;
            if (sjf) {
                // Shortest Job First: pick smallest remaining_time (SRTF-style within slices);
                // ties broken by arrival time then pid.
                chosen = *std::min_element(ready.begin(), ready.end(), [](Process* a, Process* b) {
                    if (a->remaining_time != b->remaining_time) return a->remaining_time < b->remaining_time;
                    if (a->arrival_time != b->arrival_time) return a->arrival_time < b->arrival_time;
                    return a->pid < b->pid;
                });
            } else {
                // FCFS: pick earliest arrival time, ties by pid
                chosen = *std::min_element(ready.begin(), ready.end(), [](Process* a, Process* b) {
                    if (a->arrival_time != b->arrival_time) return a->arrival_time < b->arrival_time;
                    return a->pid < b->pid;
                });
            }

            if (chosen->start_time == -1) chosen->start_time = current_time;

            int run_for = std::min({budget_left, chosen->remaining_time});
            gantt.push_back({chosen->pid, current_time, current_time + run_for, (char)('0' + queue_num)});
            chosen->remaining_time -= run_for;
            current_time += run_for;
            budget_left -= run_for;
            did_work = true;

            if (chosen->remaining_time == 0) {
                chosen->completion_time = current_time;
            }
        }
        return did_work;
    }

    /* Runs Q2 with Round Robin for up to `slice_budget` units, using
     * `quantum` as the RR time quantum. Returns true if any work was done. */
    bool run_queue_round_robin_slice(int& current_time, int queue_num, int slice_budget, int quantum) {
        int budget_left = slice_budget;
        bool did_work = false;
        static std::vector<int> rotation; // pids in RR order, persists across calls
        static size_t rr_pos = 0;

        while (budget_left > 0) {
            // Rebuild the ready set (arrived, not finished, belongs to Q2)
            std::vector<Process*> ready;
            for (auto& p : all_processes) {
                if (queue_number_for_priority(p.priority) == queue_num &&
                    p.remaining_time > 0 && p.arrival_time <= current_time) {
                    ready.push_back(&p);
                }
            }
            if (ready.empty()) break;

            // Maintain a simple rotation: add any new arrivals to the back of rotation
            for (auto* p : ready) {
                if (std::find(rotation.begin(), rotation.end(), p->pid) == rotation.end())
                    rotation.push_back(p->pid);
            }
            // Remove finished pids from rotation
            rotation.erase(std::remove_if(rotation.begin(), rotation.end(), [&](int pid) {
                for (auto& p : all_processes) if (p.pid == pid) return p.remaining_time == 0;
                return true;
            }), rotation.end());

            if (rotation.empty()) break;
            if (rr_pos >= rotation.size()) rr_pos = 0;

            int pid = rotation[rr_pos];
            Process* chosen = nullptr;
            for (auto& p : all_processes) if (p.pid == pid) { chosen = &p; break; }

            if (!chosen || chosen->remaining_time == 0 || chosen->arrival_time > current_time) {
                rr_pos = (rr_pos + 1) % rotation.size();
                continue;
            }

            if (chosen->start_time == -1) chosen->start_time = current_time;

            int run_for = std::min({quantum, budget_left, chosen->remaining_time});
            gantt.push_back({chosen->pid, current_time, current_time + run_for, (char)('0' + queue_num)});
            chosen->remaining_time -= run_for;
            current_time += run_for;
            budget_left -= run_for;
            did_work = true;

            if (chosen->remaining_time == 0) {
                chosen->completion_time = current_time;
            }
            rr_pos = (rr_pos + 1) % rotation.size();
        }
        return did_work;
    }
};

int main() {
    MLQSimulator sim;
    int n;

    std::cout << "=== Time-Sliced Multilevel Queue (MLQ) Simulator ===\n";
    std::cout << "Queues: Q1(0-10)=System/SJF  Q2(11-20)=Interactive/RR  Q3(21-30)=Batch/FCFS\n";
    std::cout << "Global window: Q1=" << Q1_SLICE << "u, Q2=" << Q2_SLICE << "u, Q3=" << Q3_SLICE
              << "u  (RR quantum=" << RR_QUANTUM << ")\n\n";

    std::cout << "Use built-in example dataset? (1 = yes, 0 = enter manually): ";
    int use_example;
    std::cin >> use_example;

    if (use_example) {
        // A representative mixed workload spanning all three queues
        sim.add_process(1, 0, 7, 5);   // Q1 SJF
        sim.add_process(2, 1, 4, 3);   // Q1 SJF
        sim.add_process(3, 2, 9, 15);  // Q2 RR
        sim.add_process(4, 3, 5, 12);  // Q2 RR
        sim.add_process(5, 0, 6, 25);  // Q3 FCFS
        sim.add_process(6, 4, 3, 28);  // Q3 FCFS
    } else {
        std::cout << "How many processes? ";
        std::cin >> n;
        for (int i = 0; i < n; i++) {
            int pid, arrival, burst, priority;
            std::cout << "Process " << (i + 1) << " - PID Arrival Burst Priority(0-30): ";
            std::cin >> pid >> arrival >> burst >> priority;
            sim.add_process(pid, arrival, burst, priority);
        }
    }

    sim.run();
    sim.print_gantt_chart();
    sim.print_metrics();

    return 0;
}
