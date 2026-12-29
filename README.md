# profiling system noise on leonardo

## intro
Looking at system OS noise on the Leonardo cluster. Based on León et al; ["Breaking the System Noise Barrier at Exascale"](https://doi.org/10.1145/3712285.3759793); SC '25 [1].

based on the work from the paper, 2 tests were conducted :
1) FWQ ( fixed work quanta) on one node: every core times the same small piece of work over and over. Anything extra is noise. ( available at https://github.com/LLNL/system-noise) 
3) `allreduce/allreduce.cpp` on 1 to 64 nodes: times every 8 byte `MPI_Allreduce` on rank 0 ( since one late core delays everyone, clock can run on only one rank) 


Setup: dcgp nodes ( 112 cores; 8 numa regions); openmpi 4.1.6; one pinned rank per core. Either 112 ranks per node; or 104 with the last core of every numa region left free for the OS. 3 runs each ( 2 only on 64 nodes because I wanted to not burn compute hours for a little experiment ).[^1]

## 1. one node: fwq

![](plots/fig4a_fwq.png)

- mostly a flat band. The fuzz right above it is mainly the kernel timer; about 4 us per core every 1 ms.
-   if you take a fft of this data set, you will see peaks at every 1000 Hz which is the kernel timer tick and its multiples 
- all noise together costs about 0.7% of total runtime. virtually negligible on one node imo.
- rare big hits though: the top orange dot is 7 ms on work that takes 17 us. On this node core 27 got it in all 3 short runs; on another node I tested before the unlucky core changed every run.

## 2. allreduce: 1 to 64 nodes

![](plots/fig4b_allreduce_scaling.png)

first 200 000 calls of every run:

**112 ranks per node ( all cores)**

| nodes | median (us) | mean (us) | calls 100 us to 1 ms | calls over 1 ms |
|---|---|---|---|---|
| 1 | 4.0 | 4.3 | 0.006% | 0.002% |
| 2 | 13.2 | 14.5 | 0.018% | 0.005% |
| 4 | 15.7 | 15.7 | 0.028% | 0.008% |
| 8 | 19.9 | 21.1 | 0.075% | 0.022% |
| 16 | 24.9 | 28.2 | 0.196% | 0.054% |
| 32 | 28.7 | 62.3 | 9.9% | 0.180% |
| 64 | 34.3 | 84.6 | 12.9% | 0.439% |

**104 ranks per node ( 8 cores free)**

| nodes | median (us) | mean (us) | calls 100 us to 1 ms | calls over 1 ms |
|---|---|---|---|---|
| 1 | 4.0 | 4.2 | 0.002% | <0.001% |
| 2 | 10.1 | 11.0 | 0.005% | 0.002% |
| 4 | 11.5 | 13.2 | 0.011% | 0.004% |
| 8 | 19.3 | 19.3 | 0.032% | 0.011% |
| 16 | 22.6 | 23.3 | 0.076% | 0.028% |
| 32 | 30.6 | 60.0 | 9.4% | 0.114% |
| 64 | 34.4 | 77.0 | 12.3% | 0.275% |

- from 2 to 16 nodes the slow calls roughly double when the nodes double
- from 16 to 32 the mean more than doubles but the median only goes up by 15% ( 112) and 35% ( 104). So its mostly the slow calls that drag the average up. ( note here that for the 32 and 64 node runs; the node allocations I got were not consecutive nodes on the cluster. So there might be more other sources of noise( network transfers or just physical distance between nodes etc.) 
- free cores help a bit everywhere; but 104 also means fewer ranks; so not all of that is less noise.
- at 32 and 64 nodes; leaving cores free gives about a third fewer calls over 1 ms; so some of those are probably the OS. The ones between 100 us and 1 ms barely change; so I dont think those are.

### how much slower than ideal

How long do the 200 000 calls take in total; against how long they would take if nothing got delayed? A call counts as delayed if it takes more than 2x the median of its run. The ideal call is the average of all the others:

$$T_{real} = \sum_{i=1}^{n} t_i \qquad T_{ideal} = n \cdot \text{mean of all } t_i \le 2 \cdot t_{median}$$

$$\text{slowdown} = \frac{T_{real} - T_{ideal}}{T_{ideal}} \cdot 100$$

Example; 32 nodes with 112 ranks: 12.5 s instead of 6.0 s; so 6.5 s lost or 108% longer.

| nodes | ideal 112 (s) | real 112 (s) | lost 112 | ideal 104 (s) | real 104 (s) | lost 104 |
|---|---|---|---|---|---|---|
| 2 | 2.8 | 2.9 | +0.07 s ( 3%) | 2.2 | 2.2 | +0.03 s ( 1%) |
| 4 | 3.1 | 3.1 | +0.08 s ( 3%) | 2.6 | 2.6 | +0.06 s ( 2%) |
| 8 | 4.0 | 4.2 | +0.21 s ( 5%) | 3.8 | 3.9 | +0.10 s ( 3%) |
| 16 | 5.1 | 5.6 | +0.51 s ( 10%) | 4.4 | 4.7 | +0.22 s ( 5%) |
| 32 | 6.0 | 12.5 | +6.47 s ( 108%) | 6.3 | 12.0 | +5.70 s ( 91%) |
| 64 | 7.1 | 16.9 | +9.85 s ( 140%) | 7.1 | 15.4 | +8.29 s ( 117%) |

- on 8 and 16 nodes free cores cut the slowdown roughly in half. At 32 and 64 they only cut it by about a sixth.
- why 2x? On 16 to 64 nodes thats 50 to 70 us; right about where the big peak in the histogram below ends and the flat part starts. Nothing special about the number; 3x gives 102% and 130% on 32 and 64 nodes. Same story.
- small delays like the kernel timer are still inside the ideal; so the real slowdown is a bit higher than this.

### how long do the calls take

![](plots/fig4h_histogram.png)

Same calls as the tables; dashed lines are the 100 us and 1 ms limits. Both axes are log; so the stuff on the right is really rare.

- the big peak on the left is the normal calls.
- 32 and 64 nodes have a wide shelf from about 50 to 700 us that is not there on 16. The 2 layouts sit almost on top of each other there; so free cores dont help.
- after 1 ms the 104 line is mostly lower; so there they do help.

## 3. single calls

![](plots/fig4c_single_calls.png)

- 8 and 16 nodes: flat with spikes. Looks like OS noise.
- 32 and 64 nodes: same spikes plus wide humps; many slow calls in a row. not fully sure why more calls take more time( maybe network latency or having to transact messages through a different network controller? idk) 

## other notes 
OS noise up to 16 nodes; something else on top from 32. I dont know what it is; I suspect the network or MPI but have not proven it.

I also took an fft to see if the noise repeats:

![](plots/fig4e_spectrum.png)

- top: fwq on one node. Peaks at 1000 Hz and its multiples; thats the kernel timer.
- 32 and 64 nodes:Peaks at around 14 and 16 hertz. No idea what it is.
- 16 nodes only has small peaks; but they do repeat.

## references
[1] Edgar A. León, Joseph Glenski, Mark Stock, Kim McMahon, William Loewe, Clark Snyder, Larry Kaplan, Srinath Vadlamani, Timothy I. Mattox, Trent D'Hooge, Brian Behlendorf, Nathan Hanford, Ramesh Pankajakshan, and Matthew L. Leininger. 2025. Breaking the System Noise Barrier at Exascale. In *The International Conference for High Performance Computing, Networking, Storage and Analysis (SC '25)*, November 16–21, 2025, St Louis, MO, USA. ACM, New York, NY, USA, 26 pages. https://doi.org/10.1145/3712285.3759793

[^1]: Claude was used to generate plots and analyze data.
