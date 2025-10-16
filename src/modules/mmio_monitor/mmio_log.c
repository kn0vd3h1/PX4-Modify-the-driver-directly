#include "mmio_log.h"
#include <string.h>
#include <nuttx/irq.h>

static mmio_log_entry_t ring[MMIO_RING_SIZE];
static volatile uint32_t head = 0;
static volatile uint32_t tail = 0;
static volatile uint32_t seq = 0;

void mmio_ring_init(void)
{
    irqstate_t flags = enter_critical_section();
    head = tail = 0;
    seq = 0;
    memset((void *)ring, 0, sizeof(ring));
    leave_critical_section(flags);
}

int mmio_ring_push(const mmio_log_entry_t *e)
{
    irqstate_t flags = enter_critical_section();
    uint32_t h = head;
    uint32_t n = (h + 1) & MMIO_RING_MASK;
    if (n == tail) {
        leave_critical_section(flags);
        return -1;
    }
    ring[h] = *e;
    head = n;
    leave_critical_section(flags);
    return 0;
}

int mmio_ring_pop(mmio_log_entry_t *e)
{
    irqstate_t flags = enter_critical_section();
    uint32_t t = tail;
    if (t == head) {
        leave_critical_section(flags);
        return -1;
    }
    *e = ring[t];
    tail = (t + 1) & MMIO_RING_MASK;
    leave_critical_section(flags);
    return 0;
}

uint32_t mmio_next_seq(void)
{
    return __atomic_add_fetch(&seq, 1, __ATOMIC_SEQ_CST);
}
