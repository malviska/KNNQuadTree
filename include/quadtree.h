#ifndef QUADTREE_H
#define QUADTREE_H

#include <stdbool.h>
#include <stddef.h>

#include "priority_queue.h"

/*
 * Point quadtree (Finkel & Bentley, 1974) for k-nearest-neighbor queries.
 *
 * Each node holds one point and splits the plane into four quadrants around
 * it. Ties go east and north: a point with x >= node.x is east and one with
 * y >= node.y is north. Every point, including exact duplicates and points
 * sharing a coordinate with a node, therefore has exactly one place.
 *
 * Nodes live in one contiguous array and refer to children by index, which
 * keeps the tree compact and cache friendly.
 */

enum { QT_NE = 0, QT_NW = 1, QT_SW = 2, QT_SE = 3 };

typedef struct {
  double x, y;
  long item;      /* caller's identifier for the point */
  long child[4];  /* node indices by quadrant, -1 when empty */
} qt_node_t;

typedef struct {
  qt_node_t *nodes;
  size_t size;
  size_t capacity;
  long root;
} quadtree_t;

typedef struct {
  double x, y;
  long item;
} qt_point_t;

/* A query result: the item and its Euclidean distance to the query point. */
typedef pq_entry_t qt_result_t;

/* Decides whether an item may appear in results (e.g. "is this point
 * active?"). Pass NULL to accept every item. */
typedef bool (*qt_filter_fn)(long item, void *ctx);

/* Empty tree with room for `capacity` points; it grows as needed.
 * Returns NULL when out of memory. */
quadtree_t *qtCreate(size_t capacity);

/* Inserts one point. Iterative, so a degenerate (deep) tree cannot overflow
 * the stack. Returns false when out of memory. */
bool qtInsert(quadtree_t *qt, double x, double y, long item);

/* Builds a tree from n points, inserting them in a seeded random order.
 * Point quadtrees built from sorted input degrade into long chains; a random
 * order gives an expected depth of O(log n) whatever the input order.
 * Returns NULL when out of memory. */
quadtree_t *qtBuild(const qt_point_t *points, size_t n, unsigned long seed);

/*
 * Finds the k items nearest to (px, py) that pass the filter and writes them
 * to `out` (room for k entries), nearest first; ties on distance are ordered
 * by item. Returns how many were found: fewer than k only when fewer items
 * pass the filter.
 *
 * Branch and bound: subtrees are visited nearest first, and a subtree is
 * skipped once the distance from the query to its region exceeds the k-th
 * best distance found so far. Returns (size_t)-1 when out of memory.
 */
size_t qtKNN(const quadtree_t *qt, double px, double py, size_t k, qt_filter_fn filter,
             void *ctx, qt_result_t *out);

/* Same contract as qtKNN, by linear scan over the points. Reference
 * implementation for tests and benchmarks. */
size_t knnBruteForce(const qt_point_t *points, size_t n, double px, double py, size_t k,
                     qt_filter_fn filter, void *ctx, qt_result_t *out);

/* Number of nodes on the longest root-to-leaf path (0 for an empty tree). */
size_t qtHeight(const quadtree_t *qt);

void qtDestroy(quadtree_t *qt);

#endif
