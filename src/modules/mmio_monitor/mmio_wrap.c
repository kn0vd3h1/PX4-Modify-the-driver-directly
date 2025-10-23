/*
 * mmio_wrap.c
 * 提供 mmio_mon_getreg*和putreg*，在调用处记录日志元数据并入队（非阻塞）。
 * 注意：避免在此函数中做可能有副作用的寄存器读（针对特殊寄存器需要单独处理）。
 *
 * 提供MMIO监控包装函数，用于替换原始的寄存器访问函数，
 * 在每次访问时记录详细的元数据信息并加入日志队列
 */

// 包含MMIO包装函数头文件
#include "mmio_wrap.h"
// 包含NuttX时钟相关头文件
#include <nuttx/clock.h>
// 包含系统时间相关头文件
#include <sys/time.h>
// 包含Unix标准库
#include <unistd.h>
// 包含标准输入输出头文件
#include <stdio.h>

// 原始访问宏（用于实际硬件访问，避免循环调用）
// 定义8位寄存器直接读取宏，避免通过监控函数调用
#define DIRECT_GETREG8(a)     (*(volatile uint8_t *)(a))
// 定义8位寄存器直接写入宏，避免通过监控函数调用
#define DIRECT_PUTREG8(v,a)   (*(volatile uint8_t *)(a) = (v))
// 定义16位寄存器直接读取宏，避免通过监控函数调用
#define DIRECT_GETREG16(a)    (*(volatile uint16_t *)(a))
// 定义16位寄存器直接写入宏，避免通过监控函数调用
#define DIRECT_PUTREG16(v,a)  (*(volatile uint16_t *)(a) = (v))
// 定义32位寄存器直接读取宏，避免通过监控函数调用
#define DIRECT_GETREG32(a)    (*(volatile uint32_t *)(a))
// 定义32位寄存器直接写入宏，避免通过监控函数调用
#define DIRECT_PUTREG32(v,a)  (*(volatile uint32_t *)(a) = (v))


/* helper functions to get current time and pid and lr */
// 辅助函数：获取当前时间（微秒）
static inline uint64_t now_us(void)
{
    // 定义时间结构体
    struct timespec ts;
    // 获取实时时钟时间
    clock_gettime(CLOCK_REALTIME, &ts);
    // 将秒和纳秒转换为微秒并返回
    return (uint64_t)ts.tv_sec * 1000000ULL + ts.tv_nsec / 1000;
}

// 辅助函数：获取当前任务ID
static inline uint16_t current_task_id(void)
{
    /* best-effort: use getpid() in NuttX */
    // 在NuttX中使用getpid()获取进程ID作为任务ID
    return (uint16_t)getpid();
}

// 辅助函数：获取调用者程序计数器（PC）
static inline uint32_t get_caller_pc(void)
{
    // 定义链接寄存器变量
    uint32_t lr;
    // 使用内联汇编获取链接寄存器（LR）的值
    __asm volatile("mov %0, lr" : "=r"(lr));
    // 返回链接寄存器值
    return lr;
}

/* forward declare writer start function in mmio_writer.c */
// 前向声明mmio_writer.c中的writer启动函数
int mmio_writer_start(void);

// MMIO监控初始化函数
int mmio_monitor_init(void)
{
    // 初始化MMIO日志系统
    mmio_log_init();
    // 启动MMIO写入器任务
    mmio_writer_start();
    // 返回0表示成功
    return 0;
}

// 监控包装函数：8位寄存器读取
uint8_t mmio_mon_getreg8(uintptr_t addr)
{
    // 使用直接访问宏读取8位寄存器值
    uint8_t val = DIRECT_GETREG8(addr);

    // 频率限制，防止系统过载（暂时禁用进行测试）
    // static uint32_t last_log_time = 0;
    // uint32_t current_time = now_us() / 1000;
    // if (current_time - last_log_time < 1) {
    //     return val;
    // }
    // last_log_time = current_time;

    // 记录访问日志
    // 创建日志条目结构体
    mmio_log_entry_t e = {
        .timestamp = now_us(),           // 当前时间戳（微秒）
        .task_id = current_task_id(),    // 当前任务ID
        .pc = get_caller_pc(),           // 调用者程序计数器
        .type = MMIO_READ,               // 操作类型：读取
        .addr = (uint32_t)addr,          // 访问地址
        .size = 1,                       // 访问大小：1字节
        .val_before = 0,                 // 读取前值（读取操作为0）
        .val_after = (uint32_t)val,      // 读取后值
        .seq = mmio_next_seq()           // 序列号
    };
    // 将日志条目推入队列
    mmio_log_push(&e);

    // 返回读取的值
    return val;
}


// 监控包装函数：16位寄存器读取
uint16_t mmio_mon_getreg16(uintptr_t addr)
{
    // 直接读取16位寄存器值
    uint16_t val = *(volatile uint16_t *)addr;

    /* 限制监控频率，防止系统过载（暂时禁用进行测试） */
    // static uint32_t last_log_time = 0;
    // uint32_t current_time = now_us() / 1000;
    // if (current_time - last_log_time < 1) {
    //     return val;
    // }
    // last_log_time = current_time;

    // 创建日志条目结构体
    mmio_log_entry_t e = {
        .timestamp = now_us(),           // 当前时间戳（微秒）
        .task_id = current_task_id(),    // 当前任务ID
        .pc = get_caller_pc(),           // 调用者程序计数器
        .type = MMIO_READ,               // 操作类型：读取
        .addr = (uint32_t)addr,          // 访问地址
        .size = 2,                       // 访问大小：2字节
        .val_before = 0,                 // 读取前值（读取操作为0）
        .val_after = (uint32_t)val,      // 读取后值
        .seq = mmio_next_seq()           // 序列号
    };
    // 将日志条目推入队列
    mmio_log_push(&e);
    // 返回读取的值
    return val;
}

// 监控包装函数：32位寄存器读取
uint32_t mmio_mon_getreg32(uintptr_t addr)
{
    // 直接读取32位寄存器值
    uint32_t val = *(volatile uint32_t *)addr;

    /* 限制监控频率，防止系统过载（暂时禁用进行测试） */
    // static uint32_t last_log_time = 0;
    // uint32_t current_time = now_us() / 1000;
    // if (current_time - last_log_time < 1) {
    //     return val;
    // }
    // last_log_time = current_time;

    // 创建日志条目结构体
    mmio_log_entry_t e = {
        .timestamp = now_us(),           // 当前时间戳（微秒）
        .task_id = current_task_id(),    // 当前任务ID
        .pc = get_caller_pc(),           // 调用者程序计数器
        .type = MMIO_READ,               // 操作类型：读取
        .addr = (uint32_t)addr,          // 访问地址
        .size = 4,                       // 访问大小：4字节
        .val_before = 0,                 // 读取前值（读取操作为0）
        .val_after = val,                // 读取后值
        .seq = mmio_next_seq()           // 序列号
    };
    // 将日志条目推入队列
    mmio_log_push(&e);
    // 返回读取的值
    return val;
}

// 监控包装函数：8位寄存器写入
void mmio_mon_putreg8(uint8_t val, uintptr_t addr)
{
    // 记录写入前的值
    uint8_t val_before = DIRECT_GETREG8(addr);

    // 执行实际写入
    DIRECT_PUTREG8(val, addr);

    // 频率限制
    // 静态变量记录上次日志时间
    static uint32_t last_log_time = 0;
    // 获取当前时间（毫秒）
    uint32_t current_time = now_us() / 1000;
    // 如果距离上次记录不足1毫秒，直接返回
    if (current_time - last_log_time < 1) {
        return;
    }
    // 更新上次日志时间
    last_log_time = current_time;

    // 记录访问日志
    // 创建日志条目结构体
    mmio_log_entry_t e = {
        .timestamp = now_us(),           // 当前时间戳（微秒）
        .task_id = current_task_id(),    // 当前任务ID
        .pc = get_caller_pc(),           // 调用者程序计数器
        .type = MMIO_WRITE,              // 操作类型：写入
        .addr = (uint32_t)addr,          // 访问地址
        .size = 1,                       // 访问大小：1字节
        .val_before = (uint32_t)val_before, // 写入前值
        .val_after = (uint32_t)val,      // 写入后值
        .seq = mmio_next_seq()           // 序列号
    };
    // 将日志条目推入队列
    mmio_log_push(&e);
}

// 监控包装函数：16位寄存器写入
void mmio_mon_putreg16(uint16_t val, uintptr_t addr)
{
    // 直接写入16位寄存器值
    *(volatile uint16_t *)addr = val;

    /* 限制监控频率，防止系统过载（暂时禁用进行测试） */
    // static uint32_t last_log_time = 0;
    // uint32_t current_time = now_us() / 1000;
    // if (current_time - last_log_time < 1) {
    //     return;
    // }
    // last_log_time = current_time;

    // 创建日志条目结构体
    mmio_log_entry_t e = {
        .timestamp = now_us(),           // 当前时间戳（微秒）
        .task_id = current_task_id(),    // 当前任务ID
        .pc = get_caller_pc(),           // 调用者程序计数器
        .type = MMIO_WRITE,              // 操作类型：写入
        .addr = (uint32_t)addr,          // 访问地址
        .size = 2,                       // 访问大小：2字节
        .val_before = 0,                 // 写入前值（未记录）
        .val_after = (uint32_t)val,      // 写入后值
        .seq = mmio_next_seq()           // 序列号
    };
    // 将日志条目推入队列
    mmio_log_push(&e);
}

// 监控包装函数：32位寄存器写入
void mmio_mon_putreg32(uint32_t val, uintptr_t addr)
{
    // 直接写入32位寄存器值
    *(volatile uint32_t *)addr = val;

    /* 限制监控频率，防止系统过载（暂时禁用进行测试） */
    // static uint32_t last_log_time = 0;
    // uint32_t current_time = now_us() / 1000;
    // if (current_time - last_log_time < 1) {
    //     return;
    // }
    // last_log_time = current_time;

    // 创建日志条目结构体
    mmio_log_entry_t e = {
        .timestamp = now_us(),           // 当前时间戳（微秒）
        .task_id = current_task_id(),    // 当前任务ID
        .pc = get_caller_pc(),           // 调用者程序计数器
        .type = MMIO_WRITE,              // 操作类型：写入
        .addr = (uint32_t)addr,          // 访问地址
        .size = 4,                       // 访问大小：4字节
        .val_before = 0,                 // 写入前值（未记录）
        .val_after = val,                // 写入后值
        .seq = mmio_next_seq()           // 序列号
    };
    // 将日志条目推入队列
    mmio_log_push(&e);
}
