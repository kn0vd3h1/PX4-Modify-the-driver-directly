// MMIO日志头文件保护宏
#ifndef MMIO_LOG_H
#define MMIO_LOG_H

// 包含标准整数类型定义
#include <stdint.h>
// 包含标准大小定义
#include <stddef.h>

// 环形缓冲区大小定义
#ifndef MMIO_RING_SIZE
// 减少环形缓冲区大小，从1024减少到64，以节省内存
#define MMIO_RING_SIZE 64   /* 减少环形缓冲区大小，从1024减少到64 */
#endif

// 环形缓冲区掩码，用于快速计算索引
#define MMIO_RING_MASK (MMIO_RING_SIZE - 1)

// MMIO操作类型枚举
typedef enum {
    MMIO_READ = 0,    // 读取操作
    MMIO_WRITE = 1    // 写入操作
} mmio_type_t;

// MMIO日志条目结构体
typedef struct {
    uint64_t timestamp;    // 时间戳（微秒）
    uint16_t task_id;     // 任务ID或进程ID
    uint32_t pc;          // 调用者程序计数器（尽力而为）
    uint8_t  type;        // 操作类型（读取/写入）
    uint32_t addr;        // MMIO访问地址
    uint8_t  size;        // 访问字节数
    uint32_t val_before;  // 操作前的值
    uint32_t val_after;   // 操作后的值
    uint32_t seq;         // 序列号
} mmio_log_entry_t;

/* 初始化（创建 writer 任务 等），返回 0 成功 */
// MMIO日志系统初始化函数
// 初始化环形缓冲区和相关数据结构
// 返回值：0表示成功，-1表示失败
int mmio_log_init(void);

/* 非阻塞入队；0 success, -1 if ring full */
// 将日志条目推入环形缓冲区
// 参数：e - 指向日志条目的指针
// 返回值：0表示成功，-1表示环形缓冲区已满
int mmio_log_push(const mmio_log_entry_t *e);

/* 非阻塞出队；0 success, -1 if empty */
// 从环形缓冲区取出日志条目
// 参数：e - 指向存储日志条目的指针
// 返回值：0表示成功，-1表示环形缓冲区为空
int mmio_log_pop(mmio_log_entry_t *e);

/* get monotonic seq */
// 获取下一个单调递增序列号
// 返回值：下一个序列号
uint32_t mmio_next_seq(void);

/* get current log count */
// 获取当前已记录的日志条目数量
// 返回值：当前日志计数
uint32_t mmio_get_log_count(void);

// 头文件保护宏结束
#endif /* MMIO_LOG_H */
