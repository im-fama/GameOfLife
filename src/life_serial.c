/*
 * life_serial.c - single-process Game of Life. This is the baseline T(1)
 * used to compute speedup, and the reference output for correctness tests.
 *
 *   life_serial N STEPS [options]      (see life_common.h for options)
 *
 * Prints one CSV line (see CSV_HEADER).
 */
#include "life_common.h"
#include <time.h>

#ifdef _WIN32
#include <windows.h>
static double now(void)
{
    LARGE_INTEGER f, c;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart / (double)f.QuadPart;
}
#else
static double now(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec * 1e-9;
}
#endif

int main(int argc, char **argv)
{
    struct options o;
    if (parse_options(argc, argv, &o)) { usage(argv[0]); return 1; }

    const int N = o.N;
    const size_t W = (size_t)N + 2, bytes = (size_t)(N + 2) * W;
    cell *cur = malloc(bytes), *next = malloc(bytes);
    if (!cur || !next) { fprintf(stderr, "out of memory\n"); return 1; }

    init_block(cur, N, 0, N, o.pat, o.seed, o.density);
    memset(next, 0, bytes);

    double t0 = now();
    for (int s = 0; s < o.steps; s++) {
        /* Torus: ghost row 0 is real row N, ghost row N+1 is real row 1. */
        fill_ghost_cols(cur, 1, N, N);
        memcpy(cur, cur + N * W, W);
        memcpy(cur + (N + 1) * W, cur + W, W);
        step_rows(cur, next, 1, N, N);
        cell *t = cur; cur = next; next = t;
    }
    double total = now() - t0;

    uint64_t alive, cs;
    block_stats(cur, N, 0, N, &alive, &cs);

    if (o.pbm) {
        cell *board = malloc((size_t)N * N);
        for (int i = 0; i < N; i++)
            memcpy(board + (size_t)i * N, cur + (i + 1) * W + 1, N);
        write_pbm(o.pbm, board, N);
        free(board);
    }

    printf("serial,%s,%d,%d,1,1,%.6f,%.6f,0,0,%llu,%016llx\n", o.label, N, o.steps,
           total, total, (unsigned long long)alive, (unsigned long long)cs);
    free(cur); free(next);
    return 0;
}
