#ifndef MMIO_WRAP_H
#define MMIO_WRAP_H
#include <stdint.h>

uint32_t mmio_read32(uint32_t addr);
void     mmio_write32(uint32_t addr, uint32_t val);

#define HW_READ32(a)  mmio_read32((uint32_t)(a))
#define HW_WRITE32(a,v) mmio_write32((uint32_t)(a),(uint32_t)(v))

#endif
