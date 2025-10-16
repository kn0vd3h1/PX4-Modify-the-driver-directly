#include "mmio_monitor.h"
#include <px4_platform_common/px4_config.h>
#include <px4_platform_common/module.h>
#include <stdio.h>
#include <unistd.h>
#include <fcntl.h>
#include <string.h>

#define ALERT_THRESHOLD 200   // 每秒同地址写入超过此数报警
#define WINDOW_MS       1000

typedef struct {
    uint32_t addr;
    uint32_t count;
    uint64_t last_ts;
} addr_stat_t;

static addr_stat_t stats[128];
static int stat_count = 0;

static void update_stat(uint32_t addr, uint64_t ts)
{
    for (int i = 0; i < stat_count; i++) {
        if (stats[i].addr == addr) {
            if (ts - stats[i].last_ts > WINDOW_MS * 1000ULL) {
                stats[i].count = 0;
                stats[i].last_ts = ts;
            }
            stats[i].count++;
            if (stats[i].count > ALERT_THRESHOLD) {
                printf("[ALERT] MMIO flood at 0x%08lx count=%lu\n", (unsigned long)addr, (unsigned long)stats[i].count);
            }
            return;
        }
    }
    if (stat_count < 128) {
        stats[stat_count++] = (addr_stat_t){.addr = addr, .count = 1, .last_ts = ts};
    }
}

void process_entry(const mmio_log_entry_t *e)
{
    if (e->type == MMIO_WRITE) {
        update_stat(e->addr, e->ts_us);
    }
}

__EXPORT int mmio_monitor_main(int argc, char *argv[])
{
    printf("[mmio_monitor] started.\n");
    mmio_ring_init();

    mmio_log_entry_t e;
    while (1) {
        if (mmio_ring_pop(&e) == 0) {
            process_entry(&e);
        } else {
            usleep(5000);
        }
    }
    return 0;
}
