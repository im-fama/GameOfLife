# Video script: Parallel Game of Life with MPI

About 10 minutes. **SCREEN** lines say what to show; **SAY** lines are what to say. Split the parts between team members however you like.

No live runs: everything shown is the presentation page and the results we already measured.

Before recording:
- Open `presentation/parallel-game-of-life.html` in a browser, full screen. The left and right arrow keys move between sections.
- Close other apps and notifications.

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

**SCREEN:** The live demo at the top of the page. Switch between 1, 2, 4 and 8 processes. Then show the "How we split it" diagram.

**SAY:**
"This animation is a visualisation of how our program divides the work. We split the board into horizontal strips, one per MPI process. Each colour here is one process, and it only updates its own strip.

But a cell on the edge of a strip needs neighbours from the next strip, which belong to another process. So each process keeps one extra row above and below its strip, called a ghost row. Every step, each process sends its top row to the process above and its bottom row to the process below. You can see the arrows flash at each exchange.

This gives the trade-off we measure. With P processes, each one computes about N² over P cells. But it always sends exactly 2 rows per step, however many processes there are. So as P grows, computation per process shrinks and communication stays the same."

## 4. One step: blocking vs non-blocking (45 s)

**SCREEN:** "One step" section.

**SAY:**
"We wrote two versions of the exchange. The blocking version uses MPI_Sendrecv: it waits until both ghost rows have arrived, then computes the whole strip.

The non-blocking version uses MPI_Isend and MPI_Irecv. It starts the transfers, then computes the interior rows, which don't need ghost rows, while the messages travel. Then it waits and finishes the two border rows. This hides communication behind computation."

## 5. How we know the results are correct (30 s)

**SCREEN:** Stay on "One step", pointing at the correctness note.

**SAY:**
"Before measuring speed, we checked correctness. Every run prints the number of live cells and a checksum of the final board. Our test script compared the parallel version with the serial program in 65 cases: 4 board sizes, 1 to 8 processes and both modes, plus one full image comparison. All of them matched exactly.

The same holds for every experiment we ran, including all the two-laptop runs: for each board size, every run produced the same checksum. So the parallel program computes exactly the same board, whether it runs on one process, eight processes, or two machines."

## 6. One-laptop results (1 min 15 s)

**SCREEN:** "One laptop" section. Switch between the 1024 and 4096 boards.

**SAY:**
"These are our measurements on one laptop: 200 generations, each configuration run 3 times, and we use the median. Speedup means serial time divided by parallel time.

On the 4096 by 4096 board, about 16.7 million cells, the serial program takes about 2.3 seconds. With 8 processes it takes 0.69 seconds, a 3.4× speedup. That's a real gain, but not the ideal 8×.

The bar chart shows why. Blue is computation and amber is communication. Computation shrinks as we add processes, but the amber part grows from almost nothing to about 17% of the time. On one laptop, sending a row is just a memory copy that takes microseconds, so most of that amber is actually waiting. This CPU has 2 fast cores and 8 slower ones, and all processes share one memory bus. So the fast processes wait for the slow ones at every exchange."

## 7. How the two-laptop run worked (1 min 15 s)

**SCREEN:** "Two-laptop setup" section. Point at the three steps and the command, then at the problem cards.

**SAY:**
"Next we ran the exact same program on two laptops connected over Wi-Fi. The code didn't change at all. Microsoft MPI started the processes on the second laptop through its helper service, smpd, and any border row between the two laptops travelled over the network instead of through memory.

With 8 processes, ranks 0 to 3 ran on the first laptop and ranks 4 to 7 on the second. Neighbouring strips sit on the same machine, so only two borders cross the network: between rank 3 and rank 4, and between rank 7 and rank 0, because the board wraps around.

Getting this working took some debugging, and we hit three problems. First, 'Access is denied': the laptops used different Windows accounts, so we created the same local account on both. Second, 'failed to set work directory': mpiexec tried to start the remote processes in a folder that only exists on the first laptop, so we pointed it at C:\gol\bin, which exists on both. Third, the processes started and then hung forever. The first laptop also has VirtualBox and WSL network adapters, and MPI told the second laptop to connect to one of those addresses. Setting MPICH_NETMASK limits MPI to the Wi-Fi network, and then it worked. And the output confirmed it: 2 hosts, and the same checksum as the serial program."

## 8. Two-laptop findings (1 min 30 s)

**SCREEN:** Scroll down to the "Two laptops" section. Point at the bar chart, then at each of the four finding cards.

**SAY:**
"Over Wi-Fi, the 4096 board with 8 processes took about 9 seconds, instead of 1.1 seconds on one laptop. That's about 8 times slower, and 93% of the time was spent communicating. We found four things.

**One:** the computation still splits perfectly. The slowest process's compute time halves every time we double the processes: 2.8, 1.4, 0.7 seconds. The algorithm works. The network is what slows it down.

**Two:** the cost is waiting, not data volume. Each step waits 30 to 65 milliseconds for border rows, whether a row is 1,000 or 4,000 cells. That's far less data than Wi-Fi can carry, so the time goes into the delay per message, called latency. That delay is about 10 times the ping time between the laptops, because every message passes through MPI, TCP and the Wi-Fi driver.

**Three:** non-blocking mode helps much more over Wi-Fi. With 2 processes it was 37% faster than blocking: 9.1 seconds instead of 14.5. On one laptop the two modes were almost equal. Blocking sends the two border rows one after the other and waits for the network twice per step. Non-blocking starts both at once and waits once.

**Four:** the slowest laptop sets the pace. The second laptop computed about 1.9 times slower than ours, and every step has to wait for it."

## 9. Weak scaling (1 min)

**SCREEN:** "Weak scaling" section. Point at the three big numbers, then the graph.

**SAY:**
"So far we kept the board fixed and added processes. That's called strong scaling. We also tested weak scaling: we grow the board with the number of processes, so each process always gets about a million cells. If parallelism were free, the run time would stay flat.

On one laptop, weak efficiency at 8 processes was 28 to 43%. Interestingly, communication isn't the main reason. Each process does the same work, but its compute time roughly doubles, because eight processes share one memory bus and the CPU's slower efficiency cores.

On two laptops, compute stayed steady, but communication jumped from under a millisecond to between 7 and 17 seconds, so weak efficiency fell to about 1%. You can see it on the graph: the two-laptop lines shoot up on the left and drop to the bottom on the right."

## 10. When would the network pay off? (45 s)

**SCREEN:** "When the network pays off" section. Click "Wi-Fi, from ping", then "Wi-Fi, measured". Then drag the board-size slider up to 16384.

**SAY:**
"Before the run, we modelled the network using the ping time, about 3 milliseconds. That predicted a speedup of 1.4×. Reality was 0.22×. When we set the model to the latency we actually measured, about 20 ms per message, it predicts 0.28×, close to our measurement. The rest of the gap is the second laptop being slower.

The model also tells us when two laptops would pay off. Each process needs much more computation for every message it sends. The model predicts that above roughly 8,300 by 8,300 cells, 8 networked processes beat a single process. We haven't measured that: it's a prediction from our data."

## 11. All results in one view (45 s)

**SCREEN:** "Graphs" section. Click the speedup graph to enlarge it, close it, then point at the communication-share graph and the breakdown graph.

**SAY:**
"Finally, here are all our measurements together: the original laptop, our laptop alone, and both laptops over Wi-Fi.

In the speedup graph, both single laptops climb steadily, while the two-laptop lines drop below 1 as soon as the job spans both machines. The communication-share graph shows why: on one laptop communication grows slowly to between 11 and 39%, but over Wi-Fi it jumps straight to over 70%. And in the breakdown, the blue compute part shrinks in every setup, but on two laptops the orange communication part dominates."

## 12. Conclusion (30 s)

**SCREEN:** Footer, or back to the animation at the top.

**SAY:**
"To sum up: strip decomposition with ghost rows parallelises Game of Life correctly, with identical results on one or two machines. On one laptop we got up to 3.4× speedup. Across two laptops over Wi-Fi, communication latency dominated and made it about 8 times slower. Overlapping communication with computation helped noticeably. Parallel speedup depends not only on splitting the work, but on keeping enough computation per message to hide the cost of communication. Thank you."
