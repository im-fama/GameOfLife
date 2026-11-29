/*
 * life_mpi.c - Game of Life with 1-D strip (row-block) decomposition.
 *
 *   mpiexec -n P life_mpi N STEPS [options]     (see life_common.h)
 *
 * Decomposition
 *   The N x N torus is cut into P horizontal strips. Rank r owns
 *   N/P rows (the first N%P ranks get one extra). Each strip keeps one ghost
 *   row above and below. Every generation, each rank:
 *     1. sends its top real row to the rank above and receives the row
 *        below its strip from the rank below (and vice versa),
 *     2. updates all of its real rows.
 *   Because the board is a torus, rank 0's "above" neighbour is rank P-1.
 *   Per step each rank sends 2 rows = 2(N+2) bytes and receives the same,
 *   independent of P, while its compute work is ~N*N/P cells.
 *
 * Modes
 *   blocking (default): MPI_Sendrecv for both halos, then compute.
 *   --nonblocking     : post MPI_Irecv/MPI_Isend, compute the interior rows
 *                       (which do not need halos) while messages are in
 *                       flight, then MPI_Waitall and compute the two border
 *                       rows. Hides communication behind computation.
 *
 * Timing (MPI_Wtime): compute time and communication time are accumulated
 * separately on each rank. Rank 0 prints the max over ranks for total,
 * compute and comm, and the average comm, as one CSV line.
 */
#include "life_common.h"
#include <mpi.h>

int main(int argc, char **argv)
{
    MPI_Init(&argc, &argv);
    int rank, P;
    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    MPI_Comm_size(MPI_COMM_WORLD, &P);

    struct options o;
    if (parse_options(argc, argv, &o)) {
        if (rank == 0) usage(argv[0]);
        MPI_Finalize();
        return 1;
    }
    const int N = o.N;
    if (N < P) {
        if (rank == 0) fprintf(stderr, "need N >= number of processes\n");
        MPI_Finalize();
        return 1;
    }

    /* ---- how many hosts are we running on? (for the CSV) ---------------- */
    char name[MPI_MAX_PROCESSOR_NAME] = {0};
    int name_len;
    MPI_Get_processor_name(name, &name_len);
    char *all_names = NULL;
    if (rank == 0) all_names = calloc((size_t)P, MPI_MAX_PROCESSOR_NAME);
    MPI_Gather(name, MPI_MAX_PROCESSOR_NAME, MPI_CHAR, all_names,
               MPI_MAX_PROCESSOR_NAME, MPI_CHAR, 0, MPI_COMM_WORLD);
    int hosts = 0;
    if (rank == 0) {
        for (int i = 0; i < P; i++) {
            int seen = 0;
            for (int k = 0; k < i && !seen; k++)
                seen = !strcmp(all_names + (size_t)i * MPI_MAX_PROCESSOR_NAME,
                               all_names + (size_t)k * MPI_MAX_PROCESSOR_NAME);
            hosts += !seen;
        }
        free(all_names);
    }

    /* ---- my strip ------------------------------------------------------- */
    const int base = N / P, extra = N % P;
    const int L = base + (rank < extra);                    /* my real rows */
    const int first = rank * base + (rank < extra ? rank : extra);
    const int up = (rank - 1 + P) % P, down = (rank + 1) % P;

    const size_t W = (size_t)N + 2, bytes = (size_t)(L + 2) * W;
    cell *cur = malloc(bytes), *next = malloc(bytes);
    if (!cur || !next) {
        fprintf(stderr, "rank %d: out of memory\n", rank);
        MPI_Abort(MPI_COMM_WORLD, 1);
    }
    init_block(cur, L, first, N, o.pat, o.seed, o.density);
    memset(next, 0, bytes);

    enum { TAG_UP = 0, TAG_DOWN = 1 };   /* direction the row travels */
    double t_comp = 0.0, t_comm = 0.0, t;

    MPI_Barrier(MPI_COMM_WORLD);
    const double t_start = MPI_Wtime();

    for (int s = 0; s < o.steps; s++) {
        fill_ghost_cols(cur, 1, L, N);   /* halo rows then carry them too */

        if (!o.nonblocking) {
            t = MPI_Wtime();
            /* my top row goes up; the row below my strip arrives from below */
            MPI_Sendrecv(cur + 1 * W, (int)W, MPI_UNSIGNED_CHAR, up, TAG_UP,
                         cur + (L + 1) * W, (int)W, MPI_UNSIGNED_CHAR, down, TAG_UP,
                         MPI_COMM_WORLD, MPI_STATUS_IGNORE);
            /* my bottom row goes down; the row above my strip arrives from above */
            MPI_Sendrecv(cur + L * W, (int)W, MPI_UNSIGNED_CHAR, down, TAG_DOWN,
                         cur, (int)W, MPI_UNSIGNED_CHAR, up, TAG_DOWN,
                         MPI_COMM_WORLD, MPI_STATUS_IGNORE);
            t_comm += MPI_Wtime() - t;

            t = MPI_Wtime();
            step_rows(cur, next, 1, L, N);
            t_comp += MPI_Wtime() - t;
        } else {
            MPI_Request req[4];
            t = MPI_Wtime();
            MPI_Irecv(cur, (int)W, MPI_UNSIGNED_CHAR, up, TAG_DOWN,
                      MPI_COMM_WORLD, &req[0]);
            MPI_Irecv(cur + (L + 1) * W, (int)W, MPI_UNSIGNED_CHAR, down, TAG_UP,
                      MPI_COMM_WORLD, &req[1]);
            MPI_Isend(cur + 1 * W, (int)W, MPI_UNSIGNED_CHAR, up, TAG_UP,
                      MPI_COMM_WORLD, &req[2]);
            MPI_Isend(cur + L * W, (int)W, MPI_UNSIGNED_CHAR, down, TAG_DOWN,
                      MPI_COMM_WORLD, &req[3]);
            t_comm += MPI_Wtime() - t;

            /* interior rows 2..L-1 only touch rows 1..L: no halo needed */
            t = MPI_Wtime();
            if (L >= 3) step_rows(cur, next, 2, L - 1, N);
            t_comp += MPI_Wtime() - t;

            t = MPI_Wtime();
            MPI_Waitall(4, req, MPI_STATUSES_IGNORE);   /* exposed comm time */
            t_comm += MPI_Wtime() - t;

            t = MPI_Wtime();
            step_rows(cur, next, 1, 1, N);
            if (L >= 2) step_rows(cur, next, L, L, N);
            t_comp += MPI_Wtime() - t;
        }
        cell *tmp = cur; cur = next; next = tmp;
    }

    const double t_total = MPI_Wtime() - t_start;

    /* ---- gather timings and verification data --------------------------- */
    double mine[3] = { t_total, t_comp, t_comm }, mx[3], comm_sum;
    MPI_Reduce(mine, mx, 3, MPI_DOUBLE, MPI_MAX, 0, MPI_COMM_WORLD);
    MPI_Reduce(&t_comm, &comm_sum, 1, MPI_DOUBLE, MPI_SUM, 0, MPI_COMM_WORLD);

    unsigned long long st[2], tot[2];
    uint64_t a, cs;
    block_stats(cur, L, first, N, &a, &cs);
    st[0] = a; st[1] = cs;
    MPI_Reduce(st, tot, 2, MPI_UNSIGNED_LONG_LONG, MPI_SUM, 0, MPI_COMM_WORLD);

    if (o.pbm) {   /* collect the whole board on rank 0 (small N only!) */
        cell *mine_rows = malloc((size_t)L * N);
        for (int r = 0; r < L; r++)
            memcpy(mine_rows + (size_t)r * N, cur + (r + 1) * W + 1, N);
        int *counts = NULL, *displs = NULL;
        cell *board = NULL;
        if (rank == 0) {
            counts = malloc(P * sizeof *counts);
            displs = malloc(P * sizeof *displs);
            for (int i = 0, off = 0; i < P; i++) {
                counts[i] = (base + (i < extra)) * N;
                displs[i] = off;
                off += counts[i];
            }
            board = malloc((size_t)N * N);
        }
        MPI_Gatherv(mine_rows, L * N, MPI_UNSIGNED_CHAR, board, counts, displs,
                    MPI_UNSIGNED_CHAR, 0, MPI_COMM_WORLD);
        if (rank == 0) {
            write_pbm(o.pbm, board, N);
            free(board); free(counts); free(displs);
        }
        free(mine_rows);
    }

    if (rank == 0)
        printf("%s,%s,%d,%d,%d,%d,%.6f,%.6f,%.6f,%.6f,%llu,%016llx\n",
               o.nonblocking ? "mpi_nonblocking" : "mpi_blocking", o.label, N,
               o.steps, P, hosts, mx[0], mx[1], mx[2], comm_sum / P, tot[0], tot[1]);

    free(cur); free(next);
    MPI_Finalize();
    return 0;
}
