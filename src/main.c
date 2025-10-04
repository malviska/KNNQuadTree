/*
 * knn: nearest charging points over an address base.
 *
 * Reads an address base, indexes it in a point quadtree, then replays a file
 * of events against it:
 *
 *   C <x> <y> <k>   print the k active points nearest to (x, y)
 *   A <id>          activate a charging point
 *   D <id>          deactivate a charging point
 *
 * Both files begin with a line holding the number of records that follow.
 */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "address.h"
#include "map.h"
#include "quadtree.h"

#define TREE_SEED 0x5EEDu

typedef struct {
  Addr *items;
  size_t count;
} base_t;

static void usage(const char *prog) {
  fprintf(stderr, "usage: %s -b <base file> -e <events file>\n", prog);
}

/* Reads the leading record count of a file. */
static bool readCount(FILE *f, char **line, size_t *cap, const char *name, size_t *count) {
  if (getline(line, cap, f) < 0) {
    fprintf(stderr, "%s: empty file, expected a record count\n", name);
    return false;
  }
  char *end;
  errno = 0;
  long long n = strtoll(*line, &end, 10);
  if (end == *line || n < 0 || errno == ERANGE) {
    fprintf(stderr, "%s:1: invalid record count\n", name);
    return false;
  }
  *count = (size_t)n;
  return true;
}

static bool isActive(long item, void *ctx) {
  const base_t *base = ctx;
  return base->items[item]->active;
}

static void setActive(Map map, const char *id, bool active) {
  Addr a = mapGet(map, id);
  if (a == NULL) {
    printf("Charging point %s not found.\n", id);
  } else if (a->active == active) {
    printf("Charging point %s was already %s.\n", id, active ? "active" : "inactive");
  } else {
    a->active = active;
    printf("Charging point %s %s.\n", id, active ? "activated" : "deactivated");
  }
}

static void nearest(const quadtree_t *qt, base_t *base, double x, double y, long k) {
  if (k <= 0) return;
  size_t want = (size_t)k < base->count ? (size_t)k : base->count;
  if (want == 0) return;
  qt_result_t *out = malloc(want * sizeof(qt_result_t));
  size_t found = out ? qtKNN(qt, x, y, want, isActive, base, out) : (size_t)-1;
  if (found == (size_t)-1) {
    fprintf(stderr, "out of memory\n");
    exit(EXIT_FAILURE);
  }
  for (size_t i = 0; i < found; i++) {
    addrPrint(base->items[out[i].item], stdout);
    printf(" (%.3f)\n", out[i].distance);
  }
  free(out);
}

int main(int argc, char **argv) {
  const char *basePath = NULL, *eventsPath = NULL;
  for (int i = 1; i < argc; i++) {
    if (strcmp(argv[i], "-b") == 0 && i + 1 < argc) {
      basePath = argv[++i];
    } else if (strcmp(argv[i], "-e") == 0 && i + 1 < argc) {
      eventsPath = argv[++i];
    } else {
      usage(argv[0]);
      return EXIT_FAILURE;
    }
  }
  if (basePath == NULL || eventsPath == NULL) {
    usage(argv[0]);
    return EXIT_FAILURE;
  }

  FILE *baseFile = fopen(basePath, "r");
  if (baseFile == NULL) {
    perror(basePath);
    return EXIT_FAILURE;
  }
  FILE *eventsFile = fopen(eventsPath, "r");
  if (eventsFile == NULL) {
    perror(eventsPath);
    fclose(baseFile);
    return EXIT_FAILURE;
  }

  int status = EXIT_FAILURE;
  char *line = NULL;
  size_t lineCap = 0;
  base_t base = {NULL, 0};
  qt_point_t *points = NULL;
  Map map = NULL;
  quadtree_t *qt = NULL;

  size_t expected;
  if (!readCount(baseFile, &line, &lineCap, basePath, &expected)) goto cleanup;

  base.items = malloc((expected ? expected : 1) * sizeof(Addr));
  points = malloc((expected ? expected : 1) * sizeof(qt_point_t));
  map = mapCreate(expected * 2);
  if (base.items == NULL || points == NULL || map == NULL) {
    fprintf(stderr, "out of memory\n");
    goto cleanup;
  }

  size_t lineNo = 1;
  while (base.count < expected && getline(&line, &lineCap, baseFile) >= 0) {
    lineNo++;
    Addr a = addrParse(line);
    if (a == NULL) {
      fprintf(stderr, "%s:%zu: malformed record, skipped\n", basePath, lineNo);
      continue;
    }
    if (!mapInsert(map, a->id, a)) {
      fprintf(stderr, "%s:%zu: duplicate id %s, skipped\n", basePath, lineNo, a->id);
      addrFree(a);
      continue;
    }
    points[base.count] = (qt_point_t){a->x, a->y, (long)base.count};
    base.items[base.count++] = a;
  }
  if (base.count < expected) {
    fprintf(stderr, "%s: expected %zu records, loaded %zu\n", basePath, expected, base.count);
  }

  qt = qtBuild(points, base.count, TREE_SEED);
  if (qt == NULL) {
    fprintf(stderr, "out of memory\n");
    goto cleanup;
  }

  size_t events;
  if (!readCount(eventsFile, &line, &lineCap, eventsPath, &events)) goto cleanup;

  lineNo = 1;
  for (size_t done = 0; done < events && getline(&line, &lineCap, eventsFile) >= 0; done++) {
    lineNo++;
    line[strcspn(line, "\r\n")] = '\0';
    printf("%s\n", line);

    char op, id[256];
    double x, y;
    long k;
    if (sscanf(line, " %c %lf %lf %ld", &op, &x, &y, &k) == 4 && op == 'C') {
      nearest(qt, &base, x, y, k);
    } else if (sscanf(line, " %c %255s", &op, id) == 2 && (op == 'A' || op == 'D')) {
      setActive(map, id, op == 'A');
    } else {
      fprintf(stderr, "%s:%zu: invalid event, skipped\n", eventsPath, lineNo);
    }
  }
  status = EXIT_SUCCESS;

cleanup:
  qtDestroy(qt);
  mapFree(map);
  for (size_t i = 0; i < base.count; i++) addrFree(base.items[i]);
  free(base.items);
  free(points);
  free(line);
  fclose(baseFile);
  fclose(eventsFile);
  return status;
}
