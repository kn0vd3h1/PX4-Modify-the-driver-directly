/*
 * mmio_wrap.c
 * 提供 mmio_mon_getreg*和putreg*，在调用处记录日志元数据并入队（非阻塞）。
 * 注意：避免在此函数中做可能有副作用的寄存器读（针对特殊寄存器需要单独处理）。
 */

#include "mmio_wrap.h"
#include <nuttx/clock.h>
#include <sys/time.h>
#include <unistd.h>
#include <stdio.h>

/* helper functions to get current time and pid and lr */
static inline uint64_t now_us(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    return (uint64_t)ts.tv_sec * 1000000ULL + ts.tv_nsec / 1000;
}

static inline uint16_t current_task_id(void)
{
    /* best-effort: use getpid() in NuttX */
    return (uint16_t)getpid();
}

static inline uint32_t get_caller_pc(void)
{
    uint32_t lr;
    __asm volatile("mov %0, lr" : "=r"(lr));
    return lr;
}

/* forward declare writer start function in mmio_writer.c */
int mmio_writer_start(void);

int mmio_monitor_init(void)
{
    mmio_log_init();
    mmio_writer_start();
    return 0;
}

/* read/write wrappers (32-bit shown; 8/16 similar) */
uint8_t mmio_mon_getreg8(uintptr_t addr)
{
    uint8_t val = *(volatile uint8_t *)addr;

    /* 限制监控频率，防止系统过载 */
    static uint32_t last_log_time = 0;
    uint32_t current_time = now_us() / 1000; /* 转换为毫秒 */
    if (current_time - last_log_time < 1) { /* 最多每1ms记录一次 */
        return val;
    }
    last_log_time = current_time;

    mmio_log_entry_t e = {
        .ts_us = now_us(),
        .task_id = current_task_id(),
        .pc = get_caller_pc(),
        .type = MMIO_READ,
        .addr = (uint32_t)addr,
        .size = 1,
        .val_before = 0,
        .val_after = (uint32_t)val,
        .seq = mmio_next_seq()
    };
    mmio_log_push(&e); /* non-blocking */
    return val;
}

uint16_t mmio_mon_getreg16(uintptr_t addr)
{
    uint16_t val = *(volatile uint16_t *)addr;

    /* 限制监控频率，防止系统过载 */
    static uint32_t last_log_time = 0;
    uint32_t current_time = now_us() / 1000; /* 转换为毫秒 */
    if (current_time - last_log_time < 1) { /* 最多每1ms记录一次 */
        return val;
    }
    last_log_time = current_time;

    mmio_log_entry_t e = {
        .ts_us = now_us(),
        .task_id = current_task_id(),
        .pc = get_caller_pc(),
        .type = MMIO_READ,
        .addr = (uint32_t)addr,
        .size = 2,
        .val_before = 0,
        .val_after = (uint32_t)val,
        .seq = mmio_next_seq()
    };
    mmio_log_push(&e);
    return val;
}

uint32_t mmio_mon_getreg32(uintptr_t addr)
{
    uint32_t val = *(volatile uint32_t *)addr;

    /* 限制监控频率，防止系统过载 */
    static uint32_t last_log_time = 0;
    uint32_t current_time = now_us() / 1000; /* 转换为毫秒 */
    if (current_time - last_log_time < 1) { /* 最多每1ms记录一次 */
        return val;
    }
    last_log_time = current_time;

    mmio_log_entry_t e = {
        .ts_us = now_us(),
        .task_id = current_task_id(),
        .pc = get_caller_pc(),
        .type = MMIO_READ,
        .addr = (uint32_t)addr,
        .size = 4,
        .val_before = 0,
        .val_after = val,
        .seq = mmio_next_seq()
    };
    mmio_log_push(&e);
    return val;
}

void mmio_mon_putreg8(uint8_t val, uintptr_t addr)
{
    /* caution: reading before write may have side-effect; avoid reading 'before' by default */
    *(volatile uint8_t *)addr = val;

    /* 限制监控频率，防止系统过载 */
    static uint32_t last_log_time = 0;
    uint32_t current_time = now_us() / 1000; /* 转换为毫秒 */
    if (current_time - last_log_time < 1) { /* 最多每1ms记录一次 */
        return;
    }
    last_log_time = current_time;

    mmio_log_entry_t e = {
        .ts_us = now_us(),
        .task_id = current_task_id(),
        .pc = get_caller_pc(),
        .type = MMIO_WRITE,
        .addr = (uint32_t)addr,
        .size = 1,
        .val_before = 0,
        .val_after = (uint32_t)val,
        .seq = mmio_next_seq()
    };
    mmio_log_push(&e);
}

void mmio_mon_putreg16(uint16_t val, uintptr_t addr)
{
    *(volatile uint16_t *)addr = val;

    /* 限制监控频率，防止系统过载 */
    static uint32_t last_log_time = 0;
    uint32_t current_time = now_us() / 1000; /* 转换为毫秒 */
    if (current_time - last_log_time < 1) { /* 最多每1ms记录一次 */
        return;
    }
    last_log_time = current_time;

    mmio_log_entry_t e = {
        .ts_us = now_us(),
        .task_id = current_task_id(),
        .pc = get_caller_pc(),
        .type = MMIO_WRITE,
        .addr = (uint32_t)addr,
        .size = 2,
        .val_before = 0,
        .val_after = (uint32_t)val,
        .seq = mmio_next_seq()
    };
    mmio_log_push(&e);
}

void mmio_mon_putreg32(uint32_t val, uintptr_t addr)
{
    *(volatile uint32_t *)addr = val;

    /* 限制监控频率，防止系统过载 */
    static uint32_t last_log_time = 0;
    uint32_t current_time = now_us() / 1000; /* 转换为毫秒 */
    if (current_time - last_log_time < 1) { /* 最多每1ms记录一次 */
        return;
    }
    last_log_time = current_time;

    mmio_log_entry_t e = {
        .ts_us = now_us(),
        .task_id = current_task_id(),
        .pc = get_caller_pc(),
        .type = MMIO_WRITE,
        .addr = (uint32_t)addr,
        .size = 4,
        .val_before = 0,
        .val_after = val,
        .seq = mmio_next_seq()
    };
    mmio_log_push(&e);
}
