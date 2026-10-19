/*
 * Benchmark: quadtree KNN against a brute-force linear scan.
 *
 *   make bench                     # 10k, 100k and 1M points
 *   ./bin/bench 50000 2000000      # custom sizes
 *
 * Points are in meters over a 20 km x 20 km area, roughly a city. Two
 * layouts: uniform, and clustered (Gaussian clusters, like addresses that
 * pack into neighborhoods). Both searches use the same bounded heap, so the
 * comparison isolates the effect of the index. Every brute-force query is
 * also run on the tree and the results are checked to be identical.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include "quadtree.h"

#define AREA 20000.0
#define K 10
#define TREE_QUERIES 20000
#define BRUTE_QUERIES 500
#define CLUSTERS 60

static unsigned long long rngState = 2024;
static unsigned long long rng(void) {
  unsigned long long z = (rngState += 0x9E3779B97F4A7C15ULL);
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
  return z ^ (z >> 31);
}
static double uniform01(void) { return (double)(rng() >> 11) / 9007199254740992.0; }
static double gaussian(void) { /* Box-Muller */
  double u = uniform01(), v = uniform01();
  return sqrt(-2.0 * log(u + 1e-300)) * cos(6.283185307179586 * v);
}

static double nowSeconds(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

typedef enum { UNIFORM, CLUSTERED } layout_t;

static void generate(qt_point_t *pts, size_t n, layout_t layout) {
  double cx[CLUSTERS], cy[CLUSTERS], sigma[CLUSTERS];
  for (int c = 0; c < CLUSTERS; c++) {
    cx[c] = AREA * uniform01();
    cy[c] = AREA * uniform01();
    sigma[c] = 200.0 + 1300.0 * uniform01();
  }
  for (size_t i = 0; i < n; i++) {
    double x, y;
    if (layout == UNIFORM) {
      x = AREA * uniform01();
      y = AREA * uniform01();
    } else {
      int c = (int)(rng() % CLUSTERS);
      x = cx[c] + sigma[c] * gaussian();
      y = cy[c] + sigma[c] * gaussian();
    }
    pts[i] = (qt_point_t){x, y, (long)i};
  }
}

static int run(size_t n, layout_t layout) {
  qt_point_t *pts = malloc(n * sizeof *pts);
  double *qx = malloc(TREE_QUERIES * sizeof *qx), *qy = malloc(TREE_QUERIES * sizeof *qy);
  if (!pts || !qx || !qy) {
    fprintf(stderr, "out of memory\n");
    return 1;
  }
  generate(pts, n, layout);
  /* Queries follow the data: a random data point, jittered by up to 250 m. */
  for (int q = 0; q < TREE_QUERIES; q++) {
    const qt_point_t *p = &pts[rng() % n];
    qx[q] = p->x + 500.0 * (uniform01() - 0.5);
    qy[q] = p->y + 500.0 * (uniform01() - 0.5);
  }

  double t0 = nowSeconds();
  quadtree_t *qt = qtBuild(pts, n, 1);
  double buildMs = (nowSeconds() - t0) * 1e3;
  if (qt == NULL) {
    fprintf(stderr, "out of memory\n");
    return 1;
  }

  qt_result_t res[K], ref[K];
  double checksum = 0;
  t0 = nowSeconds();
  for (int q = 0; q < TREE_QUERIES; q++) {
    size_t m = qtKNN(qt, qx[q], qy[q], K, NULL, NULL, res);
    checksum += res[m - 1].distance;
  }
  double treeUs = (nowSeconds() - t0) * 1e6 / TREE_QUERIES;

  t0 = nowSeconds();
  for (int q = 0; q < BRUTE_QUERIES; q++) {
    size_t m = knnBruteForce(pts, n, qx[q], qy[q], K, NULL, NULL, ref);
    checksum += ref[m - 1].distance;
  }
  double bruteUs = (nowSeconds() - t0) * 1e6 / BRUTE_QUERIES;

  int mismatches = 0;
  for (int q = 0; q < BRUTE_QUERIES; q++) {
    size_t a = qtKNN(qt, qx[q], qy[q], K, NULL, NULL, res);
    size_t b = knnBruteForce(pts, n, qx[q], qy[q], K, NULL, NULL, ref);
    int same = a == b;
    for (size_t i = 0; same && i < a; i++) same = res[i].item == ref[i].item;
    mismatches += !same;
  }

  printf("| %-9s | %9zu | %8.1f | %6zu | %8.2f | %11.1f | %8.0fx |\n",
         layout == UNIFORM ? "uniform" : "clustered", n, buildMs, qtHeight(qt), treeUs, bruteUs,
         bruteUs / treeUs);
  if (mismatches) fprintf(stderr, "ERROR: %d of %d queries differ from brute force\n",
                          mismatches, BRUTE_QUERIES);
  if (checksum < 0) puts(""); /* keep the optimizer from dropping the loops */

  qtDestroy(qt);
  free(pts);
  free(qx);
  free(qy);
  return mismatches != 0;
}

int main(int argc, char **argv) {
  size_t defaults[] = {10000, 100000, 1000000};
  size_t count = argc > 1 ? (size_t)(argc - 1) : 3;
  size_t *sizes = argc > 1 ? malloc(count * sizeof *sizes) : defaults;
  for (int i = 1; i < argc; i++) {
    long long v = atoll(argv[i]);
    if (v <= 0) {
      fprintf(stderr, "usage: %s [points ...]\n", argv[0]);
      return 1;
    }
    sizes[i - 1] = (size_t)v;
  }

  printf("k = %d, %d tree queries and %d brute-force queries per row\n\n", K, TREE_QUERIES,
         BRUTE_QUERIES);
  printf("| layout    |    points | build ms | height | tree µs | brute µs    |  speedup |\n");
  printf("|-----------|----------:|---------:|-------:|--------:|------------:|---------:|\n");
  int failed = 0;
  for (int layout = UNIFORM; layout <= CLUSTERED; layout++) {
    for (size_t i = 0; i < count; i++) failed |= run(sizes[i], (layout_t)layout);
  }
  if (sizes != defaults) free(sizes);
  return failed;
}
