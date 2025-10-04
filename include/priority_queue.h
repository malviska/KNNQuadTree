#ifndef PRIORITY_QUEUE_H
#define PRIORITY_QUEUE_H

#include <stdbool.h>
#include <stddef.h>

/*
 * Bounded max-heap that keeps the k best (smallest) candidates seen so far.
 * The worst kept candidate sits at the top, so a new one is accepted in
 * O(log k) only if it beats it. Storage is a caller-provided array: no
 * allocation happens per insert.
 *
 * Candidates are ordered by (distance, item), so ties on distance are broken
 * by the smaller item and the result is fully deterministic.
 */
typedef struct {
  long item;
  double distance;
} pq_entry_t;

typedef struct {
  pq_entry_t *data;
  size_t size;
  size_t capacity;
} pq_t;

void pqInit(pq_t *pq, pq_entry_t *buffer, size_t capacity);

static inline bool pqFull(const pq_t *pq) { return pq->size == pq->capacity; }

/* The worst kept candidate. Only valid when size > 0. */
static inline const pq_entry_t *pqTop(const pq_t *pq) { return &pq->data[0]; }

/* Keeps the candidate if the heap has room or it beats the current worst. */
void pqOffer(pq_t *pq, long item, double distance);

/* Sorts the kept candidates in place, best first. The heap is unusable after. */
void pqSortAscending(pq_t *pq);

#endif
