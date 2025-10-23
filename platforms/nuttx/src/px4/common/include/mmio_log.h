#ifndef MMIO_LOG_H
#define MMIO_LOG_H

#include <stdint.h>
#include <stddef.h>

#ifndef MMIO_RING_SIZE
#define MMIO_RING_SIZE 64   /* 减少环形缓冲区大小，从1024减少到64 */
#endif

#define MMIO_RING_MASK (MMIO_RING_SIZE - 1)

typedef enum {
    MMIO_READ = 0,
    MMIO_WRITE = 1
} mmio_type_t;

typedef struct {
    uint64_t timestamp;    /* timestamp */
    uint16_t task_id;  /* pid or task id */
    uint32_t pc;       /* caller LR/PC (best-effort) */
    uint8_t  type;     /* read/write */
    uint32_t addr;     /* mmio address */
    uint8_t  size;     /* bytes */
    uint32_t val_before;
    uint32_t val_after;
    uint32_t seq;
} mmio_log_entry_t;

/* 初始化（创建 writer 任务 等），返回 0 成功 */
int mmio_log_init(void);

/* 非阻塞入队；0 success, -1 if ring full */
int mmio_log_push(const mmio_log_entry_t *e);

/* 非阻塞出队；0 success, -1 if empty */
int mmio_log_pop(mmio_log_entry_t *e);

/* get monotonic seq */
uint32_t mmio_next_seq(void);

/* get current log count */
uint32_t mmio_get_log_count(void);

#endif /* MMIO_LOG_H */
