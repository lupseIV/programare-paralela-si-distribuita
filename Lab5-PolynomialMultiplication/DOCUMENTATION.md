# Lab 5 – Parallel polynomial multiplication (regular O(n²) and Karatsuba)

## Problem

Multiply two polynomials `A(x) = Σ aᵢ xⁱ` (n coefficients) and `B(x) = Σ bⱼ xʲ` (m coefficients).
The product `C = A · B` has `n + m − 1` coefficients, where `c_k = Σ_{i+j=k} aᵢ · bⱼ`.

Four variants are implemented and compared:

| Variant | Complexity | Parallelism |
|---|---|---|
| `naive-seq` | O(n·m) | – |
| `naive-par` | O(n·m) | the coefficients of C are split among `k` threads |
| `karatsuba-seq` | O(n^log₂3) ≈ O(n^1.585) | – |
| `karatsuba-par` | O(n^1.585) | the 3 sub-products run in parallel in the top `d` levels of the recursion |

**Bonus:** the same four variants for big (arbitrary-size) natural numbers.

Coefficients are 64-bit signed integers (`Coeff = std::int64_t`); a polynomial is a
`std::vector<Coeff>` where `p[i]` is the coefficient of `xⁱ`.

## Implementation

| File | Contents |
|---|---|
| `src/Polynomial.h` | `Coeff`, `Poly`, `toString` (e.g. `12x^5 + 11x^4 - 2x - 1`). |
| `src/Multiplication.h/.cpp` | The four algorithms, `defaultParallelConfig()`, and `multiply(algorithm, a, b, config)`. |
| `src/BigNumber.h/.cpp` | Bonus: big natural numbers on top of the polynomial product. |
| `main.cpp` | Benchmark (default), `--demo`, `--test`. |

### Usage

```
Lab5_PolynomialMultiplication              # benchmark, 3 runs per configuration -> results.csv
Lab5_PolynomialMultiplication --runs 5     # benchmark, 5 runs per configuration
Lab5_PolynomialMultiplication --demo       # small polynomial + big-number example, all 4 variants
Lab5_PolynomialMultiplication --test       # correctness tests
```

`--demo` output:

```
A(x)     = 3x^2 + 2x + 1
B(x)     = 4x^3 + x^2 - 1
naive-seq      A*B = 12x^5 + 11x^4 + 6x^3 - 2x^2 - 2x - 1
naive-par      A*B = 12x^5 + 11x^4 + 6x^3 - 2x^2 - 2x - 1
karatsuba-seq  A*B = 12x^5 + 11x^4 + 6x^3 - 2x^2 - 2x - 1
karatsuba-par  A*B = 12x^5 + 11x^4 + 6x^3 - 2x^2 - 2x - 1

x     = 12345678901234567890
y     = 98765432109876543210
naive-seq      x*y = 1219326311370217952237463801111263526900
...            (same for all 4)
expected       1219326311370217952237463801111263526900
```

`--test` runs 200 random polynomial pairs (sizes 1–700, equal and unequal lengths, below and above
the Karatsuba threshold, 1–17 threads, depth 0–4), `(10^k − 1)²` for big numbers (known result
`9…98 0…01`), and 30 random big-number pairs with `x·1 = x`, `x·0 = 0`. Every variant must give
exactly the result of `naive-seq`.

## The algorithms

### 1. Regular O(n²) algorithm

```
c = [0] * (n + m - 1)
for i in 0..n-1:
    for j in 0..m-1:
        c[i + j] += a[i] * b[j]
```

The loop order (i outside, j inside) makes the inner loop walk through `b` and `c` sequentially, so
it is cache-friendly and the compiler vectorizes it. In the code the loop is written as
`accumulateRange(a, b, c, kBegin, kEnd)`, which adds only the products that land in
`c[kBegin, kEnd)`: for each `i` the inner `j` is limited to `[kBegin − i, kEnd − i) ∩ [0, m)`.
The sequential version calls it with the whole range `[0, n + m − 1)`.

### 2. Regular algorithm – parallel

The **coefficients of C** are split into `k` contiguous ranges, one per thread; thread `t` calls
`accumulateRange` for its range `[cut_t, cut_{t+1})`.

Splitting C into equal-length ranges would be unbalanced: `c_k` has `min(k, n−1) − max(0, k−m+1) + 1`
terms, i.e. 1 term at both ends and `min(n, m)` terms in the middle (a "triangle"). With 4 threads
and n = m, equal-length ranges would give the two middle threads 3/8 of the work each and the outer
ones 1/8 each. Instead the cuts are placed where the running number of products reaches
`total · t / k` (`total = n·m`), so every thread does ≈ n·m/k multiplications.

Splitting by output (not by rows of A) is what makes it lock-free: if threads took different `i`'s,
two threads would add into the same `c[i + j]` and would need a mutex/atomics or private copies of C
plus a final reduction.

### 3. Karatsuba

Split both operands (padded to the same length n) at `m = ⌊n/2⌋`:

```
A = A0 + A1·x^m        B = B0 + B1·x^m

z0 = A0 · B0
z2 = A1 · B1
z1 = (A0 + A1) · (B0 + B1) − z0 − z2         (= A0·B1 + A1·B0)

A · B = z0 + z1·x^m + z2·x^2m
```

Only **3** recursive products of half size instead of 4, so `T(n) = 3·T(n/2) + O(n)`, which gives
`O(n^log₂3) ≈ O(n^1.585)`. The additions/subtractions and the final combination are O(n).
For `n ≤ 32` (`kKaratsubaThreshold`) the recursion stops and the regular algorithm is used: for
small sizes the extra additions and allocations of Karatsuba cost more than the multiplications they
save.

Operands of different lengths are padded with zeros to the longer length, and the result is cut back
to `n + m − 1` coefficients. Since A1 is the longer half (`n − m ≥ m`), `A0 + A1` has length `n − m`
and all three recursive calls get operands of equal lengths.

### 4. Karatsuba – parallel

The three products `z0`, `z1`, `z2` are independent, so they can be computed at the same time. In the
top `d` levels of the recursion (`parallelDepth`):

```cpp
auto f0 = std::async(std::launch::async, karatsuba, a0, b0, depth - 1);  // new thread
auto f2 = std::async(std::launch::async, karatsuba, a1, b1, depth - 1);  // new thread
z1 = karatsuba(sa, sb, depth - 1);                                       // this thread
z0 = f0.get();
z2 = f2.get();
```

Below depth `d` the recursion is sequential. Level `d` has `3^d` independent tasks running at the
same time and `3^d − 1` threads are created in total. The default `d` is the smallest one with
`3^d ≥` the number of hardware threads (12 here → `d = 3`, 27 tasks). Using more tasks than cores
also helps balance: the `z1` tasks are slightly larger (size `n − m` vs `m`) and the threads do not
all finish at the same moment.

The recursion is not parallelized all the way down: a thread for a 32-coefficient product would cost
far more than the product itself.

## Synchronization

**naive-par.** No locks and no atomics.
* `a` and `b` are only read.
* Each thread writes only the coefficients `c[cut_t, cut_{t+1})`, and the ranges are disjoint, so no
  element of C is written by two threads (and there is no reduction step).
* The only synchronization is `std::thread::join()`: the main thread waits for all workers, and
  `join` also guarantees that their writes to C are visible to the main thread afterwards
  (happens-before).
* False sharing only happens at the boundary between two ranges (one 64-byte cache line out of the
  whole range), so it is negligible.

**karatsuba-par.** No locks and no shared mutable data.
* Each task reads its own input halves (spans into the parent's vectors, which are not modified while
  the children are running) and **returns a new vector**; it never writes into memory that another
  task uses.
* `std::async(std::launch::async, …)` starts the task on a new thread and returns a `std::future`.
  `future::get()` is the synchronization point: it blocks until the task has finished, transfers the
  result vector to the parent, and (like `join`) makes all of the child's writes visible to the
  parent. It also forwards any exception thrown in the child.
* The parent combines `z0`, `z1`, `z2` only after both `get()` calls return, so the combination step
  needs no locking either. Since every `std::async` future is consumed with `get()`, no thread is
  left running at the end.
* It is a fork–join tree: a parent waits only for its own children, so there can be no deadlock.

**Big numbers.** Same as above (they call the same functions); the carry propagation runs afterwards
in the calling thread.

## Bonus: big numbers

`BigNumber` stores a natural number as base-10⁴ limbs, least significant first:
`N = limb₀ + limb₁·10⁴ + limb₂·10⁸ + …`, i.e. the value at `x = 10⁴` of a polynomial whose
coefficients are the limbs. So:

1. `x · y` = multiply the two limb polynomials with any of the 4 algorithms (same code, unchanged);
2. **normalize**: one pass from the least significant limb carries the excess into the next limb
   (`limb = carry % 10⁴`, `carry /= 10⁴`), then leading zero limbs are removed.

Base 10⁴ was chosen so that nothing can overflow: a limb product is `< 10⁸`, a coefficient of the
product sums at most `min(n, m)` such products (< 10¹⁴ for 10⁶ limbs), and Karatsuba's
`(A0 + A1)` sums at most double per level, which still stays far below 2⁶³ for the sizes used. It
also makes decimal parsing/printing trivial (4 decimal digits per limb).

The carry pass is O(n) and inherently sequential (each limb needs the carry from the previous one).
It is not parallelized: it is a negligible part of the time compared with the product.

## Performance measurements

**Machine:** AMD Ryzen 5 3600XT (6 cores / 12 hardware threads, 512 KB L2 per core, 32 MB L3),
Windows 11, MinGW g++ 15.2 (CLion bundled), Release build (`-O3`).
**Method:** random coefficients in [−100, 100] (random decimal digits for big numbers), both operands
of the same size `n`; 3 runs per configuration; wall-clock time including thread creation; the
tables show the **minimum** in ms (averages are in `results.csv`). Every result was compared with
`naive-seq` (or `karatsuba-seq` in the scaling tables): **all 48 configurations were correct.**
Default parallel settings: `naive-par` 12 threads, `karatsuba-par` depth 3.

### The 4 variants – polynomials

| n | naive-seq | naive-par | karatsuba-seq | karatsuba-par |
|---|---|---|---|---|
| 1 000 | 0.38 | 0.71 | **0.22** | 1.65 |
| 5 000 | 9.93 | 2.34 | 2.44 | **1.79** |
| 20 000 | 159.8 | 33.8 | 20.2 | **5.58** |
| 50 000 | 1 025 | 165.0 | 76.8 | **17.9** |
| 100 000 | 4 084 | 650.0 | 230.3 | **45.5** |

Speedups at n = 100 000:

| comparison | speedup |
|---|---|
| naive-par vs naive-seq (parallelism, same algorithm) | 6.3× |
| karatsuba-par vs karatsuba-seq (parallelism, same algorithm) | 5.1× |
| karatsuba-seq vs naive-seq (algorithm, both sequential) | 17.7× |
| karatsuba-par vs naive-seq (both together) | **90×** |

### naive-par – number of threads (n = 50 000)

| threads | 1 | 2 | 4 | 6 | 8 | 12 | 16 | 24 | 48 |
|---|---|---|---|---|---|---|---|---|---|
| ms | 994 | 540 | 283 | 224 | 191 | **162** | 179 | 176 | 182 |
| speedup | 1.0 | 1.8 | 3.5 | 4.4 | 5.2 | **6.1** | 5.6 | 5.7 | 5.5 |

### karatsuba-par – parallel depth (n = 50 000)

| depth d | 0 | 1 | 2 | 3 | 4 | 5 | 6 |
|---|---|---|---|---|---|---|---|
| parallel tasks (3^d) | 1 | 3 | 9 | 27 | 81 | 243 | 729 |
| threads created (3^d − 1) | 0 | 2 | 8 | 26 | 80 | 242 | 728 |
| ms | 85.4 | 30.2 | 16.9 | **16.2** | 17.3 | 23.9 | 54.6 |
| speedup | 1.0 | 2.8 | 5.0 | **5.3** | 4.9 | 3.6 | 1.6 |

### Bonus – big numbers (n = decimal digits of each operand)

| digits | limbs | naive-seq | naive-par | karatsuba-seq | karatsuba-par |
|---|---|---|---|---|---|
| 10 000 | 2 500 | 2.64 | 1.18 | **0.73** | 1.63 |
| 100 000 | 25 000 | 251.0 | 40.5 | 25.3 | **6.15** |
| 400 000 | 100 000 | 4 082 | 649.2 | 226.8 | **44.8** |

The big-number times are practically the times of the polynomial product with the same number of
limbs (100 000 limbs: 4 082 vs 4 084 ms naive, 44.8 vs 45.5 ms karatsuba-par), so the carry pass and
the conversion are indeed negligible.

## Observations

### 1. The algorithm matters more than the threads
Karatsuba wins by an increasing margin as n grows: going from 50 000 to 100 000 coefficients
multiplies the naive time by ≈ 4.0 (n²) and the Karatsuba time by ≈ 3.0 (n^1.585). At n = 100 000
sequential Karatsuba is already 17.7× faster than the naive algorithm, which is more than 12 threads
can give the naive algorithm (6.3×). The two improvements multiply: karatsuba-par is 90× faster than
naive-seq.

### 2. Small sizes: thread creation dominates
At n = 1 000 the whole sequential product takes 0.2–0.4 ms. `naive-par` (12 threads) is 2× slower
than `naive-seq`, and `karatsuba-par` (26 threads) is 7× slower than `karatsuba-seq`: ≈ 1.4 ms for 26
threads, i.e. **≈ 55 µs to create and join one thread** on Windows. Parallelism starts to pay off
around n = 5 000 for both algorithms. For the same reason, depth 6 (728 threads) is 3× slower than
depth 3 even at n = 50 000.

### 3. Scaling of naive-par
Almost linear up to 4 threads (3.5×), then it flattens: 6 threads (= physical cores) give 4.4×,
12 threads (= hardware threads, SMT) 6.1×. SMT helps here (+40 % from 6 to 12): while one hardware
thread waits for its load/store of `c` and `b` from cache, the other can use the core's multiply
units. Above 12 threads there is no gain, only scheduling overhead. With one thread, naive-par is as
fast as naive-seq (994 vs 1 025 ms), which confirms that the load-balanced split adds no overhead.

### 4. Scaling of karatsuba-par
Depth 1 gives 2.8× with 3 tasks (close to the ideal 3×: the `z1` task is a little larger and the
final combination is sequential). Depth 2–3 reach 5.0–5.3×, i.e. about the number of physical cores.
It stays below naive-par's 6.1× because Karatsuba does relatively more memory work per multiplication
(it allocates and adds vectors at every level) and the sequential O(n) combination steps at the top
levels (the last one runs over all 2n coefficients in one thread) are a larger fraction of a shorter
total time. Depth 3 (27 tasks for 12 hardware threads) is the best: enough tasks to keep all threads
busy even when they finish at different times, few enough that thread creation is negligible.

### Conclusions
* For large inputs **Karatsuba + parallelism** is by far the best (90× over the naive sequential
  algorithm at n = 100 000); for small inputs (n ≲ 1 000) the **sequential Karatsuba** is best and
  for very small ones the plain O(n²) loop (hence the threshold of 32).
* Both parallel versions need no locks: the naive one because each thread owns a disjoint range of
  the result, Karatsuba because each task returns its own result through a future.
* The useful amount of parallelism is about the number of hardware threads (12 threads, or 3^d ≈ 12–27
  tasks); beyond that, only thread-creation and scheduling overhead is added.
* Big-number multiplication is polynomial multiplication plus an O(n) carry pass, so it behaves
  exactly the same.
