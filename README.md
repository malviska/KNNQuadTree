# KNNQuadTree

[![CI](https://github.com/malviska/KNNQuadTree/actions/workflows/ci.yml/badge.svg)](https://github.com/malviska/KNNQuadTree/actions/workflows/ci.yml)

A k-nearest-neighbor search engine in C11, built on a point quadtree. It
indexes an address base and answers "which *k* active charging points are
closest to here?" while points are switched on and off, with no
dependencies beyond libc.

At 1 million points a 10-nearest query takes **~4.7 µs**, about **300×
faster** than a linear scan, and the results are identical to a brute-force
scan on every test and benchmark query.

- **Branch-and-bound search** that visits the nearest subtrees first and
  skips any subtree whose region is farther away than the current k-th best.
- **Live filtering**: points can be deactivated and reactivated without
  rebuilding the tree.
- **Robust on hostile input**: duplicate points, shared coordinates and
  sorted input are all handled. Insert and search are iterative, so even a
  degenerate tree cannot overflow the stack.
- **Allocation-free hot path**: the top-k set is a bounded max-heap in a
  caller-provided buffer.
- **Tested differentially** against brute force, under AddressSanitizer and
  UndefinedBehaviorSanitizer.

## Benchmark

`make bench`: k = 10, points spread over a 20 km × 20 km area, queries
placed near the data. AMD Ryzen 5 8500G, GCC 16, `-O2`.

| layout    |    points | build    | tree height | tree query | brute force | speedup |
|-----------|----------:|---------:|------------:|-----------:|------------:|--------:|
| uniform   |    10,000 |   1.4 ms |          22 |     2.2 µs |     15.8 µs |      7× |
| uniform   |   100,000 |  14.0 ms |          23 |     2.5 µs |      143 µs |     57× |
| uniform   | 1,000,000 |   258 ms |          29 |     4.7 µs |    1,424 µs |    302× |
| clustered |    10,000 |   1.0 ms |          19 |     2.0 µs |     15.5 µs |      8× |
| clustered |   100,000 |  13.5 ms |          21 |     2.4 µs |      142 µs |     60× |
| clustered | 1,000,000 |   257 ms |          28 |     4.6 µs |    1,437 µs |    315× |

From 10k to 1M points, query time grows about 2× while a linear scan grows
100×. Both searches share the same heap code, so the gap is the index alone.
"Clustered" uses Gaussian clusters, the way addresses pack into
neighborhoods.

## How it works

### The tree

A point quadtree (Finkel & Bentley, 1974) stores one point per node. Each
node splits the plane into four quadrants around its point:

```
              y
              ▲
        NW    │    NE         east:  x >= node.x
              │               north: y >= node.y
     ─────────●─────────▶ x
              │ node
        SW    │    SE
```

Ties go **east and north**, so every point, including exact duplicates and
points on a node's split lines, has exactly one place in the tree.

Nodes live in one contiguous array and refer to children by index (56 bytes
per point), which keeps the structure compact and cache friendly. A point
quadtree's shape depends on insertion order, and sorted input turns it into a
chain. `qtBuild` therefore inserts points in a seeded random order, giving an
expected depth of O(log n) whatever order the input arrives in (height 29 at
1M points in the benchmark).

### The search

`qtKNN` runs a depth-first branch-and-bound search with an explicit stack:

1. Keep the best *k* candidates seen so far in a bounded max-heap, with the
   worst at the top.
2. A subtree's region is the intersection of the half-planes on the path
   from the root, which is an axis-aligned rectangle. For each child, compute
   the distance from the query to that rectangle. No point in the child can
   be closer than this.
3. Push children farthest first, so the nearest child is searched next and
   the heap fills with good candidates early.
4. Skip any subtree whose rectangle is farther away than the current k-th
   best. Re-check when it is popped, because the k-th best keeps improving.

Distances are compared squared, and only the final results are passed
through `sqrt`. Candidates are ordered by `(distance, id)`, so ties are
deterministic and the output matches a brute-force scan exactly.

Inactive points stay in the tree. A filter callback keeps them out of the
results, so toggling a point costs O(1) with no restructuring.

### Complexity

| operation | cost |
|---|---|
| build (`qtBuild`) | O(n log n) expected |
| insert (`qtInsert`) | O(depth) |
| k-NN query | O(log n + k) in practice on spread-out data; O(n) worst case |
| memory | 56 bytes per point + k results per query |

## Build, test and run

Requires a C11 compiler and `make`. Tests use GCC or Clang sanitizers.

```sh
make            # builds bin/knn
make test       # unit + end-to-end tests under ASan/UBSan
make bench      # the benchmark above
make gen        # builds the synthetic data generator
```

Try it on generated data:

```sh
make gen
./bin/gen 500000 20000 city      # writes city.base and city.ev
./bin/knn -b city.base -e city.ev
```

500k addresses and 20k events run in about half a second end to end,
including parsing and building the tree.

### Input

The **address base** starts with a record count, followed by one
`;`-separated record per line (the layout of Belo Horizonte's open address
dataset):

```
id;street_id;street_type;street_name;number;neighborhood;region;zip;x;y
```

The **events file** starts with an event count, followed by one event per
line:

| event | meaning |
|---|---|
| `C <x> <y> <k>` | print the *k* active points nearest to (x, y) |
| `A <id>` | activate a charging point |
| `D <id>` | deactivate a charging point |

Every point starts active. Malformed records, duplicate ids and invalid
events are reported on stderr with their line number and skipped.

### Output

Each event is echoed, followed by its result:

```
C 0 1 3
RUA ROOT, 1, CENTRO, CENTRO-SUL, 30000001 (1.000)
PCA DUPLICATE OF ROOT, 5, CENTRO, CENTRO-SUL, 30000005 (1.000)
RUA DIAGONAL, 3, CENTRO, CENTRO-SUL, 30000003 (3.606)
D B
Charging point B deactivated.
```

## Using it as a library

The quadtree has no dependency on the address code:

```c
#include "quadtree.h"

qt_point_t pts[] = {{0, 0, 0}, {3, 4, 1}, {10, 10, 2}};
quadtree_t *qt = qtBuild(pts, 3, /* seed */ 1);

qt_result_t out[2];
size_t n = qtKNN(qt, 1, 1, 2, NULL, NULL, out);  /* NULL filter: accept all */
for (size_t i = 0; i < n; i++)
  printf("item %ld at %.3f\n", out[i].item, out[i].distance);

qtDestroy(qt);
```

Pass a `qt_filter_fn` and a context pointer to exclude items at query time.

## Testing

`make test` builds everything with `-fsanitize=address,undefined` and runs:

- **Differential tests** (`tests/test_knn.c`): the quadtree must return the
  same items, in the same order with the same distances, as a brute-force
  scan. This is checked over uniform, clustered, small-integer-grid (heavy
  ties and duplicates), single-point and sorted-line layouts, with and
  without a filter, for queries placed on data points and on grid lines, and
  on both shuffled and insertion-order (deep) trees.
- **Edge cases**: empty tree, k = 0, k > n, everything filtered out, and a
  regression test for points that share a coordinate with a node.
- **Parser and map tests**: malformed and oversized fields, duplicate keys.
- **End to end**: `bin/knn` on `tests/data/sample.*`, diffed against a
  hand-checked `expected.out`.

## Layout

```
include/   public headers: quadtree, priority_queue, address, map
src/       quadtree.c       tree, k-NN search, brute-force reference
           priority_queue.c bounded max-heap
           address.c        record parsing
           map.c            id -> address hash map (DJB2, chaining)
           main.c           the knn command-line tool
tests/     unit tests and end-to-end fixture
bench/     benchmark against brute force
tools/     synthetic data generator
```
