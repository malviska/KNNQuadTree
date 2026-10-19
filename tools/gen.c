/*
 * Synthetic data generator for knn.
 *
 *   ./bin/gen <addresses> <events> <output prefix> [seed]
 *
 * Writes <prefix>.base, an address base in the input format, and
 * <prefix>.ev, a mix of events: 80% nearest-neighbor queries (C), 10%
 * deactivations (D) and 10% activations (A). Addresses use UTM-like
 * coordinates in meters, grouped into Gaussian neighborhood clusters.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define CLUSTERS 80
#define ORIGIN_X 600000.0
#define ORIGIN_Y 7790000.0
#define AREA 20000.0

static unsigned long long rngState;
static unsigned long long rng(void) {
  unsigned long long z = (rngState += 0x9E3779B97F4A7C15ULL);
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
  return z ^ (z >> 31);
}
static double uniform01(void) { return (double)(rng() >> 11) / 9007199254740992.0; }
static double gaussian(void) {
  double u = uniform01(), v = uniform01();
  return sqrt(-2.0 * log(u + 1e-300)) * cos(6.283185307179586 * v);
}

static const char *streetTypes[] = {"RUA", "AVE", "PCA", "ALA", "BEC"};
static const char *regions[] = {"BARREIRO", "CENTRO-SUL", "LESTE",  "NORDESTE", "NOROESTE",
                                "NORTE",    "OESTE",      "PAMPULHA", "VENDA NOVA"};

int main(int argc, char **argv) {
  if (argc < 4 || argc > 5) {
    fprintf(stderr, "usage: %s <addresses> <events> <output prefix> [seed]\n", argv[0]);
    return 1;
  }
  long long n = atoll(argv[1]), events = atoll(argv[2]);
  rngState = argc == 5 ? strtoull(argv[4], NULL, 10) : 1;
  if (n <= 0 || events < 0) {
    fprintf(stderr, "addresses must be > 0 and events >= 0\n");
    return 1;
  }

  char path[4096];
  snprintf(path, sizeof path, "%s.base", argv[3]);
  FILE *base = fopen(path, "w");
  if (base == NULL) {
    perror(path);
    return 1;
  }

  double cx[CLUSTERS], cy[CLUSTERS], sigma[CLUSTERS];
  int region[CLUSTERS];
  for (int c = 0; c < CLUSTERS; c++) {
    cx[c] = ORIGIN_X + AREA * uniform01();
    cy[c] = ORIGIN_Y + AREA * uniform01();
    sigma[c] = 150.0 + 900.0 * uniform01();
    region[c] = (int)(rng() % (sizeof regions / sizeof *regions));
  }

  fprintf(base, "%lld\n", n);
  for (long long i = 0; i < n; i++) {
    int c = (int)(rng() % CLUSTERS);
    fprintf(base, "ADDR%08lld;%llu;%s;STREET %04llu;%llu;NEIGHBORHOOD %02d;%s;%llu;%.2f;%.2f\n",
            i, rng() % 100000, streetTypes[rng() % 5], rng() % 5000, 1 + rng() % 3000, c,
            regions[region[c]], 30000000 + rng() % 2000000, cx[c] + sigma[c] * gaussian(),
            cy[c] + sigma[c] * gaussian());
  }
  fclose(base);

  snprintf(path, sizeof path, "%s.ev", argv[3]);
  FILE *ev = fopen(path, "w");
  if (ev == NULL) {
    perror(path);
    return 1;
  }
  fprintf(ev, "%lld\n", events);
  for (long long i = 0; i < events; i++) {
    unsigned long long roll = rng() % 10;
    if (roll < 8) {
      fprintf(ev, "C %.2f %.2f %llu\n", ORIGIN_X + AREA * uniform01(),
              ORIGIN_Y + AREA * uniform01(), 1 + rng() % 10);
    } else {
      fprintf(ev, "%c ADDR%08llu\n", roll == 8 ? 'D' : 'A', rng() % (unsigned long long)n);
    }
  }
  fclose(ev);
  return 0;
}
