// MMIO日志记录功能实现
// 提供环形缓冲区来记录MMIO访问日志，支持多线程安全操作

#include "mmio_log.h"    // 包含MMIO日志相关定义
#include <string.h>      // 字符串操作库
#include <nuttx/irq.h>   // NuttX中断控制库

// 环形缓冲区存储数组，存储MMIO日志条目
static mmio_log_entry_t ring[MMIO_RING_SIZE];
// 环形缓冲区头指针（下一个写入位置）
static volatile uint32_t head = 0;
// 环形缓冲区尾指针（下一个读取位置）
static volatile uint32_t tail = 0;
// 序列号计数器，用于标识日志条目的顺序
static volatile uint32_t seq = 0;

// 初始化MMIO环形缓冲区
// 清空缓冲区并重置所有指针和计数器
void mmio_ring_init(void)
{
    irqstate_t flags = enter_critical_section();  // 进入临界区，禁用中断
    head = tail = 0;                              // 重置头尾指针
    seq = 0;                                      // 重置序列号计数器
    memset((void *)ring, 0, sizeof(ring));        // 清空整个环形缓冲区
    leave_critical_section(flags);                // 离开临界区，恢复中断
}

// 向环形缓冲区推送一个MMIO日志条目
// 参数：e - 指向要推送的日志条目的指针
// 返回值：0表示成功，-1表示缓冲区已满
int mmio_ring_push(const mmio_log_entry_t *e)
{
    irqstate_t flags = enter_critical_section();  // 进入临界区，禁用中断
    uint32_t h = head;                            // 保存当前头指针
    uint32_t n = (h + 1) & MMIO_RING_MASK;        // 计算下一个写入位置
    if (n == tail) {                              // 检查缓冲区是否已满
        leave_critical_section(flags);            // 离开临界区
        return -1;                                // 返回失败状态
    }
    ring[h] = *e;                                 // 将日志条目复制到缓冲区
    head = n;                                     // 更新头指针
    leave_critical_section(flags);                // 离开临界区，恢复中断
    return 0;                                     // 返回成功状态
}

// 从环形缓冲区弹出一个MMIO日志条目
// 参数：e - 指向存储弹出日志条目的指针
// 返回值：0表示成功，-1表示缓冲区为空
int mmio_ring_pop(mmio_log_entry_t *e)
{
    irqstate_t flags = enter_critical_section();  // 进入临界区，禁用中断
    uint32_t t = tail;                            // 保存当前尾指针
    if (t == head) {                              // 检查缓冲区是否为空
        leave_critical_section(flags);            // 离开临界区
        return -1;                                // 返回失败状态
    }
    *e = ring[t];                                 // 将日志条目复制到输出参数
    tail = (t + 1) & MMIO_RING_MASK;              // 更新尾指针
    leave_critical_section(flags);                // 离开临界区，恢复中断
    return 0;                                     // 返回成功状态
}

// 获取下一个序列号
// 使用原子操作递增序列号计数器
// 返回值：递增后的序列号
uint32_t mmio_next_seq(void)
{
    return __atomic_add_fetch(&seq, 1, __ATOMIC_SEQ_CST);  // 原子递增操作，使用顺序一致性内存模型
}
