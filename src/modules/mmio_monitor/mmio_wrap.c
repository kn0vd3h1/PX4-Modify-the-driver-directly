#include "mmio_wrap.h"
#include "mmio_log.h"
#include <nuttx/clock.h>
#include <nuttx/sched.h>
#include <sys/time.h>

static inline uint64_t now_us(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    return (uint64_t)ts.tv_sec * 1000000ULL + ts.tv_nsec / 1000;
}

static inline uint16_t current_task_id(void)
{
    return (uint16_t)getpid();
}

static inline uint32_t get_caller_pc(void)
{
    uint32_t lr;
    __asm volatile("mov %0, lr" : "=r"(lr));
    return lr;
}

uint32_t mmio_read32(uint32_t addr)
{
    uint32_t val = *((volatile uint32_t *)addr);
    mmio_log_entry_t e;
    e.ts_us = now_us();
    e.task_id = current_task_id();
    e.pc = get_caller_pc();
    e.type = MMIO_READ;
    e.addr = addr;
    e.size = 4;
    e.val_before = 0;
    e.val_after = val;
    e.seq = mmio_next_seq();
    mmio_ring_push(&e);
    return val;
}

void mmio_write32(uint32_t addr, uint32_t val)
{
    uint32_t before = *((volatile uint32_t *)addr);
    *((volatile uint32_t *)addr) = val;

    mmio_log_entry_t e;
    e.ts_us = now_us();
    e.task_id = current_task_id();
    e.pc = get_caller_pc();
    e.type = MMIO_WRITE;
    e.addr = addr;
    e.size = 4;
    e.val_before = before;
    e.val_after = val;
    e.seq = mmio_next_seq();
    mmio_ring_push(&e);
}
