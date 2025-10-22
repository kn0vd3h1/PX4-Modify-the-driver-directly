#include "mmio_log.h"
#include <string.h>
#include <nuttx/irq.h>
#include <stdatomic.h>

static mmio_log_entry_t g_ring[MMIO_RING_SIZE];
static volatile uint32_t g_head = 0;
static volatile uint32_t g_tail = 0;
static atomic_uint_fast32_t g_seq = 0;

int mmio_log_init(void)
{
    irqstate_t flags = enter_critical_section();
    g_head = g_tail = 0;
    memset((void*)g_ring, 0, sizeof(g_ring));
    atomic_store_explicit(&g_seq, 0, memory_order_seq_cst);
    leave_critical_section(flags);
    return 0;
}

int mmio_log_push(const mmio_log_entry_t *e)
{
    int ret = -1;
    irqstate_t flags = enter_critical_section();
    uint32_t h = g_head;
    uint32_t n = (h + 1) & MMIO_RING_MASK;
    if (n != g_tail) {
        g_ring[h] = *e;
        g_head = n;
        ret = 0;
    }
    leave_critical_section(flags);
    return ret;
}

int mmio_log_pop(mmio_log_entry_t *e)
{
    int ret = -1;
    irqstate_t flags = enter_critical_section();
    uint32_t t = g_tail;
    if (t != g_head) {
        *e = g_ring[t];
        g_tail = (t + 1) & MMIO_RING_MASK;
        ret = 0;
    }
    leave_critical_section(flags);
    return ret;
}

uint32_t mmio_next_seq(void)
{
    return (uint32_t)atomic_fetch_add_explicit(&g_seq, 1u, memory_order_seq_cst) + 1u;
}
