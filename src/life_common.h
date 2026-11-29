/*
 * life_common.h - code shared by the serial and MPI versions.
 *
 * Grid layout (both versions):
 *   - The global board is N x N cells on a torus (edges wrap around).
 *   - Each stored row has N + 2 bytes: one ghost column on each side, so the
 *     inner loop never needs a modulo. Column 0 mirrors column N, column N+1
 *     mirrors column 1.
 *   - A block of `rows` real rows is stored with one ghost row above and one
 *     below: rows + 2 rows in total. Real rows are 1..rows.
 *
 * Initial state is a pure function of (seed, global row, global column), so
 * every process can build its own strip without any communication, and the
 * board is identical no matter how many processes are used.
 */
#ifndef LIFE_COMMON_H
#define LIFE_COMMON_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef unsigned char cell;

/* ---- deterministic hashing (splitmix64) ---------------------------------- */
static inline uint64_t mix64(uint64_t x)
{
    x += 0x9E3779B97F4A7C15ULL;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
    return x ^ (x >> 31);
}

static inline uint64_t cell_hash(uint64_t seed, uint64_t i, uint64_t j)
{
    return mix64(seed ^ mix64(i * 0x100000001B3ULL + j));
}

/* ---- initial patterns ----------------------------------------------------- */
enum pattern { PAT_RANDOM, PAT_GLIDERS };

static inline int initial_cell(enum pattern pat, uint64_t seed, double density,
                               int N, int gi, int gj)
{
    if (pat == PAT_RANDOM) {
        uint64_t h = cell_hash(seed, (uint64_t)gi, (uint64_t)gj);
        return (double)(h >> 11) * (1.0 / 9007199254740992.0) < density;
    }
    /* PAT_GLIDERS: one glider in every 16x16 tile (good for eyeballing). */
    (void)seed; (void)density; (void)N;
    int r = gi % 16, c = gj % 16;
    return (r == 1 && c == 2) || (r == 2 && c == 3) ||
           (r == 3 && (c == 1 || c == 2 || c == 3));
}

/* Fill real rows 1..rows of `g` (global rows first_row..first_row+rows-1). */
static void init_block(cell *g, int rows, int first_row, int N,
                       enum pattern pat, uint64_t seed, double density)
{
    const int W = N + 2;
    memset(g, 0, (size_t)(rows + 2) * W);
    for (int r = 1; r <= rows; r++)
        for (int j = 1; j <= N; j++)
            g[(size_t)r * W + j] =
                (cell)initial_cell(pat, seed, density, N, first_row + r - 1, j - 1);
}

/* Copy wrap-around columns for rows lo..hi (inclusive). */
static inline void fill_ghost_cols(cell *g, int lo, int hi, int N)
{
    const int W = N + 2;
    for (int r = lo; r <= hi; r++) {
        cell *row = g + (size_t)r * W;
        row[0] = row[N];
        row[N + 1] = row[1];
    }
}

/* ---- the Game of Life rule, one row at a time ----------------------------- */
/* up/mid/down point at full rows (including ghost columns). Writes out[1..N]. */
static inline void step_row(const cell *restrict up, const cell *restrict mid,
                            const cell *restrict down, cell *restrict out, int N)
{
    for (int j = 1; j <= N; j++) {
        int n = up[j - 1] + up[j] + up[j + 1] +
                mid[j - 1]        + mid[j + 1] +
                down[j - 1] + down[j] + down[j + 1];
        /* alive next step if 3 neighbours, or 2 neighbours and alive now */
        out[j] = (cell)((n == 3) | ((n == 2) & mid[j]));
    }
}

/* Update real rows lo..hi of `cur` into `next`. */
static inline void step_rows(const cell *cur, cell *next, int lo, int hi, int N)
{
    const size_t W = (size_t)N + 2;
    for (int r = lo; r <= hi; r++)
        step_row(cur + (r - 1) * W, cur + r * W, cur + (r + 1) * W,
                 next + r * W, N);
}

/* ---- verification --------------------------------------------------------- */
/* Order-independent fingerprint: sum of hash(i, j) over live cells. Two
 * boards with the same population and checksum are equal with overwhelming
 * probability, and partial sums from different processes simply add up. */
static void block_stats(const cell *g, int rows, int first_row, int N,
                        uint64_t *alive, uint64_t *checksum)
{
    const int W = N + 2;
    uint64_t a = 0, cs = 0;
    for (int r = 1; r <= rows; r++)
        for (int j = 1; j <= N; j++)
            if (g[(size_t)r * W + j]) {
                a++;
                cs += cell_hash(0xC0FFEEULL, (uint64_t)(first_row + r - 1),
                                (uint64_t)(j - 1));
            }
    *alive = a;
    *checksum = cs;
}

/* Write an N x N board (no ghost cells, row-major) as a plain PBM image. */
static int write_pbm(const char *path, const cell *board, int N)
{
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    fprintf(f, "P1\n%d %d\n", N, N);
    for (int i = 0; i < N; i++) {
        for (int j = 0; j < N; j++)
            fputc(board[(size_t)i * N + j] ? '1' : '0', f);
        fputc('\n', f);
    }
    fclose(f);
    return 0;
}

/* ---- command line --------------------------------------------------------- */
struct options {
    int N;            /* board is N x N            */
    int steps;        /* generations to simulate    */
    uint64_t seed;
    double density;   /* fraction alive at start    */
    enum pattern pat;
    int nonblocking;  /* MPI only: overlap comm/comp */
    const char *pbm;  /* optional output image      */
    const char *label;/* free-text tag for the CSV  */
};

static void usage(const char *prog)
{
    fprintf(stderr,
        "usage: %s N STEPS [--seed S] [--density D] [--pattern random|gliders]\n"
        "          [--nonblocking] [--pbm out.pbm] [--label TEXT]\n", prog);
}

static int parse_options(int argc, char **argv, struct options *o)
{
    o->seed = 42; o->density = 0.3; o->pat = PAT_RANDOM;
    o->nonblocking = 0; o->pbm = NULL; o->label = "-";
    if (argc < 3) return -1;
    o->N = atoi(argv[1]);
    o->steps = atoi(argv[2]);
    if (o->N < 3 || o->steps < 0) return -1;
    for (int i = 3; i < argc; i++) {
        if (!strcmp(argv[i], "--seed") && i + 1 < argc)
            o->seed = strtoull(argv[++i], NULL, 10);
        else if (!strcmp(argv[i], "--density") && i + 1 < argc)
            o->density = atof(argv[++i]);
        else if (!strcmp(argv[i], "--pattern") && i + 1 < argc) {
            const char *p = argv[++i];
            if (!strcmp(p, "random")) o->pat = PAT_RANDOM;
            else if (!strcmp(p, "gliders")) o->pat = PAT_GLIDERS;
            else return -1;
        }
        else if (!strcmp(argv[i], "--nonblocking")) o->nonblocking = 1;
        else if (!strcmp(argv[i], "--pbm") && i + 1 < argc) o->pbm = argv[++i];
        else if (!strcmp(argv[i], "--label") && i + 1 < argc) o->label = argv[++i];
        else return -1;
    }
    return 0;
}

/* CSV columns printed by both programs (header printed by scripts). */
#define CSV_HEADER "version,label,N,steps,procs,hosts,total_s,compute_s,comm_s,comm_avg_s,alive,checksum"

#endif
