# MMIO监控模块工作流程分析

## 概述

MMIO（Memory-Mapped I/O）监控模块是PX4飞控系统中用于监控和检测异常硬件访问行为的安全模块。该模块通过拦截所有MMIO访问操作，记录详细的访问日志，并实时分析访问模式来检测潜在的攻击行为。

## 模块架构

### 核心组件

1. **mmio_wrap** - MMIO访问包装层
2. **mmio_log** - 日志记录系统
3. **mmio_monitor** - 监控分析引擎
4. **mmio_attack_sim** - 攻击模拟工具

### 文件结构

```
src/modules/mmio_monitor/
├── CMakeLists.txt          # 构建配置
├── Kconfig                 # 内核配置选项
├── mmio_wrap.h/.c          # MMIO访问包装函数
├── mmio_log.h/.c           # 日志记录系统
├── mmio_monitor.h/.c       # 监控主程序
├── mmio_attack_sim.c       # 攻击模拟程序
└── parse_mmio_logs.py     # 日志分析脚本
```

## 工作流程详解

### 1. 初始化阶段

#### 1.1 模块启动
```c
// mmio_monitor.c
__EXPORT int mmio_monitor_main(int argc, char *argv[])
{
    printf("[mmio_monitor] started.\n");
    mmio_ring_init();  // 初始化环形缓冲区
    // ...
}
```

#### 1.2 环形缓冲区初始化
```c
// mmio_log.c
void mmio_ring_init(void)
{
    irqstate_t flags = enter_critical_section();
    head = tail = 0;                    // 重置指针
    seq = 0;                            // 重置序列号
    memset((void *)ring, 0, sizeof(ring)); // 清空缓冲区
    leave_critical_section(flags);
}
```

**关键特性：**
- 使用中断禁用确保原子操作
- 环形缓冲区大小可配置（默认1024）
- 支持多线程安全访问

### 2. MMIO访问拦截

#### 2.1 访问包装机制

所有MMIO访问都通过包装函数进行拦截：

```c
// mmio_wrap.c
uint32_t mmio_read32(uint32_t addr)
{
    uint32_t val = *((volatile uint32_t *)addr);  // 执行实际读取
    // 记录访问日志
    mmio_log_entry_t e;
    e.ts_us = now_us();           // 时间戳
    e.task_id = current_task_id(); // 任务ID
    e.pc = get_caller_pc();       // 调用者地址
    e.type = MMIO_READ;           // 操作类型
    e.addr = addr;                // 访问地址
    e.size = 4;                    // 数据大小
    e.val_before = 0;              // 读取前值
    e.val_after = val;            // 读取后值
    e.seq = mmio_next_seq();      // 序列号
    mmio_ring_push(&e);           // 推送到缓冲区
    return val;
}
```

#### 2.2 便捷宏定义

```c
// mmio_wrap.h
#define HW_READ32(a)  mmio_read32((uint32_t)(a))
#define HW_WRITE32(a,v) mmio_write32((uint32_t)(a),(uint32_t)(v))
```

**设计优势：**
- 透明拦截：无需修改现有代码
- 完整记录：捕获所有访问细节
- 低开销：最小化性能影响

### 3. 日志记录系统

#### 3.1 日志条目结构

```c
// mmio_log.h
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
```

#### 3.2 环形缓冲区操作

**推送操作：**
```c
int mmio_ring_push(const mmio_log_entry_t *e)
{
    irqstate_t flags = enter_critical_section();
    uint32_t h = head;
    uint32_t n = (h + 1) & MMIO_RING_MASK;  // 计算下一个位置
    if (n == tail) {                         // 检查缓冲区是否已满
        leave_critical_section(flags);
        return -1;                           // 缓冲区满，返回失败
    }
    ring[h] = *e;                            // 复制日志条目
    head = n;                                // 更新头指针
    leave_critical_section(flags);
    return 0;                                // 成功
}
```

**弹出操作：**
```c
int mmio_ring_pop(mmio_log_entry_t *e)
{
    irqstate_t flags = enter_critical_section();
    uint32_t t = tail;
    if (t == head) {                         // 检查缓冲区是否为空
        leave_critical_section(flags);
        return -1;                           // 缓冲区空，返回失败
    }
    *e = ring[t];                            // 复制日志条目
    tail = (t + 1) & MMIO_RING_MASK;         // 更新尾指针
    leave_critical_section(flags);
    return 0;                                // 成功
}
```

### 4. 监控分析引擎

#### 4.1 异常检测算法

```c
// mmio_monitor.c
#define ALERT_THRESHOLD 200   // 报警阈值：每秒同地址写入超过此数量
#define WINDOW_MS       1000  // 时间窗口：1000毫秒

static void update_stat(uint32_t addr, uint64_t ts)
{
    for (int i = 0; i < stat_count; i++) {
        if (stats[i].addr == addr) {
            // 检查时间窗口
            if (ts - stats[i].last_ts > WINDOW_MS * 1000ULL) {
                stats[i].count = 0;      // 重置计数器
                stats[i].last_ts = ts;   // 更新时间戳
            }
            stats[i].count++;           // 增加计数
            // 检查是否超过阈值
            if (stats[i].count > ALERT_THRESHOLD) {
                printf("[ALERT] MMIO flood at 0x%08lx count=%lu\n",
                       (unsigned long)addr, (unsigned long)stats[i].count);
            }
            return;
        }
    }
    // 添加新地址统计
    if (stat_count < 128) {
        stats[stat_count++] = (addr_stat_t){.addr = addr, .count = 1, .last_ts = ts};
    }
}
```

#### 4.2 主监控循环

```c
void process_entry(const mmio_log_entry_t *e)
{
    if (e->type == MMIO_WRITE) {           // 只监控写入操作
        update_stat(e->addr, e->ts_us);    // 更新统计信息
    }
}

// 主循环
while (1) {
    if (mmio_ring_pop(&e) == 0) {         // 尝试获取日志条目
        process_entry(&e);                // 处理日志条目
    } else {
        usleep(5000);                    // 缓冲区为空时休眠5ms
    }
}
```

### 5. 攻击模拟与测试

#### 5.1 攻击模拟程序

```c
// mmio_attack_sim.c
__EXPORT int mmio_attack_sim_main(int argc, char *argv[])
{
    printf("[mmio_attack_sim] starting simulated MMIO attack...\n");

    for (int i = 0; i < 1000; i++) {
        HW_WRITE32(TEST_ADDR, i);         // 向测试地址写入
        usleep(1000);                    // 1kHz频率
    }

    printf("[mmio_attack_sim] done.\n");
    return 0;
}
```

**测试场景：**
- 目标地址：0x40010000U（STM32F4 GPIOA基地址）
- 攻击模式：高频写入（1kHz）
- 攻击强度：1000次连续写入

#### 5.2 日志分析工具

```python
# parse_mmio_logs.py
import csv
from collections import Counter

with open("mmio_log.csv") as f:
    reader = csv.DictReader(f)
    addrs = [int(row["addr"], 16) for row in reader]

c = Counter(addrs)
for addr, cnt in c.most_common(10):
    print(f"0x{addr:08X}: {cnt} accesses")
```

## 数据流图

```mermaid
graph TD
    A[应用程序] --> B[HW_READ32/HW_WRITE32宏]
    B --> C[mmio_read32/mmio_write32函数]
    C --> D[实际MMIO访问]
    C --> E[创建日志条目]
    E --> F[mmio_ring_push]
    F --> G[环形缓冲区]
    G --> H[mmio_ring_pop]
    H --> I[mmio_monitor主循环]
    I --> J[process_entry]
    J --> K[update_stat]
    K --> L{超过阈值?}
    L -->|是| M[输出报警]
    L -->|否| N[继续监控]

    O[mmio_attack_sim] --> B
    P[parse_mmio_logs.py] --> Q[分析CSV日志]
```

## 关键特性

### 1. 实时监控
- 低延迟日志记录
- 实时异常检测
- 即时报警输出

### 2. 高性能设计
- 环形缓冲区避免内存分配
- 原子操作保证线程安全
- 最小化性能开销

### 3. 可配置性
- 缓冲区大小可调
- 报警阈值可配置
- 支持用户空间运行

### 4. 完整性保证
- 记录所有MMIO访问
- 包含完整上下文信息
- 支持离线分析

## 安全机制

### 1. 攻击检测
- **频率分析**：检测异常高频访问
- **模式识别**：识别可疑访问模式
- **阈值报警**：基于配置阈值的实时报警

### 2. 防护措施
- **访问拦截**：所有MMIO访问必须通过包装函数
- **日志记录**：完整记录访问历史
- **实时监控**：持续监控访问行为

### 3. 分析能力
- **离线分析**：支持CSV日志导出和分析
- **统计报告**：提供访问频率统计
- **趋势分析**：识别访问模式变化

## 配置选项

### Kconfig配置

```kconfig
menuconfig MODULES_MMIO_MONITOR
    bool "mmio_monitor"
    default n
    ---help---
        Enable support for mmio_monitor

config MMIO_RING_SIZE
    int "MMIO log ring buffer size (power of two)"
    default 1024
    depends on MODULES_MMIO_MONITOR
```

### 运行时参数

- **ALERT_THRESHOLD**: 200（每秒同地址写入超过此数报警）
- **WINDOW_MS**: 1000（时间窗口1秒）
- **RING_SIZE**: 1024（环形缓冲区大小）

## 使用场景

### 1. 安全审计
- 监控系统MMIO访问行为
- 检测异常访问模式
- 生成安全审计报告

### 2. 性能分析
- 分析MMIO访问频率
- 识别性能瓶颈
- 优化硬件访问模式

### 3. 调试支持
- 跟踪硬件访问序列
- 分析访问时序问题
- 支持故障诊断

## 扩展性

### 1. 功能扩展
- 支持更多MMIO访问大小（8位、16位）
- 添加更多检测算法
- 支持自定义报警规则

### 2. 平台适配
- 支持不同ARM架构
- 适配不同操作系统
- 支持不同硬件平台

### 3. 集成能力
- 与PX4模块系统集成
- 支持用户空间运行
- 提供标准接口

## 总结

MMIO监控模块通过精心设计的架构，实现了对硬件访问的全面监控和异常检测。其核心优势包括：

1. **透明拦截**：无需修改现有代码即可实现监控
2. **实时检测**：能够实时发现异常访问行为
3. **高性能**：最小化对系统性能的影响
4. **可扩展**：支持多种配置和扩展需求
5. **完整性**：提供完整的访问记录和分析能力

该模块为PX4飞控系统提供了重要的安全防护能力，能够有效检测和防范针对硬件接口的攻击行为。
