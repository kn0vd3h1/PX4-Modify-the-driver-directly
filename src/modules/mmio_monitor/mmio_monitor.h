// MMIO监控模块头文件
// 定义MMIO监控模块的接口函数

#ifndef MMIO_MONITOR_H  // 防止头文件重复包含
#define MMIO_MONITOR_H
#include "mmio_log.h"  // 包含MMIO日志相关定义

// 函数声明
void mmio_monitor_task(int argc, char *argv[]);              // MMIO监控任务函数（已弃用）
void process_entry(const mmio_log_entry_t *e);               // 处理MMIO日志条目函数

#endif  // MMIO_MONITOR_H
