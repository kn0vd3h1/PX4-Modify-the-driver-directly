// MMIO日志头文件保护宏
#ifndef MMIO_LOG_H
#define MMIO_LOG_H

// 包含标准整数类型定义
#include <stdint.h>
// 包含标准大小定义
#include <stddef.h>
// 包含布尔类型定义
#include <stdbool.h>

// 环形缓冲区大小定义
#ifndef MMIO_RING_SIZE
// 平衡内存使用和性能，使用适中的缓冲区大小
#define MMIO_RING_SIZE 128   /* 适中的环形缓冲区大小，平衡内存和性能 */
#endif

// 环形缓冲区掩码，用于快速计算索引
#define MMIO_RING_MASK (MMIO_RING_SIZE - 1)

// MMIO操作类型枚举
typedef enum {
    MMIO_READ = 0,    // 读取操作
    MMIO_WRITE = 1    // 写入操作
} mmio_type_t;

// MMIO总线/接口类型枚举（外设层级）
typedef enum {
    MMIO_IF_SPI = 0,        // SPI接口
    MMIO_IF_I2C = 1,        // I2C接口
    MMIO_IF_UART = 2,       // UART/USART接口
    MMIO_IF_CAN = 3,        // CAN接口
    MMIO_IF_USB = 4,        // USB接口
    MMIO_IF_TIM = 5,        // 定时器
    MMIO_IF_GPIO = 6,       // GPIO
    MMIO_IF_ADC = 7,        // ADC
    MMIO_IF_DMA = 8,        // DMA
    MMIO_IF_OTHER = 9       // 其他接口类型
} mmio_bus_type_t;

// MMIO日志条目结构体
typedef struct {
    uint32_t seq;           // 序号
    uint64_t timestamp;      // 时间戳（微秒）
    uint16_t task_id;       // 进程ID
    uint8_t  bus_type;      // 总线/接口类型
    uint32_t addr;          // 被访问的MMIO地址
    uint8_t  type;          // 访问类型（读取/写入）
    uint32_t pc;            // 程序计数器（触发访问的指令地址）
    uint8_t  size;          // 访问字节数
    uint32_t val_before;    // 操作前的值
    uint32_t val_after;     // 操作后的值
    float    frequency_hz;  // 单位时间访问频次（Hz）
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

/* 批量处理函数 */
/* 批量弹出多个日志条目，减少临界区竞争 */
int mmio_log_pop_batch(mmio_log_entry_t *entries, int max_count);

/* 获取当前缓冲区使用率 */
float mmio_log_get_usage_ratio(void);

/* 双缓冲机制函数 */
bool mmio_log_should_swap(void);
void mmio_log_swap_buffers(void);
int mmio_log_get_background_data(mmio_log_entry_t *entries, int max_count);
void mmio_log_clear_background_buffer(void);

// 头文件保护宏结束
#endif /* MMIO_LOG_H */
