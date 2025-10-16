#ifndef MMIO_LOG_H
#define MMIO_LOG_H

#include <stdint.h>

#ifndef CONFIG_MMIO_RING_SIZE
#define CONFIG_MMIO_RING_SIZE 1024
#endif

#define MMIO_RING_SIZE CONFIG_MMIO_RING_SIZE
#define MMIO_RING_MASK (MMIO_RING_SIZE - 1)

typedef enum {
    MMIO_READ = 0,
    MMIO_WRITE = 1
} mmio_type_t;

typedef struct {
    uint64_t ts_us;
    uint16_t task_id;
    uint32_t pc;
    uint8_t  type;
    uint32_t addr;
    uint8_t  size;
    uint32_t val_before;
    uint32_t val_after;
    uint32_t seq;
} mmio_log_entry_t;

void mmio_ring_init(void);
int  mmio_ring_push(const mmio_log_entry_t *e);
int  mmio_ring_pop(mmio_log_entry_t *e);
uint32_t mmio_next_seq(void);

#endif
