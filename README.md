# Parallel Game of Life (MPI, strip decomposition)

Conway's Game of Life on an N × N board that wraps around at the edges (a torus). The board is split into horizontal strips, one per MPI process. Each step, every process swaps its border rows with the process above and the process below, then updates its own strip. The project measures **speedup** and the **cost of communication** on one laptop and on 2–4 laptops connected over Wi-Fi.

## Files

| File | What it is |
|---|---|
| [src/life_common.h](src/life_common.h) | Shared code: board layout, the Life rule, initial patterns, checksum, options |
| [src/life_serial.c](src/life_serial.c) | Single-process version: the baseline time T(1) and the reference result |
| [src/life_mpi.c](src/life_mpi.c) | MPI strip version: blocking (`MPI_Sendrecv`) and non-blocking (`MPI_Isend`/`Irecv` overlapped with compute) |
| [build.ps1](build.ps1) | Compiles both programs into `bin\` |
| [test.ps1](test.ps1) | Checks that MPI output equals serial output (P = 1..8, odd sizes, both modes) |
| [run_experiments.ps1](run_experiments.ps1) | Runs the strong- and weak-scaling experiments and appends the results to a CSV |
| [plot.py](plot.py) | Turns the CSVs into graphs and `summary.csv` |
| [setup_node.ps1](setup_node.ps1) | One-time setup for each laptop in a multi-laptop run |

## Design

- **Strips:** rank r owns about N/P consecutive rows. When N doesn't divide evenly, the first N mod P ranks each get one extra row.
- **Ghost cells:** each strip stores one extra row above and below, filled with copies of the neighbouring processes' border rows. Each row also stores one extra column on each side for the wrap-around, so the inner loop has no `if` checks and no modulo.
- **Communication per step:** each process sends 2 rows of N+2 bytes and receives the same, **however many processes there are**. Computation per step is about N²/P cells. So as P grows, each process computes less but still sends the same amount, and communication becomes a larger share of the time. This is the main effect the experiments measure.
- **Non-blocking mode:** start the receives and sends, compute the interior rows (they don't need the neighbours' rows), wait, then compute the 2 border rows. This hides network time behind computation.
- **Same start for any P:** the starting value of each cell is a hash of (seed, row, column). Every process builds its own strip without communicating, and the board is identical for any P.
- **Correctness:** each run prints the live-cell count and an order-independent checksum. These must match the serial run exactly. `test.ps1` checks them, plus one full-image comparison.
- **Timing:** `MPI_Wtime` around the communication calls and around the compute calls, kept separately. The CSV reports the maximum over ranks, because the slowest rank sets the run time.

## Build and test (one laptop)

You need the MinGW `gcc`/clang compiler, plus the MS-MPI runtime and SDK (`winget install Microsoft.msmpi Microsoft.msmpisdk`).

```powershell
.\build.ps1
.\test.ps1                                     # should end with "All tests passed."
.\run_experiments.ps1 -Out results\laptop1.csv
python plot.py results\laptop1.csv
```

Run one program by hand:
```powershell
& "C:\Program Files\Microsoft MPI\Bin\mpiexec.exe" -n 4 bin\life_mpi.exe 4096 200 --nonblocking
bin\life_serial.exe 4096 200
# options: --seed S  --density D  --pattern random|gliders  --pbm out.pbm  --label TEXT
```

## Running on 2–4 laptops (same Wi-Fi)

Use home Wi-Fi or a phone hotspot. Campus Wi-Fi usually blocks laptops from reaching each other.

**On every laptop, once:**
1. Copy this whole project folder onto the laptop. You only need to build on one machine; `bin\` holds the compiled programs.
2. Open an **Administrator** PowerShell in the folder and run:
   ```powershell
   powershell -ExecutionPolicy Bypass -File .\setup_node.ps1
   ```
   This installs the MS-MPI runtime, copies the programs to `C:\gol\bin`, sets the network to Private, opens the firewall, and prints the laptop's IP address. Write the IP down.
3. Ideally, use the **same Windows username and password** on all laptops. Create a local account such as `mpiuser` if needed. This avoids most launch errors.

**Every session:**
1. On **every** laptop, open a normal terminal and leave this running:
   ```powershell
   & "C:\Program Files\Microsoft MPI\Bin\smpd.exe" -d
   ```
2. On the main laptop, check that each laptop can reach the others: `ping 192.168.x.y`.
3. On the main laptop, check that MPI can start processes everywhere. Each laptop's name should be printed:
   ```powershell
   & "C:\Program Files\Microsoft MPI\Bin\mpiexec.exe" -hosts 2 192.168.1.10 1 192.168.1.11 1 hostname
   ```
4. Run the experiments from the main laptop. Name each CSV after its setup:
   ```powershell
   .\run_experiments.ps1 -Hosts 192.168.1.10,192.168.1.11 -Procs 1,2,4,8 `
       -Exe C:\gol\bin\life_mpi.exe -Out results\laptops2.csv
   .\run_experiments.ps1 -Hosts 192.168.1.10,192.168.1.11,192.168.1.12,192.168.1.13 `
       -Procs 1,2,4,8,16 -Exe C:\gol\bin\life_mpi.exe -Out results\laptops4.csv
   python plot.py results\laptop1.csv results\laptops2.csv results\laptops4.csv
   ```
   Processes are spread evenly and **in order**: ranks 0–3 on laptop 1, ranks 4–7 on laptop 2, and so on. So most strip borders stay inside one laptop, and only one border per laptop boundary goes over Wi-Fi.

**Troubleshooting**
- *Error about credentials or a logon failure:* add `-pwd YourPassword` to the `mpiexec` line once, with `-saveCreds`. Or use the same account and password on every laptop.
- *The run hangs or times out:* the firewall is blocking it. Re-run `setup_node.ps1`, or for the test session only, temporarily turn off the firewall for Private networks. Turn it back on afterwards: `.\setup_node.ps1 -Remove` cleans up the rules.
- *`life_mpi.exe` not found:* it must exist at **the same path** (`C:\gol\bin`) on every laptop.
- *Laptops can't ping each other:* the Wi-Fi has client isolation. Switch to a phone hotspot.

## Suggested experiments for the report

1. **One laptop, strong and weak scaling.** Already done: `results\laptop1.csv`.
2. **2 and 4 laptops**, same settings, compared with one laptop for the same P. Same work, more network.
3. **Board size vs network.** Over Wi-Fi each message takes milliseconds, so small boards will probably get *slower* across laptops. Add bigger boards to find where computation outweighs communication again:
   `-StrongSizes 2048,8192,16384 -Steps 100`
4. **Blocking vs non-blocking over Wi-Fi.** Overlapping communication with computation should matter much more here than on one laptop.

## Results so far (this laptop: Intel i5-1334U, 10 cores, 200 steps)

| N | P | time (s) | speedup | efficiency | comm share |
|---|---|---|---|---|---|
| 4096 | 1 | 2.64 | 0.89 | 89% | 0.1% |
| 4096 | 2 | 1.41 | 1.66 | 83% | 2.3% |
| 4096 | 4 | 1.04 | 2.25 | 56% | 14% |
| 4096 | 8 | 0.69 | 3.42 | 43% | 17% |

(Blocking mode, median of 3 runs. Full table: `results\summary.csv`. Graphs: `results\*.png`.)

What explains these numbers, for the report:
- On one laptop, sending a row is just a memory copy, so most of the "communication" time is really **waiting for slower processes**. This CPU has 2 fast performance cores and 8 slower efficiency cores. When P > 2, some strips run on slow cores and every other process waits for them at each border exchange.
- All processes share one memory bus. Life does little arithmetic per byte it reads, so computation itself slows down as P grows. You can see this in weak scaling: the compute time per process grows even though each process's work stays the same.
- Speedup at P = 1 is a bit below 1 because of run-to-run noise (turbo boost, thermal throttling), not MPI overhead. The MPI P = 1 run sends only 2 messages per step, to itself.
