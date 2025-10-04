#ifndef MAP_H
#define MAP_H

#include <stdbool.h>
#include <stddef.h>

#include "address.h"

/*
 * Hash map from address id to address, with separate chaining and DJB2
 * hashing. The map does not own its keys or values: it only stores pointers
 * into addresses the caller keeps alive and frees.
 */
typedef struct cell_t {
  const char *key;
  Addr address;
  struct cell_t *next;
} cell_t, *Cell;

typedef struct {
  Cell *table;
  size_t size;
} map_t, *Map;

/* Returns NULL when out of memory. A size of 0 is rounded up to 1. */
Map mapCreate(size_t size);

/* Returns false, and leaves the map unchanged, if the key is already present
 * or memory runs out. */
bool mapInsert(Map map, const char *key, Addr value);

/* Returns NULL when the key is absent. */
Addr mapGet(const map_t *map, const char *key);

void mapFree(Map map);

#endif
