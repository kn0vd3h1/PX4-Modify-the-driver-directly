#ifndef MMIO_MONITOR_H
#define MMIO_MONITOR_H
#include "mmio_log.h"

void mmio_monitor_task(int argc, char *argv[]);
void process_entry(const mmio_log_entry_t *e);

#endif
