#ifndef ADDRESS_H
#define ADDRESS_H

#include <stdbool.h>
#include <stdio.h>

/*
 * One record of the address base. The input is a ';'-separated line with
 * ten fields, in the layout of Belo Horizonte's open address dataset:
 *
 *   id;street_id;street_type;street_name;number;neighborhood;region;zip;x;y
 */
typedef struct {
  char *id;
  long street_id;
  char *street_type;
  char *street_name;
  int number;
  char *neighborhood;
  char *region;
  int zip;
  double x;
  double y;
  bool active;
} address_t, *Addr;

/* Parses one record. Returns NULL if the line is malformed or out of memory.
 * Fields may be of any length; the returned address owns all of its strings. */
Addr addrParse(const char *line);

void addrFree(Addr address);

void addrPrint(const address_t *address, FILE *out);

#endif
