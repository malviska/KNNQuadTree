#include "address.h"

#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define ADDRESS_FIELDS 10

static bool parseLong(const char *s, long *out) {
  char *end;
  errno = 0;
  long v = strtol(s, &end, 10);
  if (end == s || *end != '\0' || errno == ERANGE) return false;
  *out = v;
  return true;
}

static bool parseInt(const char *s, int *out) {
  long v;
  if (!parseLong(s, &v) || v < INT_MIN || v > INT_MAX) return false;
  *out = (int)v;
  return true;
}

static bool parseDouble(const char *s, double *out) {
  char *end;
  errno = 0;
  double v = strtod(s, &end);
  if (end == s || *end != '\0' || errno == ERANGE || !isfinite(v)) return false;
  *out = v;
  return true;
}

Addr addrParse(const char *line) {
  char *buf = strdup(line);
  if (buf == NULL) return NULL;
  buf[strcspn(buf, "\r\n")] = '\0';

  /* Split in place on ';'. Exactly ADDRESS_FIELDS fields are accepted. */
  char *field[ADDRESS_FIELDS];
  int n = 0;
  char *p = buf;
  for (;;) {
    if (n == ADDRESS_FIELDS) { n++; break; }
    field[n++] = p;
    char *sep = strchr(p, ';');
    if (sep == NULL) break;
    *sep = '\0';
    p = sep + 1;
  }

  Addr a = NULL;
  if (n != ADDRESS_FIELDS) goto done;

  a = calloc(1, sizeof(address_t));
  if (a == NULL) goto done;

  if (!parseLong(field[1], &a->street_id) || !parseInt(field[4], &a->number) ||
      !parseInt(field[7], &a->zip) || !parseDouble(field[8], &a->x) ||
      !parseDouble(field[9], &a->y) || field[0][0] == '\0') {
    addrFree(a);
    a = NULL;
    goto done;
  }

  a->id = strdup(field[0]);
  a->street_type = strdup(field[2]);
  a->street_name = strdup(field[3]);
  a->neighborhood = strdup(field[5]);
  a->region = strdup(field[6]);
  a->active = true;
  if (!a->id || !a->street_type || !a->street_name || !a->neighborhood || !a->region) {
    addrFree(a);
    a = NULL;
  }

done:
  free(buf);
  return a;
}

void addrFree(Addr a) {
  if (a == NULL) return;
  free(a->id);
  free(a->street_type);
  free(a->street_name);
  free(a->neighborhood);
  free(a->region);
  free(a);
}

void addrPrint(const address_t *a, FILE *out) {
  fprintf(out, "%s %s, %d, %s, %s, %d", a->street_type, a->street_name, a->number,
          a->neighborhood, a->region, a->zip);
}
