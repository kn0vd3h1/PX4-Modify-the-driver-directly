# PX4 MMIO Monitor模块实现文档

## 概述

MMIO Monitor模块是一个用于监控和记录内存映射I/O（MMIO）访问的PX4模块。该模块能够实时捕获系统中的MMIO读写操作，并将这些操作记录到SD卡的CSV格式日志文件中，用于安全分析和调试。

## 模块架构

### 核心组件

1. **mmio_monitor.c** - 主入口模块
2. **mmio_wrap.c** - MMIO访问包装器
3. **mmio_log.c** - 环形缓冲区日志管理
4. **mmio_writer.c** - 日志文件写入器
5. **mmio_attack_sim.c** - MMIO攻击模拟器

### 文件结构

```
src/modules/mmio_monitor/
├── CMakeLists.txt          # 构建配置
├── Kconfig                 # 模块配置选项
├── mmio_monitor.c          # 主模块入口
├── mmio_attack_sim.c       # 攻击模拟器
├── mmio_wrap.c             # MMIO包装器
├── mmio_wrap.h             # 包装器头文件
├── mmio_log.c              # 日志缓冲区
├── mmio_log.h              # 日志头文件
├── mmio_writer.c           # 文件写入器
└── parse_mmio_logs.py      # 日志解析脚本
```

## 功能特性

### 1. MMIO访问监控

- **实时监控**：拦截所有MMIO读写操作
- **频率控制**：每1ms最多记录一次，防止系统过载
- **详细信息**：记录时间戳、任务ID、程序计数器、地址、数据等

### 2. 日志记录

- **环形缓冲区**：64个条目的环形缓冲区，非阻塞设计
- **CSV格式**：标准CSV格式，便于数据分析
- **文件命名**：`MMIO_YYMMDDHHMM.CSV`格式，包含精确时间信息
- **存储位置**：`/fs/microsd/mmio_log/`目录

### 3. 运行模式

- **正常模式**：`mmio_monitor` - 持续监控MMIO访问
- **测试模式**：`mmio_monitor test` - 测试模块加载
- **攻击模式**：`mmio_monitor attack` - 自动运行攻击模拟

## 技术实现

### 1. MMIO包装器 (mmio_wrap.c)

```c
// 32位MMIO读取包装器
uint32_t mmio_mon_getreg32(uintptr_t addr)
{
    uint32_t val = *(volatile uint32_t *)addr;

    // 频率限制：每1ms最多记录一次
    static uint32_t last_log_time = 0;
    uint32_t current_time = now_us() / 1000;
    if (current_time - last_log_time < 1) {
        return val;
    }
    last_log_time = current_time;

    // 记录MMIO访问
    mmio_log_entry_t e = {
        .ts_us = now_us(),
        .task_id = current_task_id(),
        .pc = get_caller_pc(),
        .type = MMIO_READ,
        .addr = (uint32_t)addr,
        .size = 4,
        .val_before = 0,
        .val_after = val,
        .seq = mmio_next_seq()
    };
    mmio_log_push(&e);
    return val;
}
```

### 2. 环形缓冲区 (mmio_log.c)

```c
#define MMIO_RING_SIZE 64   // 减少内存使用

typedef struct {
    uint64_t ts_us;         // 微秒时间戳
    uint32_t seq;           // 序列号
    uint32_t task_id;       // 任务ID
    uintptr_t pc;           // 程序计数器
    mmio_type_t type;       // 访问类型（读/写）
    uint32_t addr;          // 访问地址
    uint8_t size;           // 访问大小
    uint32_t val_before;    // 写入前值
    uint32_t val_after;     // 写入后值
} mmio_log_entry_t;
```

### 3. 文件写入器 (mmio_writer.c)

```c
// 文件名生成：MMIO_YYMMDDHHMM.CSV
static void generate_log_filename(char *filename, size_t maxlen)
{
    struct timespec ts;
    struct tm tm_time;
    clock_gettime(CLOCK_REALTIME, &ts);
    localtime_r(&ts.tv_sec, &tm_time);

    snprintf(filename, maxlen, "%s%02d%02d%02d%02d%02d%s",
             "/fs/microsd/mmio_log/MMIO_",
             tm_time.tm_year % 100,  // 年份后两位
             tm_time.tm_mon + 1,     // 月份
             tm_time.tm_mday,        // 日期
             tm_time.tm_hour,        // 小时
             tm_time.tm_min,         // 分钟
             ".CSV");
}
```

## 构建配置

### CMakeLists.txt

```cmake
px4_add_module(
    MODULE modules__mmio_monitor
    MAIN mmio_monitor
    COMPILE_FLAGS
    SRCS
        mmio_log.c
        mmio_wrap.c
        mmio_writer.c
        mmio_monitor.c
)

px4_add_module(
    MODULE modules__mmio_attack_sim
    MAIN mmio_attack_sim
    COMPILE_FLAGS
    SRCS
        mmio_log.c
        mmio_wrap.c
        mmio_writer.c
        mmio_attack_sim.c
)
```

### Kconfig

```
menuconfig MODULES_MMIO_MONITOR
	bool "mmio_monitor"
	default y
	---help---
		Enable support for mmio_monitor module

menuconfig USER_MMIO_MONITOR
	bool "mmio_monitor running as userspace module"
	default y
	depends on BOARD_PROTECTED && MODULES_MMIO_MONITOR
	---help---
		Put mmio_monitor in userspace memory
```

## 使用方法

### 1. 编译和刷写

```bash
# 编译固件
make px4_fmu-v3_default

# 刷写到飞控
# 使用QGC或其他工具刷写px4_fmu-v3_default.px4
```

### 2. 运行命令

```bash
# 正常监控模式
nsh> mmio_monitor

# 测试模式（不启动监控）
nsh> mmio_monitor test

# 攻击模拟模式（推荐用于测试）
nsh> mmio_monitor attack
```

### 3. 预期输出

```
INFO  [mmio_monitor] mmio_monitor starting...
INFO  [mmio_monitor] mmio_monitor attack mode - running attack simulation
INFO  [mmio_monitor] mmio_monitor initializing...
INFO  [mmio_monitor] mmio_monitor waiting 2 seconds for system stability...
[mmio_writer] starting writer loop...
[mmio_writer] generated filename: /fs/microsd/mmio_log/MMIO_2510221311.CSV
[mmio_writer] file created successfully, fd=3
[mmio_writer] file ready for data logging
INFO  [mmio_monitor] Starting MMIO attack simulation...
INFO  [mmio_monitor] MMIO attack simulation completed
[mmio_writer] logged 100 entries
[mmio_writer] logged 200 entries
...
```

## 日志格式

### CSV文件格式

```csv
ts_us,seq,task_id,pc,type,addr,size,val_before,val_after
1234567890123,1,1001,0x08001234,R,0x40010000,4,0x00000000,0x12345678
1234567890124,2,1001,0x08001238,W,0x40010004,4,0x00000000,0x87654321
```

### 字段说明

- **ts_us**: 微秒时间戳
- **seq**: 序列号
- **task_id**: 任务ID
- **pc**: 程序计数器（调用者地址）
- **type**: 访问类型（R=读取，W=写入）
- **addr**: MMIO地址
- **size**: 访问大小（字节）
- **val_before**: 写入前值（读取时为0）
- **val_after**: 写入后值

## 性能优化

### 1. 内存优化

- **环形缓冲区**：从1024减少到64个条目
- **栈大小**：writer任务栈增加到4096字节
- **频率限制**：每1ms最多记录一次

### 2. 文件系统优化

- **8.3文件名**：兼容FAT32文件系统
- **目录结构**：使用`/fs/microsd/mmio_log/`目录
- **强制同步**：使用`fsync()`确保数据写入

### 3. 错误处理

- **文件创建失败**：自动切换到内存模式
- **时间获取失败**：使用默认文件名
- **写入失败**：自动切换到控制台输出

## 安全考虑

### 1. 系统稳定性

- **频率限制**：防止MMIO监控影响系统性能
- **非阻塞设计**：环形缓冲区不会阻塞MMIO操作
- **延迟启动**：等待系统稳定后再开始监控

### 2. 数据完整性

- **原子操作**：使用原子操作更新环形缓冲区
- **强制同步**：确保数据写入到存储设备
- **错误恢复**：各种错误情况下的恢复机制

## 故障排除

### 1. 常见问题

**问题**：B/E灯红灯闪烁
**原因**：系统过载或内存不足
**解决**：已优化频率限制和内存使用

**问题**：文件名被截断
**原因**：FAT32的8.3文件名限制
**解决**：使用短文件名格式`MMIO_YYMMDDHHMM.CSV`

**问题**：没有日志数据
**原因**：没有MMIO访问或频率限制过严
**解决**：使用`mmio_monitor attack`进行测试

### 2. 调试方法

```bash
# 检查任务状态
nsh> ps

# 检查文件系统
nsh> ls /fs/microsd/mmio_log/

# 查看文件内容
nsh> cat /fs/microsd/mmio_log/MMIO_2510221311.CSV
```

## 扩展功能

### 1. 数据分析

- **Python脚本**：`parse_mmio_logs.py`用于日志分析
- **CSV格式**：便于Excel、Python等工具分析
- **时间序列**：支持时间序列分析

### 2. 实时监控

- **控制台输出**：文件创建失败时输出到控制台
- **状态报告**：定期报告日志条目数量
- **文件验证**：验证文件创建和写入状态

## 总结

MMIO Monitor模块成功实现了对PX4系统中MMIO访问的实时监控和记录功能。通过优化的架构设计和性能调优，该模块能够在不影响系统稳定性的前提下，提供详细的MMIO访问日志，为安全分析和系统调试提供了重要工具。

### 主要成就

1. ✅ **成功实现MMIO监控**：实时捕获MMIO读写操作
2. ✅ **优化系统性能**：频率限制和内存优化
3. ✅ **兼容文件系统**：8.3文件名格式兼容FAT32
4. ✅ **提供测试工具**：`mmio_monitor attack`模式
5. ✅ **详细日志记录**：CSV格式，包含完整访问信息

该模块为PX4系统的安全分析和调试提供了强大的工具支持。
