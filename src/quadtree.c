#include "quadtree.h"

#include <math.h>
#include <stdlib.h>

static int quadrantOf(const qt_node_t *node, double x, double y) {
  bool east = x >= node->x;
  bool north = y >= node->y;
  if (north) return east ? QT_NE : QT_NW;
  return east ? QT_SE : QT_SW;
}

static inline double sq(double v) { return v * v; }

quadtree_t *qtCreate(size_t capacity) {
  quadtree_t *qt = malloc(sizeof(quadtree_t));
  if (qt == NULL) return NULL;
  if (capacity == 0) capacity = 16;
  qt->nodes = malloc(capacity * sizeof(qt_node_t));
  if (qt->nodes == NULL) {
    free(qt);
    return NULL;
  }
  qt->size = 0;
  qt->capacity = capacity;
  qt->root = -1;
  return qt;
}

bool qtInsert(quadtree_t *qt, double x, double y, long item) {
  if (qt->size == qt->capacity) {
    size_t capacity = qt->capacity * 2;
    qt_node_t *nodes = realloc(qt->nodes, capacity * sizeof(qt_node_t));
    if (nodes == NULL) return false;
    qt->nodes = nodes;
    qt->capacity = capacity;
  }

  long index = (long)qt->size++;
  qt_node_t *node = &qt->nodes[index];
  node->x = x;
  node->y = y;
  node->item = item;
  node->child[0] = node->child[1] = node->child[2] = node->child[3] = -1;

  if (qt->root < 0) {
    qt->root = index;
    return true;
  }

  long current = qt->root;
  for (;;) {
    long *slot = &qt->nodes[current].child[quadrantOf(&qt->nodes[current], x, y)];
    if (*slot < 0) {
      *slot = index;
      return true;
    }
    current = *slot;
  }
}

/* splitmix64: small, fast, good-quality PRNG for the shuffle. */
static unsigned long long nextRandom(unsigned long long *state) {
  unsigned long long z = (*state += 0x9E3779B97F4A7C15ULL);
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
  return z ^ (z >> 31);
}

quadtree_t *qtBuild(const qt_point_t *points, size_t n, unsigned long seed) {
  quadtree_t *qt = qtCreate(n);
  size_t *order = malloc((n ? n : 1) * sizeof(size_t));
  if (qt == NULL || order == NULL) {
    qtDestroy(qt);
    free(order);
    return NULL;
  }

  /* Fisher-Yates shuffle of the insertion order. */
  unsigned long long state = seed;
  for (size_t i = 0; i < n; i++) order[i] = i;
  for (size_t i = n; i > 1; i--) {
    size_t j = (size_t)(nextRandom(&state) % i);
    size_t t = order[i - 1];
    order[i - 1] = order[j];
    order[j] = t;
  }

  for (size_t i = 0; i < n; i++) {
    const qt_point_t *p = &points[order[i]];
    qtInsert(qt, p->x, p->y, p->item); /* cannot fail: capacity is n */
  }
  free(order);
  return qt;
}

/*
 * A subtree waiting to be searched. Its region is the intersection of the
 * half-planes on the path from the root, so it is an axis-aligned rectangle;
 * dx and dy are the distances from the query point to that rectangle along
 * each axis (0 when the query lies within its span), and dx^2 + dy^2 is the
 * squared distance from the query to the nearest point the subtree can hold.
 */
typedef struct {
  long node;
  double dx, dy;
} frame_t;

size_t qtKNN(const quadtree_t *qt, double px, double py, size_t k, qt_filter_fn filter,
             void *ctx, qt_result_t *out) {
  if (k == 0 || qt->root < 0) return 0;

  size_t stackCap = 64, top = 0;
  frame_t *stack = malloc(stackCap * sizeof(frame_t));
  if (stack == NULL) return (size_t)-1;

  /* Distances are compared squared and rooted only at the end. */
  pq_t best;
  pqInit(&best, out, k);
  stack[top++] = (frame_t){qt->root, 0.0, 0.0};

  while (top > 0) {
    frame_t f = stack[--top];
    if (pqFull(&best) && sq(f.dx) + sq(f.dy) > pqTop(&best)->distance) continue;

    const qt_node_t *node = &qt->nodes[f.node];
    if (filter == NULL || filter(node->item, ctx)) {
      pqOffer(&best, node->item, sq(node->x - px) + sq(node->y - py));
    }

    /* Distance to each child's region: the parent's rectangle, clipped by
     * this node's split lines. East children hold x >= node.x and west
     * children x < node.x; likewise north and south for y. */
    double toEast = px < node->x ? node->x - px : 0.0;
    double toWest = px >= node->x ? px - node->x : 0.0;
    double toNorth = py < node->y ? node->y - py : 0.0;
    double toSouth = py >= node->y ? py - node->y : 0.0;

    frame_t kids[4];
    double bound[4];
    int count = 0;
    for (int q = 0; q < 4; q++) {
      long child = node->child[q];
      if (child < 0) continue;
      bool east = q == QT_NE || q == QT_SE;
      bool north = q == QT_NE || q == QT_NW;
      double dx = fmax(f.dx, east ? toEast : toWest);
      double dy = fmax(f.dy, north ? toNorth : toSouth);
      double b = sq(dx) + sq(dy);
      if (pqFull(&best) && b > pqTop(&best)->distance) continue;

      /* Insertion sort by bound, farthest first, so the nearest child is
       * pushed last and searched next. */
      int i = count++;
      while (i > 0 && bound[i - 1] < b) {
        kids[i] = kids[i - 1];
        bound[i] = bound[i - 1];
        i--;
      }
      kids[i] = (frame_t){child, dx, dy};
      bound[i] = b;
    }

    if (top + (size_t)count > stackCap) {
      stackCap *= 2;
      frame_t *grown = realloc(stack, stackCap * sizeof(frame_t));
      if (grown == NULL) {
        free(stack);
        return (size_t)-1;
      }
      stack = grown;
    }
    for (int i = 0; i < count; i++) stack[top++] = kids[i];
  }
  free(stack);

  pqSortAscending(&best);
  for (size_t i = 0; i < best.size; i++) out[i].distance = sqrt(out[i].distance);
  return best.size;
}

size_t knnBruteForce(const qt_point_t *points, size_t n, double px, double py, size_t k,
                     qt_filter_fn filter, void *ctx, qt_result_t *out) {
  if (k == 0) return 0;
  pq_t best;
  pqInit(&best, out, k);
  for (size_t i = 0; i < n; i++) {
    if (filter != NULL && !filter(points[i].item, ctx)) continue;
    pqOffer(&best, points[i].item, sq(points[i].x - px) + sq(points[i].y - py));
  }
  pqSortAscending(&best);
  for (size_t i = 0; i < best.size; i++) out[i].distance = sqrt(out[i].distance);
  return best.size;
}

size_t qtHeight(const quadtree_t *qt) {
  if (qt->root < 0) return 0;
  typedef struct {
    long node;
    size_t depth;
  } item_t;
  /* Every node is pushed at most once, so qt->size entries always suffice. */
  item_t *stack = malloc(qt->size * sizeof(item_t));
  if (stack == NULL) return 0;
  size_t top = 0, height = 0;
  stack[top++] = (item_t){qt->root, 1};
  while (top > 0) {
    item_t it = stack[--top];
    if (it.depth > height) height = it.depth;
    for (int q = 0; q < 4; q++) {
      long child = qt->nodes[it.node].child[q];
      if (child >= 0) stack[top++] = (item_t){child, it.depth + 1};
    }
  }
  free(stack);
  return height;
}

void qtDestroy(quadtree_t *qt) {
  if (qt == NULL) return;
  free(qt->nodes);
  free(qt);
}
