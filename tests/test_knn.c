/*
 * Unit tests. Run with `make test`, which builds them with AddressSanitizer
 * and UndefinedBehaviorSanitizer.
 *
 * The core check is differential: on many point sets, including the
 * degenerate ones that broke the original implementation (shared
 * coordinates, exact duplicates, sorted input), the quadtree must return
 * exactly the same items and distances as a brute-force scan.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "address.h"
#include "map.h"
#include "quadtree.h"

static int failures = 0;
static int checks = 0;

#define CHECK(cond)                                                    \
  do {                                                                 \
    checks++;                                                          \
    if (!(cond)) {                                                     \
      failures++;                                                      \
      fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, \
              #cond);                                                  \
    }                                                                  \
  } while (0)

/* Deterministic PRNG so failures are reproducible. */
static unsigned long long rngState = 42;
static unsigned long long rng(void) {
  unsigned long long z = (rngState += 0x9E3779B97F4A7C15ULL);
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
  return z ^ (z >> 31);
}
static double uniform(double lo, double hi) {
  return lo + (hi - lo) * (double)(rng() >> 11) / 9007199254740992.0;
}

static bool isActive(long item, void *ctx) { return ((const bool *)ctx)[item]; }

/* ---------- quadtree ---------- */

static void testSharedCoordinatesRegression(void) {
  /* The original code dropped any point that shared an x or y with a node
   * on its insertion path, and stopped searching when the query did. */
  qt_point_t pts[] = {
      {0, 0, 0},  /* root once inserted first */
      {0, 5, 1},  /* same x as the root */
      {5, 0, 2},  /* same y as the root */
      {0, 0, 3},  /* exact duplicate of the root */
      {3, 3, 4},
  };
  quadtree_t *qt = qtCreate(0);
  for (size_t i = 0; i < 5; i++) CHECK(qtInsert(qt, pts[i].x, pts[i].y, pts[i].item));

  qt_result_t out[5];
  CHECK(qtKNN(qt, 0, 5, 1, NULL, NULL, out) == 1);
  CHECK(out[0].item == 1 && out[0].distance == 0.0);

  CHECK(qtKNN(qt, 0, 1, 5, NULL, NULL, out) == 5);
  long expected[] = {0, 3, 4, 1, 2}; /* distances 1, 1, 3.606, 4, 5.099 */
  for (int i = 0; i < 5; i++) CHECK(out[i].item == expected[i]);
  qtDestroy(qt);
}

static void testEdgeCases(void) {
  qt_result_t out[4];
  quadtree_t *empty = qtCreate(0);
  CHECK(qtKNN(empty, 1, 1, 3, NULL, NULL, out) == 0);
  CHECK(qtHeight(empty) == 0);
  qtDestroy(empty);

  qt_point_t pts[] = {{1, 1, 0}, {2, 2, 1}};
  quadtree_t *qt = qtBuild(pts, 2, 7);
  CHECK(qtKNN(qt, 0, 0, 0, NULL, NULL, out) == 0); /* k = 0 */
  CHECK(qtKNN(qt, 0, 0, 4, NULL, NULL, out) == 2); /* k > n */
  CHECK(out[0].item == 0 && out[1].item == 1);

  bool none[] = {false, false};
  CHECK(qtKNN(qt, 0, 0, 2, isActive, none, out) == 0); /* all filtered out */
  bool second[] = {false, true};
  CHECK(qtKNN(qt, 0, 0, 2, isActive, second, out) == 1);
  CHECK(out[0].item == 1 && fabs(out[0].distance - sqrt(8.0)) < 1e-12);
  qtDestroy(qt);
}

typedef enum { UNIFORM, GRID, SAME_POINT, SORTED_LINE, CLUSTERED } layout_t;
static const char *layoutName[] = {"uniform", "grid", "same-point", "sorted-line", "clustered"};

static void fill(qt_point_t *pts, size_t n, layout_t layout) {
  for (size_t i = 0; i < n; i++) {
    double x = 0, y = 0;
    switch (layout) {
      case UNIFORM: x = uniform(-1000, 1000); y = uniform(-1000, 1000); break;
      /* Small integer grid: many shared coordinates and exact duplicates. */
      case GRID: x = (double)(rng() % 12); y = (double)(rng() % 12); break;
      case SAME_POINT: x = 3.5; y = -2.0; break;
      case SORTED_LINE: x = (double)i; y = (double)i * 0.5; break;
      case CLUSTERED: {
        double cx = (double)(rng() % 4) * 500, cy = (double)(rng() % 4) * 500;
        x = cx + uniform(-5, 5);
        y = cy + uniform(-5, 5);
        break;
      }
    }
    pts[i] = (qt_point_t){x, y, (long)i};
  }
}

static void testAgainstBruteForce(void) {
  const size_t sizes[] = {1, 2, 3, 10, 100, 1000, 4000};
  const size_t ks[] = {1, 2, 5, 16, 5000};
  qt_result_t expected[5000], got[5000];

  for (int layout = UNIFORM; layout <= CLUSTERED; layout++) {
    for (size_t s = 0; s < sizeof sizes / sizeof *sizes; s++) {
      size_t n = sizes[s];
      qt_point_t *pts = malloc(n * sizeof *pts);
      bool *active = malloc(n * sizeof *active);
      fill(pts, n, (layout_t)layout);

      /* Build both ways: shuffled, and in input order (deep trees for the
       * sorted layout, which the iterative insert and search must handle). */
      quadtree_t *trees[2] = {qtBuild(pts, n, rng()), qtCreate(0)};
      for (size_t i = 0; i < n; i++) qtInsert(trees[1], pts[i].x, pts[i].y, pts[i].item);

      for (int q = 0; q < 60; q++) {
        double px, py;
        if (q % 3 == 0) { /* exactly on a data point: worst case for ties */
          const qt_point_t *p = &pts[rng() % n];
          px = p->x;
          py = p->y;
        } else if (layout == GRID && q % 3 == 1) { /* on a grid line */
          px = (double)(rng() % 12);
          py = uniform(-1, 13);
        } else {
          px = uniform(-1100, 1100);
          py = uniform(-1100, 1100);
        }
        for (size_t i = 0; i < n; i++) active[i] = q % 2 == 0 || rng() % 10 >= 3;
        bool *filter = q % 2 == 0 ? NULL : active;
        size_t k = ks[rng() % (sizeof ks / sizeof *ks)];

        size_t m = knnBruteForce(pts, n, px, py, k, filter ? isActive : NULL, filter, expected);
        for (int t = 0; t < 2; t++) {
          size_t g = qtKNN(trees[t], px, py, k, filter ? isActive : NULL, filter, got);
          bool same = g == m;
          for (size_t i = 0; same && i < m; i++) {
            same = got[i].item == expected[i].item && got[i].distance == expected[i].distance;
          }
          if (!same) {
            fprintf(stderr, "  mismatch: layout=%s n=%zu k=%zu query=(%g,%g) build=%s\n",
                    layoutName[layout], n, k, px, py, t ? "insertion-order" : "shuffled");
          }
          CHECK(same);
        }
      }
      qtDestroy(trees[0]);
      qtDestroy(trees[1]);
      free(pts);
      free(active);
    }
  }
}

static void testShuffledBuildIsShallow(void) {
  /* Sorted input inserted in order is a chain; qtBuild must avoid that. */
  enum { N = 100000 };
  qt_point_t *pts = malloc(N * sizeof *pts);
  fill(pts, N, SORTED_LINE);
  quadtree_t *qt = qtBuild(pts, N, 1);
  size_t h = qtHeight(qt);
  CHECK(h < 100);
  qtDestroy(qt);
  free(pts);
}

/* ---------- address parsing ---------- */

static void testAddressParse(void) {
  Addr a = addrParse("A1;123;RUA;DOS GUAJAJARAS;1000;CENTRO;CENTRO-SUL;30180100;611234.5;7796543.25\n");
  CHECK(a != NULL);
  if (a) {
    CHECK(strcmp(a->id, "A1") == 0);
    CHECK(a->street_id == 123); /* was silently dropped before */
    CHECK(strcmp(a->street_name, "DOS GUAJAJARAS") == 0);
    CHECK(a->number == 1000 && a->zip == 30180100);
    CHECK(a->x == 611234.5 && a->y == 7796543.25);
    CHECK(a->active);
    addrFree(a);
  }

  /* Fields longer than the old fixed 50-byte buffers. */
  char line[1024], name[301];
  memset(name, 'N', 300);
  name[300] = '\0';
  snprintf(line, sizeof line, "A2;1;RUA;%s;1;B;R;1;0;0", name);
  a = addrParse(line);
  CHECK(a != NULL && strlen(a->street_name) == 300);
  addrFree(a);

  CHECK(addrParse("A3;1;RUA;X;1;B;R;1;0") == NULL);          /* 9 fields */
  CHECK(addrParse("A3;1;RUA;X;1;B;R;1;0;0;extra") == NULL);  /* 11 fields */
  CHECK(addrParse("A3;1;RUA;X;one;B;R;1;0;0") == NULL);      /* bad number */
  CHECK(addrParse("A3;1;RUA;X;1;B;R;1;0;nan") == NULL);      /* non-finite */
  CHECK(addrParse(";1;RUA;X;1;B;R;1;0;0") == NULL);          /* empty id */
  CHECK(addrParse("") == NULL);
}

/* ---------- map ---------- */

static void testMap(void) {
  Addr a = addrParse("K1;1;RUA;A;1;B;R;1;0;0");
  Addr b = addrParse("K2;2;RUA;B;2;B;R;2;1;1");
  Addr dup = addrParse("K1;3;RUA;C;3;B;R;3;2;2");

  Map map = mapCreate(0); /* size 0 used to divide by zero */
  CHECK(mapInsert(map, a->id, a));
  CHECK(mapInsert(map, b->id, b));
  CHECK(!mapInsert(map, dup->id, dup)); /* used to free the new value, then use it */
  CHECK(mapGet(map, "K1") == a);
  CHECK(mapGet(map, "K2") == b);
  CHECK(mapGet(map, "missing") == NULL);
  mapFree(map);
  addrFree(a);
  addrFree(b);
  addrFree(dup);
}

int main(void) {
  testSharedCoordinatesRegression();
  testEdgeCases();
  testAgainstBruteForce();
  testShuffledBuildIsShallow();
  testAddressParse();
  testMap();

  if (failures) {
    fprintf(stderr, "FAILED: %d of %d checks\n", failures, checks);
    return EXIT_FAILURE;
  }
  printf("OK: %d checks passed\n", checks);
  return EXIT_SUCCESS;
}
