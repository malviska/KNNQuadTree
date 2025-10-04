#include "priority_queue.h"

/* a ranks after b: larger distance, or same distance and larger item. */
static inline bool worse(const pq_entry_t *a, const pq_entry_t *b) {
  return a->distance > b->distance || (a->distance == b->distance && a->item > b->item);
}

static inline void swap(pq_entry_t *a, pq_entry_t *b) {
  pq_entry_t t = *a;
  *a = *b;
  *b = t;
}

static void siftDown(pq_entry_t *d, size_t pos, size_t size) {
  for (;;) {
    size_t left = 2 * pos + 1, right = left + 1, top = pos;
    if (left < size && worse(&d[left], &d[top])) top = left;
    if (right < size && worse(&d[right], &d[top])) top = right;
    if (top == pos) return;
    swap(&d[pos], &d[top]);
    pos = top;
  }
}

static void siftUp(pq_entry_t *d, size_t pos) {
  while (pos > 0) {
    size_t parent = (pos - 1) / 2;
    if (!worse(&d[pos], &d[parent])) return;
    swap(&d[pos], &d[parent]);
    pos = parent;
  }
}

void pqInit(pq_t *pq, pq_entry_t *buffer, size_t capacity) {
  pq->data = buffer;
  pq->size = 0;
  pq->capacity = capacity;
}

void pqOffer(pq_t *pq, long item, double distance) {
  pq_entry_t e = {item, distance};
  if (pq->size < pq->capacity) {
    pq->data[pq->size] = e;
    siftUp(pq->data, pq->size++);
  } else if (pq->capacity > 0 && worse(&pq->data[0], &e)) {
    pq->data[0] = e;
    siftDown(pq->data, 0, pq->size);
  }
}

void pqSortAscending(pq_t *pq) {
  /* Heapsort: repeatedly move the worst to the end of the shrinking heap. */
  for (size_t n = pq->size; n > 1; n--) {
    swap(&pq->data[0], &pq->data[n - 1]);
    siftDown(pq->data, 0, n - 1);
  }
}
