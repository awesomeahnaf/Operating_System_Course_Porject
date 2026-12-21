/*
 * parallel_sum.c
 * CSC413/CSE315 - Design of Operating Systems
 * Part A: Parallel Number Range Sum (with Dynamic Load Balancer enhancement)
 *
 * Core Task:
 *   - Parent forks W children.
 *   - Each child receives a [start, end] range via a pipe, computes the sum
 *     of all integers in that range, and pipes the result back.
 *   - Invalid ranges (start > end) cause the child to send -1 back.
 *   - Parent adds up all sub-sums (ignoring/reporting errors) for the grand total.
 *
 * Enhancement (Dynamic Load Balancer):
 *   - Instead of the user manually typing a start/end for every child, the user
 *     can just supply N (sum 1..N) and W (number of workers). The parent evenly
 *     divides [1, N] into W contiguous chunks and assigns one chunk per child.
 *
 * Build:  make
 * Run:    ./parallel_sum
 */

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/wait.h>
#include <errno.h>

typedef struct {
    long start;
    long end;
} Range;

/* Child process logic: read a Range from read_fd, compute sum, write result to write_fd */
static void child_worker(int read_fd, int write_fd, int child_index) {
    Range r;
    ssize_t n = read(read_fd, &r, sizeof(Range));
    if (n != sizeof(Range)) {
        fprintf(stderr, "[child %d] failed to read range from pipe\n", child_index);
        long err = -1;
        write(write_fd, &err, sizeof(long));
        _exit(1);
    }

    long result;
    if (r.start > r.end) {
        /* Error reporting: invalid range */
        fprintf(stderr, "[child %d] INVALID RANGE (%ld > %ld) -> sending -1\n",
                child_index, r.start, r.end);
        result = -1;
    } else {
        long sum = 0;
        for (long i = r.start; i <= r.end; i++) {
            sum += i;
        }
        result = sum;
        fprintf(stderr, "[child %d pid=%d] range [%ld, %ld] -> sum = %ld\n",
                child_index, getpid(), r.start, r.end, result);
    }

    write(write_fd, &result, sizeof(long));
    close(read_fd);
    close(write_fd);
    _exit(0);
}

/* Manual mode: ask user for each child's [start, end] individually */
static void run_manual_mode(int num_children) {
    int (*to_child)[2]   = malloc(sizeof(int[2]) * num_children);
    int (*from_child)[2] = malloc(sizeof(int[2]) * num_children);
    pid_t *pids = malloc(sizeof(pid_t) * num_children);
    Range *ranges = malloc(sizeof(Range) * num_children);

    for (int i = 0; i < num_children; i++) {
        printf("Enter start and end for chunk %d: ", i + 1);
        fflush(stdout);
        if (scanf("%ld %ld", &ranges[i].start, &ranges[i].end) != 2) {
            fprintf(stderr, "Invalid input.\n");
            exit(1);
        }
    }

    for (int i = 0; i < num_children; i++) {
        if (pipe(to_child[i]) == -1 || pipe(from_child[i]) == -1) {
            perror("pipe");
            exit(1);
        }

        pid_t pid = fork();
        if (pid < 0) {
            perror("fork");
            exit(1);
        } else if (pid == 0) {
            /* Child: only close/keep our OWN two ends. We deliberately do NOT try
             * to close inherited fds belonging to sibling pipes here: because the
             * parent has already closed its unused ends of earlier pipes, those fd
             * numbers can be recycled by the kernel for a *later* pipe() call. Closing
             * a "sibling's fd" by stale number in that case can accidentally close our
             * own pipe. Since this child exits immediately after replying, leaking a
             * few inherited fds is harmless. */
            close(to_child[i][1]);
            close(from_child[i][0]);
            child_worker(to_child[i][0], from_child[i][1], i);
        } else {
            pids[i] = pid;
            close(to_child[i][0]);
            close(from_child[i][1]);
        }
    }

    long grand_total = 0;
    for (int i = 0; i < num_children; i++) {
        write(to_child[i][1], &ranges[i], sizeof(Range));
        close(to_child[i][1]);

        long result;
        read(from_child[i][0], &result, sizeof(long));
        close(from_child[i][0]);

        if (result == -1) {
            printf("Chunk %d [%ld, %ld]: ERROR (invalid range), skipped in total\n",
                   i + 1, ranges[i].start, ranges[i].end);
        } else {
            printf("Chunk %d [%ld, %ld]: sum = %ld\n",
                   i + 1, ranges[i].start, ranges[i].end, result);
            grand_total += result;
        }
        waitpid(pids[i], NULL, 0);
    }

    printf("\n=== GRAND TOTAL: %ld ===\n", grand_total);

    free(to_child); free(from_child); free(pids); free(ranges);
}

/* Enhancement: Dynamic Load Balancer mode. User gives N and W; parent computes
 * equal chunks of [1, N] across W workers automatically. */
static void run_dynamic_mode(long N, int W) {
    Range *ranges = malloc(sizeof(Range) * W);

    long base_chunk = N / W;
    long remainder = N % W;
    long current = 1;

    for (int i = 0; i < W; i++) {
        long chunk_size = base_chunk + (i < remainder ? 1 : 0); /* spread remainder across first workers */
        ranges[i].start = current;
        ranges[i].end = current + chunk_size - 1;
        current += chunk_size;
        if (chunk_size == 0) {
            /* More workers than numbers: give an empty/invalid-ish range */
            ranges[i].start = 1;
            ranges[i].end = 0; /* start > end -> child reports -1 */
        }
    }

    int (*to_child)[2]   = malloc(sizeof(int[2]) * W);
    int (*from_child)[2] = malloc(sizeof(int[2]) * W);
    pid_t *pids = malloc(sizeof(pid_t) * W);

    for (int i = 0; i < W; i++) {
        if (pipe(to_child[i]) == -1 || pipe(from_child[i]) == -1) {
            perror("pipe");
            exit(1);
        }

        pid_t pid = fork();
        if (pid < 0) {
            perror("fork");
            exit(1);
        } else if (pid == 0) {
            close(to_child[i][1]);
            close(from_child[i][0]);
            child_worker(to_child[i][0], from_child[i][1], i);
        } else {
            pids[i] = pid;
            close(to_child[i][0]);
            close(from_child[i][1]);
        }
    }

    long grand_total = 0;
    printf("\nDynamic Load Balancer: N=%ld split across W=%d workers\n\n", N, W);
    for (int i = 0; i < W; i++) {
        write(to_child[i][1], &ranges[i], sizeof(Range));
        close(to_child[i][1]);

        long result;
        read(from_child[i][0], &result, sizeof(long));
        close(from_child[i][0]);

        if (result == -1) {
            printf("Worker %d [%ld, %ld]: ERROR (invalid/empty range)\n",
                   i + 1, ranges[i].start, ranges[i].end);
        } else {
            printf("Worker %d [%ld, %ld]: sum = %ld\n",
                   i + 1, ranges[i].start, ranges[i].end, result);
            grand_total += result;
        }
        waitpid(pids[i], NULL, 0);
    }

    printf("\n=== GRAND TOTAL (1..%ld): %ld ===\n", N, grand_total);
    long expected = N * (N + 1) / 2;
    printf("=== Expected (formula N*(N+1)/2): %ld  [%s] ===\n",
           expected, (expected == grand_total) ? "MATCH" : "MISMATCH");

    free(to_child); free(from_child); free(pids); free(ranges);
}

int main(void) {
    int mode;
    printf("Parallel Number Range Sum\n");
    printf("1) Manual mode  - enter each child's [start, end] yourself\n");
    printf("2) Dynamic Load Balancer mode - enter N and number of workers W\n");
    printf("Choose mode (1 or 2): ");
    if (scanf("%d", &mode) != 1) {
        fprintf(stderr, "Invalid input.\n");
        return 1;
    }

    if (mode == 1) {
        int num_children;
        printf("How many chunks/children? ");
        if (scanf("%d", &num_children) != 1 || num_children <= 0) {
            fprintf(stderr, "Invalid number of children.\n");
            return 1;
        }
        run_manual_mode(num_children);
    } else if (mode == 2) {
        long N;
        int W;
        printf("Enter N (sum range 1..N): ");
        scanf("%ld", &N);
        printf("Enter W (number of worker processes): ");
        scanf("%d", &W);
        if (N <= 0 || W <= 0) {
            fprintf(stderr, "Invalid N or W.\n");
            return 1;
        }
        run_dynamic_mode(N, W);
    } else {
        fprintf(stderr, "Invalid mode.\n");
        return 1;
    }

    return 0;
}
