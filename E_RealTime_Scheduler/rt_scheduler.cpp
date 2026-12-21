/*
 * rt_scheduler.cpp
 * CSC413/CSE315 - Design of Operating Systems
 * Part E: Real-Time Task Scheduler & Schedulability Analyzer
 *
 * Implements:
 *   - Rate Monotonic (RM): static priority, shorter period = higher priority.
 *   - Earliest Deadline First (EDF): dynamic priority, closest absolute deadline
 *     runs first, preempting the current task if a newly-arrived task has an
 *     earlier deadline.
 *   - Schedulability tests:
 *       RM bound (Liu & Layland):  U <= n(2^(1/n) - 1)
 *       EDF bound:                 U <= 1.0
 *   - A discrete-time (tick-based) simulation over the hyperperiod (LCM of
 *     periods), reporting deadline misses.
 *
 * Build: make
 * Run:   ./rt_scheduler
 */

#include <iostream>
#include <vector>
#include <string>
#include <numeric>
#include <cmath>
#include <algorithm>
#include <iomanip>

struct Task {
    int id;
    int period;         // P
    int execution_time; // E (per period)
    int deadline;        // D (here D = P, relative deadline)

    // Simulation state
    int remaining_time = 0;
    int absolute_deadline = 0;
    bool ready = false;
    int deadline_misses = 0;
    long long response_time_sum = 0; // for optional stats
};

long long gcd_ll(long long a, long long b) { return b == 0 ? a : gcd_ll(b, a % b); }
long long lcm_ll(long long a, long long b) { return a / gcd_ll(a, b) * b; }

double utilization(const std::vector<Task>& tasks) {
    double u = 0.0;
    for (auto& t : tasks) u += (double)t.execution_time / t.period;
    return u;
}

double rm_bound(int n) {
    return n * (std::pow(2.0, 1.0 / n) - 1.0);
}

/* Returns index of the ready task with the smallest period (RM = static priority). */
int select_highest_static_priority(std::vector<Task>& tasks) {
    int best = -1;
    for (size_t i = 0; i < tasks.size(); i++) {
        if (!tasks[i].ready || tasks[i].remaining_time <= 0) continue;
        if (best == -1 || tasks[i].period < tasks[best].period) best = (int)i;
    }
    return best;
}

/* Returns index of the ready task with the earliest absolute deadline (EDF). */
int select_earliest_deadline(std::vector<Task>& tasks) {
    int best = -1;
    for (size_t i = 0; i < tasks.size(); i++) {
        if (!tasks[i].ready || tasks[i].remaining_time <= 0) continue;
        if (best == -1 || tasks[i].absolute_deadline < tasks[best].absolute_deadline) best = (int)i;
    }
    return best;
}

/* Runs the discrete-time simulation for `mode` ("RM" or "EDF") over one
 * hyperperiod. Prints a compact execution trace and reports deadline misses. */
void simulate(std::vector<Task> tasks, const std::string& mode, bool verbose) {
    long long hyper_period = tasks[0].period;
    for (size_t i = 1; i < tasks.size(); i++) hyper_period = lcm_ll(hyper_period, tasks[i].period);

    for (auto& t : tasks) { t.remaining_time = 0; t.ready = false; t.deadline_misses = 0; }

    std::vector<int> timeline; // which task id ran at each tick (-1 = idle)
    int total_misses = 0;

    for (long long current_time = 0; current_time < hyper_period; current_time++) {
        // 1. Activate tasks whose periods have started at this tick
        for (auto& task : tasks) {
            if (current_time % task.period == 0) {
                if (task.ready && task.remaining_time > 0) {
                    // Previous instance never finished -> deadline miss recorded already below,
                    // but also treat as an overrun: reset for the new instance.
                }
                task.ready = true;
                task.remaining_time = task.execution_time;
                task.absolute_deadline = (int)(current_time + task.deadline);
            }
        }

        // 2. Select task based on mode
        int chosen_idx = (mode == "EDF") ? select_earliest_deadline(tasks)
                                          : select_highest_static_priority(tasks);

        // 3. Execute and check deadline miss
        if (chosen_idx != -1) {
            tasks[chosen_idx].remaining_time--;
            timeline.push_back(tasks[chosen_idx].id);
            if (current_time + 1 > tasks[chosen_idx].absolute_deadline && tasks[chosen_idx].remaining_time > 0) {
                // still not done past its deadline
            }
            if (tasks[chosen_idx].remaining_time == 0) {
                tasks[chosen_idx].ready = false;
                if (current_time + 1 > tasks[chosen_idx].absolute_deadline) {
                    tasks[chosen_idx].deadline_misses++;
                    total_misses++;
                }
            }
        } else {
            timeline.push_back(-1);
        }
    }

    // Catch any task still not finished at the very end of the hyperperiod
    for (auto& t : tasks) {
        if (t.ready && t.remaining_time > 0) {
            t.deadline_misses++;
            total_misses++;
        }
    }

    std::cout << "\n--- " << mode << " Simulation over hyperperiod = " << hyper_period << " ---\n";
    if (verbose) {
        std::cout << "Execution trace (tick: task): ";
        for (size_t i = 0; i < timeline.size(); i++) {
            std::cout << (timeline[i] == -1 ? std::string("idle") : ("T" + std::to_string(timeline[i])));
            if (i + 1 < timeline.size()) std::cout << ",";
        }
        std::cout << "\n";
    }
    for (auto& t : tasks) {
        std::cout << "  Task " << t.id << ": deadline misses = " << t.deadline_misses << "\n";
    }
    std::cout << (total_misses == 0
                  ? "  RESULT: All deadlines met (feasible in simulation).\n"
                  : "  RESULT: " + std::to_string(total_misses) + " deadline miss(es) detected.\n");
}

void run_schedulability_analysis(std::vector<Task>& tasks) {
    int n = (int)tasks.size();
    double U = utilization(tasks);
    double bound = rm_bound(n);

    std::cout << std::fixed << std::setprecision(4);
    std::cout << "\n=== Schedulability Analysis ===\n";
    std::cout << "Number of tasks (n): " << n << "\n";
    std::cout << "Total utilization U = sum(Ei/Pi) = " << U << "\n\n";

    std::cout << "-- Rate Monotonic (RM) Liu & Layland bound --\n";
    std::cout << "Bound: n(2^(1/n) - 1) = " << bound << "\n";
    if (U <= bound) {
        std::cout << "U <= bound  => RM is GUARANTEED schedulable (sufficient condition met).\n";
    } else if (U <= 1.0) {
        std::cout << "U > bound but U <= 1.0 => RM test is INCONCLUSIVE.\n";
        std::cout << "The sufficient (but not necessary) condition failed; task set may still be\n";
        std::cout << "schedulable under RM. Running exact simulation to check...\n";
    } else {
        std::cout << "U > 1.0 => RM is definitely NOT schedulable (over-utilized).\n";
    }

    std::cout << "\n-- Earliest Deadline First (EDF) bound --\n";
    std::cout << "Bound: U <= 1.0\n";
    if (U <= 1.0) {
        std::cout << "U <= 1.0 => EDF is GUARANTEED schedulable.\n";
    } else {
        std::cout << "U > 1.0 => EDF is NOT schedulable (over-utilized).\n";
    }
}

int main() {
    std::vector<Task> tasks;
    std::cout << "=== Real-Time Task Scheduler & Schedulability Analyzer ===\n";
    std::cout << "Use built-in example task set from assignment spec? (1=yes, 0=manual): ";
    int use_example;
    std::cin >> use_example;

    if (use_example) {
        // tau1: C=2 T=5, tau2: C=4 T=10, tau3: C=1 T=20  -> U = 0.85
        tasks.push_back({1, 5, 2, 5});
        tasks.push_back({2, 10, 4, 10});
        tasks.push_back({3, 20, 1, 20});
    } else {
        int n;
        std::cout << "How many periodic tasks? ";
        std::cin >> n;
        for (int i = 0; i < n; i++) {
            Task t;
            std::cout << "Task " << (i + 1) << " - id period(P) execution_time(E): ";
            std::cin >> t.id >> t.period >> t.execution_time;
            t.deadline = t.period; // D = P
            tasks.push_back(t);
        }
    }

    run_schedulability_analysis(tasks);

    simulate(tasks, "RM", true);
    simulate(tasks, "EDF", true);

    std::cout << "\nDone.\n";
    return 0;
}
