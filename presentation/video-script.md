# Video script: Parallel Game of Life with MPI

About 8 minutes. **SCREEN** lines say what to show; **SAY** lines are what to say. Split the parts between team members however you like.

Before recording:
- Open `presentation/parallel-game-of-life.html` in a browser, full screen. The left and right arrow keys move between sections.
- Have a PowerShell window open in `C:\uni-work\psa\GameOfLife`, with the font made large.
- For part 7, have `smpd.exe -d` already running as `mpiuser` on both laptops.
- Plug both laptops in and close other apps, so the timings stay steady.

---

## 1. Introduction (30 s)

**SCREEN:** Title section, with the board playing at 4 processes.

**SAY:**
"Our project is Conway's Game of Life, parallelised with MPI. We wrote it in C and ran it on one laptop and then on two laptops connected over Wi-Fi. We wanted to answer two questions: how much faster does it get when we split the work, and what does communication between processes cost?"

## 2. The rules (30 s)

**SCREEN:** "Two rules" section.

**SAY:**
"The board is a grid of cells that are alive or dead. Each generation, every cell looks at its 8 neighbours. A live cell with 2 or 3 live neighbours survives, otherwise it dies. A dead cell with exactly 3 live neighbours is born. The board wraps around at the edges, like a torus.

The important point for parallel computing: every cell's next state depends only on the current board. So all cells can be updated at the same time, which makes the problem a good fit for parallelism."

## 3. How we split the board (1 min)

**SCREEN:** Back to the live demo. Switch between 1, 2, 4 and 8 processes. Then show the "How we split it" diagram.

**SAY:**
"We split the board into horizontal strips, one per MPI process. Each colour here is one process, and it only updates its own strip.

But a cell on the edge of a strip needs neighbours from the next strip, which belong to another process. So each process keeps one extra row above and below its strip, called a ghost row. Every step, each process sends its top row to the process above and its bottom row to the process below. You can see the arrows flash at each exchange.

This gives the trade-off we measure. With P processes, each one computes about N² over P cells. But it always sends exactly 2 rows per step, however many processes there are. So as P grows, computation per process shrinks and communication stays the same."

## 4. One step: blocking vs non-blocking (45 s)

**SCREEN:** "One step" section.

**SAY:**
"We wrote two versions of the exchange. The blocking version uses MPI_Sendrecv: it waits until both ghost rows have arrived, then computes the whole strip.

The non-blocking version uses MPI_Isend and MPI_Irecv. It starts the transfers, then computes the interior rows, which don't need ghost rows, while the messages travel. Then it waits and finishes the two border rows. This hides communication behind computation.

Both versions give exactly the same board as the serial program. Our test script checks 65 cases: 4 board sizes, 1 to 8 processes and both modes, plus one full image comparison. All pass."

**SCREEN (optional):** Run `.\test.ps1` and show the last lines ending with "All tests passed."

## 5. Live run on one laptop (1 min)

**SCREEN:** PowerShell. Run these one at a time:

```powershell
bin\life_serial.exe 4096 200
& "C:\Program Files\Microsoft MPI\Bin\mpiexec.exe" -n 2 bin\life_mpi.exe 4096 200
& "C:\Program Files\Microsoft MPI\Bin\mpiexec.exe" -n 4 bin\life_mpi.exe 4096 200
& "C:\Program Files\Microsoft MPI\Bin\mpiexec.exe" -n 8 bin\life_mpi.exe 4096 200
```

**SAY:**
"This is a 4096 by 4096 board, about 16.7 million cells, for 200 generations. First the serial version: about 2 to 2.7 seconds. Now with 2, 4 and 8 processes, the total time goes down to about 1.1 seconds.

Look at the last two columns: the number of live cells and a checksum. They're identical for every process count. That shows the parallel version computes exactly the same board as the serial one."

## 6. One-laptop results (1 min)

**SCREEN:** "One laptop" section. Switch between the 1024 and 4096 boards.

**SAY:**
"These are our measurements on one laptop. With 8 processes on the 4096 board, we got a 3.4× speedup. That's good, but not the ideal 8×.

The bar chart shows why. The amber part is communication, and it grows from almost nothing to about 17% of the time. On one laptop, sending a row is just a memory copy, so most of that amber is waiting. This CPU has 2 fast cores and 8 slower ones, and all processes share one memory bus. Fast processes wait for slow ones at every exchange."

## 7. Live run on two laptops (1 min 15 s)

**SCREEN:** PowerShell, in the `mpiuser` window. Show the second laptop too, if you can.

```powershell
$mpi = "C:\Program Files\Microsoft MPI\Bin\mpiexec.exe"
& $mpi -wdir C:\gol\bin -env MPICH_NETMASK 192.168.18.0/255.255.255.0 -hosts 2 192.168.18.57 4 192.168.18.79 4 C:\gol\bin\life_mpi.exe 4096 200 --nonblocking
```

**SAY:**
"Now the real distributed run. The same program, 8 processes, but 4 run on this laptop and 4 on the second laptop over Wi-Fi. MPI starts the processes on the other machine for us through its service, called smpd.

We give ranks 0 to 3 to this laptop and 4 to 7 to the other one, so neighbouring strips sit on the same machine. Only two borders cross the network: between rank 3 and 4, and between rank 7 and rank 0, because the board wraps around.

[wait for the result]

The sixth column shows 2 hosts, and the checksum is the same as before, so the answer is correct. But it took about 9 seconds instead of 1.1. Almost all of that is communication."

## 8. Two-laptop findings (1 min 30 s)

**SCREEN:** "Two laptops" section. Point at the bar chart, then at each of the four finding cards.

**SAY:**
"Over Wi-Fi, the same job was about 8 times slower than on one laptop, and 93% of the time was spent communicating. We found four things.

**One:** the computation still splits perfectly. The slowest process's compute time halves every time we double the processes: 2.6, 1.3, 0.7 seconds. The algorithm works. The network is what slows it down.

**Two:** the cost is waiting, not data volume. Each step waits 30 to 65 milliseconds for border rows, whether a row is 1,000 or 4,000 cells. That's far less data than Wi-Fi can carry, so the time goes into the delay per message, called latency. That delay is about 10 times the 4 ms ping between the laptops, because every message passes through MPI, TCP and the Wi-Fi driver.

**Three:** non-blocking mode helps much more over Wi-Fi. With 2 processes it was 37% faster than blocking, while on one laptop the two modes were almost equal. Blocking sends the two border rows one after the other and waits for the network twice per step. Non-blocking starts both at once and waits once.

**Four:** the slowest laptop sets the pace. The second laptop computed about 1.9 times slower than ours, and every step has to wait for it."

## 9. When would the network pay off? (45 s)

**SCREEN:** Last section. Click "Wi-Fi, from ping", then "Wi-Fi, measured". Then drag the board-size slider up to 16384.

**SAY:**
"Before the run, we modelled the network using the ping time, about 2 to 3 milliseconds. That predicted a speedup of 1.4×. Reality was 0.22×. When we set the model to the latency we actually measured, about 20 ms per message, it matches our measurements.

The model also tells us when two laptops would pay off. Each process needs much more computation for every message it sends. The model predicts that above roughly 8,300 by 8,300 cells, 8 networked processes beat a single process. We haven't measured that: it's a prediction from our data."

## 10. Conclusion (30 s)

**SCREEN:** Footer, or back to the live demo.

**SAY:**
"To sum up: strip decomposition with ghost rows parallelises Game of Life correctly, with identical results on one or two machines. On one laptop we got up to 3.4× speedup. Across two laptops over Wi-Fi, communication latency dominated and made it 8 times slower. Overlapping communication with computation helped noticeably. Parallel speedup depends not only on splitting the work, but on keeping enough computation per message to hide the cost of communication. Thank you."
