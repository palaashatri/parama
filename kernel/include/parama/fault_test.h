#ifndef PARAMA_FAULT_TEST_H
#define PARAMA_FAULT_TEST_H
/* Fault test builds only: makes one bad access so that the report, and the
 * protection behind it, can be checked from outside. */
#include "parama/vm.h"
/* What to try comes from the kernel command line: "fault=write" and so on;
 * with none, a read of an address that is not mapped. Returns only if the
 * access did not fault. text is the kernel's code, text_alias the same bytes in
 * the direct map. */
void fault_test_run(const char *cmdline, vm_t *vm, uint64_t text, uint64_t text_alias);
#endif
