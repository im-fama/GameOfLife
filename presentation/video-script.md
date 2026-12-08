# Video script: Parallel Game of Life with MPI

About 6 minutes. **SCREEN** says what to show; **SAY** is roughly what to say. Don't read it word for word: use it as a guide and say it in your own way. Split the parts between team members however you like.

Before recording: open `presentation/parallel-game-of-life.html` in a browser, full screen. The left and right arrow keys move between sections.

---

## 1. What is the Game of Life? (45 s)

**SCREEN:** The animation at the top of the page, then the "What is the Game of Life?" section with the three rule cards.

**SAY:**
"So, our project is Conway's Game of Life. If you haven't seen it before, it's basically a big grid, and every square is a cell that's either alive or dead.

Every step, each cell looks at its 8 neighbours and follows two rules. If it's alive and has 2 or 3 live neighbours, it survives. Any fewer and it dies of loneliness, any more and it dies of overcrowding. And if a dead cell has exactly 3 live neighbours, it comes to life.

That's it, just two rules. But you get these really interesting patterns, like these little gliders that actually walk across the board on their own."

## 2. What did we want to find out? (30 s)

**SCREEN:** Scroll down to "What we wanted to find out" and point at the two question cards.

**SAY:**
"Now, the nice thing about the Game of Life is that every cell only depends on the previous step. So in theory you can update all of them at the same time. That makes it a perfect problem to split across multiple processors.

So we wanted to answer two questions. First, how much faster does it actually get when we add more processors? And second, how much time do we lose because those processors have to talk to each other?"

## 3. How we split the work (1 min 15 s)

**SCREEN:** The animation, switching between 1, 2, 4 and 8 processes. Then the "How we split it" diagram, then the "One step" section.

**SAY:**
"We wrote it in C with MPI. The idea is pretty simple: we cut the board into horizontal strips and give one strip to each process. Every colour you see here is a different process, and it only ever updates its own strip.

But here's the catch. A cell right at the edge of a strip needs to know about its neighbours in the next strip, and that strip belongs to someone else. So each process keeps one extra row above and below its strip. We call these ghost rows. Every single step, each process sends its top row to the process above, sends its bottom row to the process below, and gets theirs back to fill its ghost rows. You can see those rows flashing as they get swapped.

We did this two ways. The first uses MPI_Sendrecv, which is blocking: the process waits until both ghost rows have arrived, and only then computes. The second uses MPI_Isend and MPI_Irecv, which are non-blocking. It starts sending, gets on with computing the middle of its strip, which doesn't need the ghost rows anyway, and only finishes the edges once the rows arrive. So it's doing useful work instead of just sitting there waiting.

And one important thing: we checked that the parallel version gives exactly the same board as the single-processor version. We compared the number of live cells and a checksum of the whole board in 65 different tests, and they matched every time."

## 4. Results on one laptop (1 min)

**SCREEN:** "One laptop" section. Point at the speedup chart, then the bar chart.

**SAY:**
"Okay, so the results. First, everything on one laptop. On our biggest board, 4096 by 4096, that's about 16.7 million cells, the normal version took about 2.3 seconds. With 8 processes it took 0.69 seconds. So about 3.4 times faster, which is a pretty good result.

But why not 8 times faster, if we have 8 processes? This bar chart explains it. Blue is the time spent computing, and the amber part is communication. As we add processes, communication grows from basically nothing to about 17% of the time.

And on a single laptop, sending a row is just copying memory, which takes microseconds. So most of that amber is actually waiting. Our laptop has only 2 fast cores and 8 slower ones, and they all share the same memory. So at every row swap, the fast processes end up waiting for the slow ones."

## 5. Results on two laptops (1 min)

**SCREEN:** "Two laptops" section. Point at the bar chart.

**SAY:**
"Then we tried the real thing: the exact same program running on two laptops connected over Wi-Fi. We didn't change the code at all. MPI just started 4 processes on each laptop, and the rows between the two laptops now had to go over the network.

And honestly, it got a lot slower. The same 4096 board with 8 processes took about 9 seconds, compared to 1.1 seconds on one laptop. So roughly 8 times slower, and 93% of that time was spent communicating.

The interesting part is that the computing itself still split perfectly. The slowest process's compute time went from 2.6 to 1.3 to 0.7 seconds as we doubled the processes. So the algorithm is fine. It's the network that's slowing everything down. Each step, the processes were waiting somewhere between 30 and 65 milliseconds just for their ghost rows to arrive.

This is also where the non-blocking version really helped. With 2 processes, it was 37% faster than the blocking one: 9.1 seconds instead of 14.5. On one laptop, the two versions were almost the same, because there was hardly any waiting to hide."

## 6. So when would two laptops actually pay off? (1 min)

**SCREEN:** "When would two laptops pay off?" section. Click "Wi-Fi, from ping", then "Wi-Fi, measured". Then slowly drag the board-size slider up to 16384.

**SAY:**
"So the obvious question is: is using two laptops ever worth it? We built a simple model to figure that out.

Before the experiment, we guessed the network delay from the ping time between the laptops, which was about 3 milliseconds per message. With that, the model predicted a 1.4 times speedup. But the real result was 0.22, so a lot slower. When we looked at what we actually measured, each message was taking about 20 milliseconds, around 10 times the ping. That's because a message doesn't just cross the Wi-Fi. It goes through MPI, TCP and the Wi-Fi driver on both sides. With 20 milliseconds plugged in, the model predicts 0.28, which is pretty close to what we got. The rest of the gap is the second laptop being a bit slower than ours.

Now here's the useful part. Watch what happens as we make the board bigger. If you double the width of the board, there's 4 times as much computing to do, but each process still only sends 2 rows per step, and the network delay stays the same. So the bigger the board, the more work there is to make each message worth it.

According to the model, once the board is bigger than about 8,300 by 8,300 cells, 8 processes on two laptops would actually beat a single process. We haven't measured that ourselves, so it's a prediction, but it's based on our real measurements."

## 7. Wrapping up (30 s)

**SCREEN:** Back to the animation at the top.

**SAY:**
"So to wrap up: splitting the Game of Life into strips with ghost rows works, and it gives exactly the right answer, whether it's on one process, eight processes, or two laptops. On one laptop we got about 3.4 times faster. Over Wi-Fi, the communication cost was bigger than the time we saved, at least for the board sizes we tried.

So the big lesson for us was this: parallel computing only pays off when each processor has enough work to make up for the cost of talking to the others. Thanks for watching!"
