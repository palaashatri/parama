#ifndef PARAMA_DEVICETREE_H
#define PARAMA_DEVICETREE_H
#include <stdint.h>
#include <stdbool.h>
/* Finds the console named by /chosen stdout-path in a flattened device tree,
 * if it is an enabled Arm PL011 serial port directly under the root whose
 * declared size covers its registers. Writes its
 * physical address and returns true; otherwise leaves *base alone.
 * The tree is untrusted: any malformed input returns false. */
bool devicetree_find_pl011(const void *blob, uint64_t *base);
#endif
