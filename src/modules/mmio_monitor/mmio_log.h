// MMIO日志记录头文件
// 定义MMIO访问日志的数据结构和相关常量

#ifndef MMIO_LOG_H  // 防止头文件重复包含
#define MMIO_LOG_H

#include <stdint.h>  // 标准整数类型定义

// 如果未定义配置中的环形缓冲区大小，则使用默认值1024
#ifndef CONFIG_MMIO_RING_SIZE
#define CONFIG_MMIO_RING_SIZE 1024  // 默认环形缓冲区大小：1024个条目
#endif

#define MMIO_RING_SIZE CONFIG_MMIO_RING_SIZE        // 环形缓冲区大小（必须是2的幂）
#define MMIO_RING_MASK (MMIO_RING_SIZE - 1)         // 环形缓冲区掩码，用于快速取模运算

// MMIO操作类型枚举
typedef enum {
    MMIO_READ = 0,   // MMIO读取操作
    MMIO_WRITE = 1   // MMIO写入操作
} mmio_type_t;

// MMIO日志条目结构体
// 记录一次MMIO访问的详细信息
typedef struct {
    uint64_t ts_us;        // 时间戳（微秒）
    uint16_t task_id;      // 任务ID（进程ID）
    uint32_t pc;           // 程序计数器（调用者地址）
    uint8_t  type;         // 操作类型（读取或写入）
    uint32_t addr;         // 访问的MMIO地址
    uint8_t  size;         // 访问的数据大小（字节）
    uint32_t val_before;   // 操作前的值（仅对写入有效）
    uint32_t val_after;    // 操作后的值
    uint32_t seq;          // 序列号，用于标识访问顺序
} mmio_log_entry_t;

// 函数声明
void mmio_ring_init(void);                                    // 初始化MMIO环形缓冲区
int  mmio_ring_push(const mmio_log_entry_t *e);              // 向环形缓冲区推送日志条目
int  mmio_ring_pop(mmio_log_entry_t *e);                     // 从环形缓冲区弹出日志条目
uint32_t mmio_next_seq(void);                                 // 获取下一个序列号

#endif  // MMIO_LOG_H
