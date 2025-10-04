#include "map.h"

#include <stdlib.h>
#include <string.h>

static size_t hash(const char *key, size_t size) {
  /* DJB2: hash * 33 + c */
  unsigned long h = 5381;
  unsigned char c;
  while ((c = (unsigned char)*key++)) {
    h = ((h << 5) + h) + c;
  }
  return h % size;
}

Map mapCreate(size_t size) {
  if (size == 0) size = 1;
  Map map = malloc(sizeof(map_t));
  if (map == NULL) return NULL;
  map->size = size;
  map->table = calloc(size, sizeof(Cell));
  if (map->table == NULL) {
    free(map);
    return NULL;
  }
  return map;
}

bool mapInsert(Map map, const char *key, Addr value) {
  size_t index = hash(key, map->size);
  for (Cell c = map->table[index]; c != NULL; c = c->next) {
    if (strcmp(c->key, key) == 0) return false;
  }
  Cell cell = malloc(sizeof(cell_t));
  if (cell == NULL) return false;
  cell->key = key;
  cell->address = value;
  cell->next = map->table[index];
  map->table[index] = cell;
  return true;
}

Addr mapGet(const map_t *map, const char *key) {
  size_t index = hash(key, map->size);
  for (Cell c = map->table[index]; c != NULL; c = c->next) {
    if (strcmp(c->key, key) == 0) return c->address;
  }
  return NULL;
}

void mapFree(Map map) {
  if (map == NULL) return;
  for (size_t i = 0; i < map->size; i++) {
    Cell c = map->table[i];
    while (c != NULL) {
      Cell next = c->next;
      free(c);
      c = next;
    }
  }
  free(map->table);
  free(map);
}
