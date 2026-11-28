# Identifiability and hop erasures in the FSK draft

These are finite theoretical calculations with noiseless observations and known erasure locations. The native check calls the existing 10-bit experimental placement generator and enumerates all 1,024 messages. Its statistic counts distinct surviving position sequences. For uniform payloads the best possible noiseless probability of correct decoding is this count divided by 1,024. Oracles supply timing, frequency and perfect tone labels.

## Fixed cases

- For each supported power-of-two alphabet from 2 through 256 at the draft's minimum repeat count, calculate expected distinct position sequences for one uniformly distributed byte, averaging uniform independent balanced maps exactly. Evaluate the 24-bit message-pair calculation at 16 positions for the whole 64-tone block and for six perfectly received tones on either three or six symbols.
- With independent unusable hops of probability 1/2, evaluate the exact probability of losing over 77% at 32, 33 and 34 hops. At 32 hops compare stationary symmetric two-state loss with mean bad runs of 2, 4, 10 and 50 hops. Validate the 2-hop result against the binomial sum.
- For the existing C++ generator, use 16 positions, two repeats, 64 tones and seeds 1 through 4. Per seed check the full block, every contiguous nonwrapping run of 16, 28 and 31 erased two-tone hops, and two surviving positions from the same or different symbols. Enumerate all messages for each footprint and retain the range of distinct counts. Use the first symbol's two tones or the first tone of each of symbols 0 and 1 for the last comparison.

After the initial enumeration found full identifiability for the 28-hop contiguous outages, extend the same four fixtures to every one of the 523,776 unordered message pairs. Record the smallest number of differing hops and the shortest contiguous interval containing all differing hops across any pair. These two exact distances determine the respective boundaries for arbitrary and contiguous erasures. Keep the same geometries, seeds and oracle.

Every listed case runs once. These exact distributions and enumerations have no Monte Carlo error bars. The four generator seeds test the implementation on fixed fixtures and support no inference about the frequency of bad seeds.

From this directory, run

```sh
python3 finite_code.py
g++ -O2 -std=c++20 -fopenmp fixed_schedule.cpp -o /tmp/matrix-fixed-schedule
/tmp/matrix-fixed-schedule
```

Compare stdout with [theory.txt](theory.txt) and [fixed_schedule.txt](fixed_schedule.txt). The [research note](../../../_ref/algorithms-matrixModem/fsk-code-identifiability.md) explains the decision and its limits.

## Short HF hop check

Model the 0.4 s HF calendar with two 160 ms tones per hop. One copy of each of 32 labels fills 16 hops in 6.40 s. Two copies fill 32 hops in 12.80 s. Use the existing generator at 256 positions with seeds 1 through 4 for each copy count. Each tone's byte-to-position map is injective. Relabeling those 256 positions into the 352-position HF grid preserves equality of labels and therefore the measured distances.

The check requires all 1,024 full words to remain distinct for each schedule. It also enumerates all 523,776 unordered word pairs for each schedule to find the minimum number of differing hops and the minimum contiguous span that contains all differences of a pair. The fixtures use known timing and frequency, perfect surviving position labels and known erasures. The test covers codeword identifiability and leaves noisy receiver sensitivity and hop dynamics to receiver trials.

```sh
/tmp/matrix-fixed-schedule --short-hop-checks
```

All eight fixtures retained 1,024 distinct words before erasure. The distance pairs below give the minimum differing hops and minimum containing span, respectively.

| Copies per label | Seed 1 | Seed 2 | Seed 3 | Seed 4 |
| ---: | ---: | ---: | ---: | ---: |
| 1 | 16 / 16 | 16 / 16 | 15 / 15 | 16 / 16 |
| 2 | 31 / 32 | 31 / 32 | 32 / 32 | 32 / 32 |

Across the four one-copy fixtures, any 14 erased hops preserve word identifiability. Across the four two-copy fixtures, any 30 erased hops or a single burst of 31 erased hops preserve it. These bounds assume exact position labels for all retained tones. They quantify the structural trade-off between the two airtimes on these schedules.

## Interleaving example

The [hop interleaving figure](hop-interleaving.svg) shows the seed-2 schedule. It uses the 16-position, two-copy fixture above, with two successive tone slots grouped as each modeled hop. Each row links the two copies of one coded symbol. The copies are spaced 1 to 29 hop starts apart. The fixed mask erases hops 8 through 23, inclusive.

| Copies retained per coded symbol | Coded symbols |
| ---: | ---: |
| 0 | 7 |
| 1 | 18 |
| 2 | 7 |

All 1,024 ten-bit words still produce distinct sequences across the 32 retained tone slots. This checks identifiability given known erasures and exact position observations. Sensitivity and thresholds depend on the receiver's noisy decisions, including cases where contaminated observations retain weight.

After compiling from this directory with the command above, export the exact schedule and render the figure.

```sh
/tmp/matrix-fixed-schedule --interleaving-example > /tmp/matrix-interleaving-example.csv
python3 plot_hop_interleaving.py hop-interleaving.svg < /tmp/matrix-interleaving-example.csv
```
