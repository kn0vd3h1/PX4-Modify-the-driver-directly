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

// 批量弹出多个日志条目，减少临界区竞争
int mmio_log_pop_batch(mmio_log_entry_t *entries, int max_count)
{
    int count = 0;
    irqstate_t flags = enter_critical_section();

    // 批量取出多个条目
    while (count < max_count && g_tail != g_head) {
        uint32_t t = g_tail;
        entries[count] = g_ring[t];
        g_tail = (t + 1) & MMIO_RING_MASK;
        count++;
    }

    leave_critical_section(flags);
    return count;
}

// 获取当前缓冲区使用率
float mmio_log_get_usage_ratio(void)
{
    irqstate_t flags = enter_critical_section();
    uint32_t used = (g_head - g_tail) & MMIO_RING_MASK;
    leave_critical_section(flags);
    return (float)used / (float)MMIO_RING_SIZE;
}

// 双缓冲机制实现
static mmio_log_entry_t g_background_ring[MMIO_RING_SIZE];
static volatile uint32_t g_bg_head = 0;
static volatile uint32_t g_bg_tail = 0;
static volatile bool g_swap_pending = false;

// 检查是否需要交换缓冲区
bool mmio_log_should_swap(void)
{
    irqstate_t flags = enter_critical_section();
    uint32_t used = (g_head - g_tail) & MMIO_RING_MASK;
    leave_critical_section(flags);

    // 当主缓冲区使用率超过75%时触发交换
    return (used > (MMIO_RING_SIZE * 3 / 4)) && !g_swap_pending;
}

// 交换主缓冲区和后台缓冲区
void mmio_log_swap_buffers(void)
{
    irqstate_t flags = enter_critical_section();

    if (g_swap_pending) {
        leave_critical_section(flags);
        return;
    }

    g_swap_pending = true;

    // 交换头尾指针
    uint32_t temp_head = g_head;
    uint32_t temp_tail = g_tail;

    g_head = g_bg_head;
    g_tail = g_bg_tail;

    g_bg_head = temp_head;
    g_bg_tail = temp_tail;

    // 交换缓冲区数据 - 使用静态变量避免栈帧过大
    static mmio_log_entry_t temp_ring[MMIO_RING_SIZE];
    memcpy(temp_ring, g_ring, sizeof(g_ring));
    memcpy(g_ring, g_background_ring, sizeof(g_background_ring));
    memcpy(g_background_ring, temp_ring, sizeof(temp_ring));

    g_swap_pending = false;
    leave_critical_section(flags);
}

// 从后台缓冲区获取数据
int mmio_log_get_background_data(mmio_log_entry_t *entries, int max_count)
{
    int count = 0;
    irqstate_t flags = enter_critical_section();

    while (count < max_count && g_bg_tail != g_bg_head) {
        uint32_t t = g_bg_tail;
        entries[count] = g_background_ring[t];
        g_bg_tail = (t + 1) & MMIO_RING_MASK;
        count++;
    }

    leave_critical_section(flags);
    return count;
}

// 清空后台缓冲区
void mmio_log_clear_background_buffer(void)
{
    irqstate_t flags = enter_critical_section();
    g_bg_head = g_bg_tail = 0;
    memset(g_background_ring, 0, sizeof(g_background_ring));
    leave_critical_section(flags);
}
