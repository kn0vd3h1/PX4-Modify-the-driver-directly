// 包含MMIO日志头文件
#include "mmio_log.h"
// 包含字符串操作函数
#include <string.h>
// 包含NuttX中断相关头文件
#include <nuttx/irq.h>
// 包含原子操作头文件
#include <stdatomic.h>

// 全局环形缓冲区数组，存储MMIO日志条目
static mmio_log_entry_t g_ring[MMIO_RING_SIZE];
// 全局环形缓冲区头指针（volatile确保多线程安全）
static volatile uint32_t g_head = 0;
// 全局环形缓冲区尾指针（volatile确保多线程安全）
static volatile uint32_t g_tail = 0;
// 全局序列号计数器（原子操作确保线程安全）
static atomic_uint_fast32_t g_seq = 0;
// 全局总访问计数器（原子操作确保线程安全）
static atomic_uint_fast32_t g_total_count = 0;

// MMIO日志系统初始化函数
int mmio_log_init(void)
{
    // 进入临界区，禁用中断
    irqstate_t flags = enter_critical_section();
    // 初始化头尾指针为0
    g_head = g_tail = 0;
    // 将环形缓冲区清零
    memset((void*)g_ring, 0, sizeof(g_ring));
    // 初始化序列号为0（使用顺序一致性内存序）
    atomic_store_explicit(&g_seq, 0, memory_order_seq_cst);
    // 初始化总访问计数器为0（使用顺序一致性内存序）
    atomic_store_explicit(&g_total_count, 0, memory_order_seq_cst);
    // 离开临界区，恢复中断
    leave_critical_section(flags);
    // 返回0表示成功
    return 0;
}

// 将日志条目推入环形缓冲区
int mmio_log_push(const mmio_log_entry_t *e)
{
    // 初始化返回值为失败
    int ret = -1;
    // 进入临界区，禁用中断
    irqstate_t flags = enter_critical_section();
    // 获取当前头指针
    uint32_t h = g_head;
    // 计算下一个头指针位置（使用掩码实现环形）
    uint32_t n = (h + 1) & MMIO_RING_MASK;
    // 检查环形缓冲区是否已满
    if (n != g_tail) {
        // 将日志条目复制到环形缓冲区
        g_ring[h] = *e;
        // 更新头指针
        g_head = n;
        // 增加总访问计数器（使用顺序一致性内存序）
        atomic_fetch_add_explicit(&g_total_count, 1, memory_order_seq_cst);
        // 设置返回值为成功
        ret = 0;
    }
    // 离开临界区，恢复中断
    leave_critical_section(flags);
    // 返回操作结果
    return ret;
}

// 从环形缓冲区取出日志条目
int mmio_log_pop(mmio_log_entry_t *e)
{
    // 初始化返回值为失败
    int ret = -1;
    // 进入临界区，禁用中断
    irqstate_t flags = enter_critical_section();
    // 获取当前尾指针
    uint32_t t = g_tail;
    // 检查环形缓冲区是否为空
    if (t != g_head) {
        // 将日志条目从环形缓冲区复制出来
        *e = g_ring[t];
        // 更新尾指针（使用掩码实现环形）
        g_tail = (t + 1) & MMIO_RING_MASK;
        // 设置返回值为成功
        ret = 0;
    }
    // 离开临界区，恢复中断
    leave_critical_section(flags);
    // 返回操作结果
    return ret;
}

// 获取下一个单调递增序列号
uint32_t mmio_next_seq(void)
{
    // 原子递增序列号并返回递增后的值（使用顺序一致性内存序）
    return (uint32_t)atomic_fetch_add_explicit(&g_seq, 1u, memory_order_seq_cst) + 1u;
}

// 获取当前已记录的日志条目数量
uint32_t mmio_get_log_count(void)
{
    // 返回总访问次数（使用顺序一致性内存序）
    return (uint32_t)atomic_load_explicit(&g_total_count, memory_order_seq_cst);
}
