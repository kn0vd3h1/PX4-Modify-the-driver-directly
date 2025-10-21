/*
 * mmio_wrap.c
 *
 * MMIO 访问包装函数实现
 * 提供安全的 MMIO 访问接口，并记录所有访问操作到日志中
 *
 * 支持：8/16/32 位读写与修改 (modreg)
 *
 * 行为说明：
 *  - 默认情况下 write 不读取写前值以避免触发读取副作用（比如清中断位）。
 *    如果需要记录写前值（且你确定目标寄存器可安全读取），
 *    编译时定义 CONFIG_MMIO_READ_BEFORE（例如在 board config 或编译命令中加 -DCONFIG_MMIO_READ_BEFORE）。
 *
 *  - 函数被标记为 noinline，以便在替换系统级宏时行为稳定。
 */

 #include "mmio_wrap.h"  // 包含MMIO包装函数头文件
 #include "mmio_log.h"   // 包含MMIO日志相关定义

 #include <nuttx/clock.h>  // NuttX时钟相关库
 #include <nuttx/sched.h>  // NuttX调度器库
 #include <sys/time.h>     // 系统时间库
 #include <unistd.h>       // Unix标准库
 #include <stdint.h>       // 标准整数类型定义

 /* 获取当前时间（微秒） */
 static inline uint64_t now_us(void)  // 内联函数：获取当前时间戳
 {
     struct timespec ts;                                    // 时间结构体变量
     clock_gettime(CLOCK_MONOTONIC, &ts);                   // 获取单调时钟时间（系统启动后经过的时间）
     return (uint64_t)ts.tv_sec * 1000000ULL + ts.tv_nsec / 1000;  // 将秒和纳秒转换为微秒
 }

 /* 获取当前任务ID（进程ID 作为近似） */
 static inline uint16_t current_task_id(void)  // 内联函数：获取当前任务ID
 {
     return (uint16_t)getpid();  // 获取当前进程ID并转换为16位整数
 }

 /* 获取调用者 LR（近似 PC） */
 static inline uint32_t get_caller_lr(void)  // 内联函数：获取调用者链接寄存器
 {
     uint32_t lr;                                    // 链接寄存器变量
     __asm volatile ("mov %0, lr" : "=r"(lr));       // ARM汇编：将链接寄存器值移动到变量
     return lr;                                       // 返回链接寄存器值（近似程序计数器）
 }

 /* -----------------------------
  * 辅助：记录条目并推入环形缓冲
  * ----------------------------- */
 static inline void mmio_log_push_common(mmio_log_entry_t *e)  // 内联函数：通用日志推送
 {
     e->seq = mmio_next_seq();  // 设置日志条目的序列号
     /* 非阻塞推入环形缓冲，失败则丢弃（避免阻塞实时路径） */
     (void)mmio_ring_push(e);   // 尝试推送到环形缓冲区，忽略返回值
 }

 /* -----------------------------
 * 8-bit / 16-bit / 32-bit 读写实现
 * 标记为 noinline 避免编译器内联
 * ----------------------------- */
 extern bool g_mmio_monitor_ready; // 在 mmio_monitor.c 中定义

/* HW_READ32/HW_WRITE32函数实现，用于NuttX内核GPIO驱动 */
uint32_t HW_READ32(uintptr_t addr)
{
    return mmio_read32(addr);
}

void HW_WRITE32(uintptr_t addr, uint32_t val)
{
    mmio_write32(val, addr);
}

 /* 8-bit read */
 __attribute__((noinline))  // 编译器属性：禁止内联优化
 uint8_t mmio_read8(uintptr_t addr)  // 8位MMIO读取函数
 {
     uint8_t val = *((volatile uint8_t *)addr);  // 执行实际的8位MMIO读取操作

     mmio_log_entry_t e;                        // 创建日志条目结构体
     e.ts_us = now_us();                        // 记录当前时间戳（微秒）
     e.task_id = current_task_id();             // 记录当前任务ID
     e.pc = get_caller_lr();                    // 记录调用者地址
     e.type = MMIO_READ;                        // 设置操作类型为读取
     e.addr = (uint32_t)addr;                   // 记录访问的地址
     e.size = 1;                                // 记录访问的数据大小（1字节）
     e.val_before = 0;                          // 读取操作前值为0
     e.val_after = (uint32_t)val;               // 记录读取到的值

     mmio_log_push_common(&e);                  // 推送日志条目到环形缓冲区
     return val;                                // 返回读取到的8位值
 }

 /* 16-bit read */
 __attribute__((noinline))  // 编译器属性：禁止内联优化
 uint16_t mmio_read16(uintptr_t addr)  // 16位MMIO读取函数
 {
     uint16_t val = *((volatile uint16_t *)addr);  // 执行实际的16位MMIO读取操作

     mmio_log_entry_t e;                         // 创建日志条目结构体
     e.ts_us = now_us();                         // 记录当前时间戳（微秒）
     e.task_id = current_task_id();              // 记录当前任务ID
     e.pc = get_caller_lr();                     // 记录调用者地址
     e.type = MMIO_READ;                         // 设置操作类型为读取
     e.addr = (uint32_t)addr;                    // 记录访问的地址
     e.size = 2;                                 // 记录访问的数据大小（2字节）
     e.val_before = 0;                           // 读取操作前值为0
     e.val_after = (uint32_t)val;                // 记录读取到的值

     mmio_log_push_common(&e);                   // 推送日志条目到环形缓冲区
     return val;                                 // 返回读取到的16位值
 }

 /* 32-bit read */
 __attribute__((noinline))  // 编译器属性：禁止内联优化
 uint32_t mmio_read32(uintptr_t addr)  // 32位MMIO读取函数
 {
     uint32_t val = *((volatile uint32_t *)addr);  // 执行实际的32位MMIO读取操作

     mmio_log_entry_t e;                          // 创建日志条目结构体
     e.ts_us = now_us();                          // 记录当前时间戳（微秒）
     e.task_id = current_task_id();               // 记录当前任务ID
     e.pc = get_caller_lr();                      // 记录调用者地址
     e.type = MMIO_READ;                          // 设置操作类型为读取
     e.addr = (uint32_t)addr;                     // 记录访问的地址
     e.size = 4;                                  // 记录访问的数据大小（4字节）
     e.val_before = 0;                            // 读取操作前值为0
     e.val_after = val;                           // 记录读取到的值

     mmio_log_push_common(&e);                    // 推送日志条目到环形缓冲区
     return val;                                  // 返回读取到的32位值
 }

 /* -----------------------------
  * 写操作：默认不读取写前值以避免副作用
  * 若你需要写前值，定义 CONFIG_MMIO_READ_BEFORE
  * ----------------------------- */

/* 8-bit write */
__attribute__((noinline))  // 编译器属性：禁止内联优化
void mmio_write8(uint8_t val, uintptr_t addr)  // 8位MMIO写入函数
 {
     uint32_t before = 0;  // 写入前的值，默认为0
 #ifdef CONFIG_MMIO_READ_BEFORE  // 如果定义了读取写前值配置
     before = (uint32_t)(*((volatile uint8_t *)addr));  // 读取写入前的8位值
 #endif

     *((volatile uint8_t *)addr) = val;  // 执行实际的8位MMIO写入操作

     mmio_log_entry_t e;                        // 创建日志条目结构体
     e.ts_us = now_us();                        // 记录当前时间戳（微秒）
     e.task_id = current_task_id();             // 记录当前任务ID
     e.pc = get_caller_lr();                    // 记录调用者地址
     e.type = MMIO_WRITE;                       // 设置操作类型为写入
     e.addr = (uint32_t)addr;                   // 记录访问的地址
     e.size = 1;                                // 记录访问的数据大小（1字节）
     e.val_before = before;                     // 记录写入前的值
     e.val_after = (uint32_t)val;               // 记录写入后的值

     mmio_log_push_common(&e);                  // 推送日志条目到环形缓冲区
 }

/* 16-bit write */
__attribute__((noinline))  // 编译器属性：禁止内联优化
void mmio_write16(uint16_t val, uintptr_t addr)  // 16位MMIO写入函数
 {
     uint32_t before = 0;  // 写入前的值，默认为0
 #ifdef CONFIG_MMIO_READ_BEFORE  // 如果定义了读取写前值配置
     before = (uint32_t)(*((volatile uint16_t *)addr));  // 读取写入前的16位值
 #endif

     *((volatile uint16_t *)addr) = val;  // 执行实际的16位MMIO写入操作

     mmio_log_entry_t e;                        // 创建日志条目结构体
     e.ts_us = now_us();                        // 记录当前时间戳（微秒）
     e.task_id = current_task_id();             // 记录当前任务ID
     e.pc = get_caller_lr();                    // 记录调用者地址
     e.type = MMIO_WRITE;                       // 设置操作类型为写入
     e.addr = (uint32_t)addr;                   // 记录访问的地址
     e.size = 2;                                // 记录访问的数据大小（2字节）
     e.val_before = before;                     // 记录写入前的值
     e.val_after = (uint32_t)val;               // 记录写入后的值

     mmio_log_push_common(&e);                  // 推送日志条目到环形缓冲区
 }

/* 32-bit write */
__attribute__((noinline))  // 编译器属性：禁止内联优化
void mmio_write32(uint32_t val, uintptr_t addr)  // 32位MMIO写入函数
 {
     uint32_t before = 0;  // 写入前的值，默认为0
 #ifdef CONFIG_MMIO_READ_BEFORE  // 如果定义了读取写前值配置
     before = (uint32_t)(*((volatile uint32_t *)addr));  // 读取写入前的32位值
 #endif

     *((volatile uint32_t *)addr) = val;  // 执行实际的32位MMIO写入操作

     mmio_log_entry_t e;                        // 创建日志条目结构体
     e.ts_us = now_us();                        // 记录当前时间戳（微秒）
     e.task_id = current_task_id();             // 记录当前任务ID
     e.pc = get_caller_lr();                    // 记录调用者地址
     e.type = MMIO_WRITE;                       // 设置操作类型为写入
     e.addr = (uint32_t)addr;                   // 记录访问的地址
     e.size = 4;                                // 记录访问的数据大小（4字节）
     e.val_before = before;                     // 记录写入前的值
     e.val_after = val;                         // 记录写入后的值

     mmio_log_push_common(&e);                  // 推送日志条目到环形缓冲区
 }

 /* -----------------------------
  * modreg：按掩码修改寄存器（读-改-写）
  * 这些操作会读取寄存器；若寄存器读取会有副作用，应避免使用或在替换点做特殊处理
  * ----------------------------- */

 /* 8-bit modify */
 __attribute__((noinline))  // 编译器属性：禁止内联优化
 void mmio_modreg8(uint8_t v, uint8_t m, uintptr_t addr)  // 8位寄存器修改函数
 {
     uint8_t cur = *((volatile uint8_t *)addr);           // 读取当前8位寄存器值
     uint8_t next = (cur & (uint8_t)~m) | (v & m);        // 按掩码修改：清除掩码位，设置新值
     *((volatile uint8_t *)addr) = next;                  // 写入修改后的8位值

     mmio_log_entry_t e;                                  // 创建日志条目结构体
     e.ts_us = now_us();                                  // 记录当前时间戳（微秒）
     e.task_id = current_task_id();                       // 记录当前任务ID
     e.pc = get_caller_lr();                             // 记录调用者地址
     e.type = MMIO_WRITE;                                 // 设置操作类型为写入
     e.addr = (uint32_t)addr;                            // 记录访问的地址
     e.size = 1;                                         // 记录访问的数据大小（1字节）
     e.val_before = (uint32_t)cur;                       // 记录修改前的值
     e.val_after  = (uint32_t)next;                     // 记录修改后的值

     mmio_log_push_common(&e);                           // 推送日志条目到环形缓冲区
 }

 /* 16-bit modify */
 __attribute__((noinline))  // 编译器属性：禁止内联优化
 void mmio_modreg16(uint16_t v, uint16_t m, uintptr_t addr)  // 16位寄存器修改函数
 {
     uint16_t cur = *((volatile uint16_t *)addr);         // 读取当前16位寄存器值
     uint16_t next = (cur & (uint16_t)~m) | (v & m);      // 按掩码修改：清除掩码位，设置新值
     *((volatile uint16_t *)addr) = next;                // 写入修改后的16位值

     mmio_log_entry_t e;                                  // 创建日志条目结构体
     e.ts_us = now_us();                                  // 记录当前时间戳（微秒）
     e.task_id = current_task_id();                       // 记录当前任务ID
     e.pc = get_caller_lr();                             // 记录调用者地址
     e.type = MMIO_WRITE;                                 // 设置操作类型为写入
     e.addr = (uint32_t)addr;                            // 记录访问的地址
     e.size = 2;                                         // 记录访问的数据大小（2字节）
     e.val_before = (uint32_t)cur;                       // 记录修改前的值
     e.val_after  = (uint32_t)next;                     // 记录修改后的值

     mmio_log_push_common(&e);                           // 推送日志条目到环形缓冲区
 }

 /* 32-bit modify */
 __attribute__((noinline))  // 编译器属性：禁止内联优化
 void mmio_modreg32(uint32_t v, uint32_t m, uintptr_t addr)  // 32位寄存器修改函数
 {
     uint32_t cur = *((volatile uint32_t *)addr);         // 读取当前32位寄存器值
     uint32_t next = (cur & ~m) | (v & m);                // 按掩码修改：清除掩码位，设置新值
     *((volatile uint32_t *)addr) = next;                 // 写入修改后的32位值

     mmio_log_entry_t e;                                  // 创建日志条目结构体
     e.ts_us = now_us();                                  // 记录当前时间戳（微秒）
     e.task_id = current_task_id();                       // 记录当前任务ID
     e.pc = get_caller_lr();                             // 记录调用者地址
     e.type = MMIO_WRITE;                                 // 设置操作类型为写入
     e.addr = (uint32_t)addr;                            // 记录访问的地址
     e.size = 4;                                         // 记录访问的数据大小（4字节）
     e.val_before = cur;                                 // 记录修改前的值
     e.val_after  = next;                                // 记录修改后的值

     mmio_log_push_common(&e);                            // 推送日志条目到环形缓冲区
 }

 /* end of file */  // 文件结束标记
