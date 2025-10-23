#ifndef MMIO_WRAP_H
#define MMIO_WRAP_H
#include <stdint.h>

#include "mmio_log.h"

/* 初始化日志与 writer；在系统初始化早期调用 */
int mmio_monitor_init(void);

/* 装饰替代接口 (用于替换 getreg/putreg) */
uint8_t  mmio_mon_getreg8(uintptr_t addr);
uint16_t mmio_mon_getreg16(uintptr_t addr);
uint32_t mmio_mon_getreg32(uintptr_t addr);

void mmio_mon_putreg8(uint8_t val, uintptr_t addr);
void mmio_mon_putreg16(uint16_t val, uintptr_t addr);
void mmio_mon_putreg32(uint32_t val, uintptr_t addr);

#endif /* MMIO_WRAP_H */
