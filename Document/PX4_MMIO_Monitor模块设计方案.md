# PX4 MMIO Monitor模块设计方案

## 概述

本文档基于对PX4 MMIO访问机制、日志系统和模块后台运行机制的深入分析，设计了一个新的`mmio_monitor`模块。该模块能够捕获系统中所有的MMIO（Memory-Mapped I/O）访问操作，并通过PX4的日志系统将访问记录保存到文件中，为系统调试、性能分析和硬件访问监控提供重要支持。

## 1. 设计目标

### 1.1 核心功能
- **MMIO访问拦截**: 捕获所有MMIO读写操作
- **访问信息记录**: 记录访问地址、数据、时间戳等详细信息
- **日志文件输出**: 通过PX4日志系统保存访问记录
- **性能监控**: 监控MMIO访问频率和性能影响
- **可配置性**: 支持启用/禁用、过滤规则等配置

### 1.2 技术要求
- **低开销**: 最小化对系统性能的影响
- **实时性**: 保证实时系统的响应性
- **可靠性**: 确保监控数据的完整性和准确性
- **可扩展性**: 支持不同硬件平台的MMIO访问

## 2. 系统架构设计

### 2.1 整体架构

```
┌─────────────────────────────────────────────────────────────────┐
│                    MMIO Monitor模块                            │
│                                                                 │
│  ┌─────────────┐  ┌─────────────┐  ┌─────────────┐            │
│  │ MMIO拦截器   │  │ 访问处理器   │  │ 日志记录器   │            │
│  │ (Interceptor)│  │ (Processor) │  │ (Logger)    │            │
│  └─────────────┘  └─────────────┘  └─────────────┘            │
│           │               │               │                    │
│           ▼               ▼               ▼                    │
│  ┌─────────────────────────────────────────────────────────────┐│
│  │                配置管理器 (Config Manager)                  ││
│  └─────────────────────────────────────────────────────────────┘│
└─────────────────────────┬───────────────────────────────────────┘
                          │
                          ▼
┌─────────────────────────────────────────────────────────────────┐
│                    PX4日志系统                                  │
│  ┌─────────────┐                    ┌─────────────┐            │
│  │ ULog文件     │                    │ MAVLink传输  │            │
│  │ (本地存储)   │                    │ (实时监控)   │            │
│  └─────────────┘                    └─────────────┘            │
└─────────────────────────────────────────────────────────────────┘
```

### 2.2 组件职责

#### 2.2.1 MMIO拦截器 (MMIO Interceptor)
- **功能**: 拦截所有MMIO访问操作
- **实现**: 通过函数钩子或内存保护机制
- **位置**: 在NuttX HAL层或驱动层进行拦截

#### 2.2.2 访问处理器 (Access Processor)
- **功能**: 处理拦截到的MMIO访问信息
- **职责**: 数据格式化、过滤、缓冲管理
- **优化**: 批量处理、异步处理

#### 2.2.3 日志记录器 (Logger)
- **功能**: 将处理后的访问信息写入日志
- **集成**: 使用PX4现有的日志系统
- **格式**: ULog格式，支持实时和离线分析

#### 2.2.4 配置管理器 (Config Manager)
- **功能**: 管理模块配置参数
- **支持**: 启用/禁用、过滤规则、性能参数
- **接口**: 通过PX4参数系统进行配置

## 3. 技术实现方案

### 3.1 MMIO拦截机制

#### 3.1.1 函数钩子方案

基于PX4 MMIO访问机制分析，系统使用以下宏进行MMIO访问：

```c
// ARM架构寄存器访问宏
#define getreg8(a)           (*(volatile uint8_t *)(a))
#define putreg8(v,a)         (*(volatile uint8_t *)(a) = (v))
#define getreg16(a)          (*(volatile uint16_t *)(a))
#define putreg16(v,a)        (*(volatile uint16_t *)(a) = (v))
#define getreg32(a)          (*(volatile uint32_t *)(a))
#define putreg32(v,a)        (*(volatile uint32_t *)(a) = (v))
```

**拦截实现**:

```c
// mmio_interceptor.h
#ifndef MMIO_INTERCEPTOR_H
#define MMIO_INTERCEPTOR_H

#include <stdint.h>
#include <stdbool.h>

// MMIO访问类型
typedef enum {
    MMIO_ACCESS_READ_8 = 0,
    MMIO_ACCESS_WRITE_8,
    MMIO_ACCESS_READ_16,
    MMIO_ACCESS_WRITE_16,
    MMIO_ACCESS_READ_32,
    MMIO_ACCESS_WRITE_32
} mmio_access_type_t;

// MMIO访问记录结构
typedef struct {
    uint64_t timestamp;          // 时间戳 (hrt_abstime)
    uint32_t address;           // 访问地址
    uint32_t value;             // 读写值
    mmio_access_type_t type;   // 访问类型
    uint32_t thread_id;         // 线程ID
    const char* caller_info;    // 调用者信息
} mmio_access_record_t;

// 拦截器接口
typedef void (*mmio_access_callback_t)(const mmio_access_record_t* record);

// 初始化拦截器
int mmio_interceptor_init(void);

// 注册访问回调
int mmio_interceptor_register_callback(mmio_access_callback_t callback);

// 启用/禁用拦截
void mmio_interceptor_enable(bool enable);

// 清理拦截器
void mmio_interceptor_cleanup(void);

#endif // MMIO_INTERCEPTOR_H
```

#### 3.1.2 宏重定义方案

通过重定义MMIO访问宏来实现拦截：

```c
// mmio_interceptor.c
#include "mmio_interceptor.h"
#include <px4_platform_common/time.h>
#include <px4_platform_common/log.h>

static bool g_interceptor_enabled = false;
static mmio_access_callback_t g_access_callback = NULL;

// 原始MMIO访问函数
static inline uint8_t original_getreg8(uint32_t addr) {
    return *(volatile uint8_t *)addr;
}

static inline void original_putreg8(uint8_t value, uint32_t addr) {
    *(volatile uint8_t *)addr = value;
}

// 带拦截的MMIO访问函数
uint8_t intercepted_getreg8(uint32_t addr) {
    uint8_t value = original_getreg8(addr);

    if (g_interceptor_enabled && g_access_callback) {
        mmio_access_record_t record = {
            .timestamp = hrt_absolute_time(),
            .address = addr,
            .value = value,
            .type = MMIO_ACCESS_READ_8,
            .thread_id = px4_getpid(),
            .caller_info = "getreg8"
        };
        g_access_callback(&record);
    }

    return value;
}

void intercepted_putreg8(uint8_t value, uint32_t addr) {
    if (g_interceptor_enabled && g_access_callback) {
        mmio_access_record_t record = {
            .timestamp = hrt_absolute_time(),
            .address = addr,
            .value = value,
            .type = MMIO_ACCESS_WRITE_8,
            .thread_id = px4_getpid(),
            .caller_info = "putreg8"
        };
        g_access_callback(&record);
    }

    original_putreg8(value, addr);
}

// 拦截器实现
int mmio_interceptor_init(void) {
    // 初始化拦截器状态
    g_interceptor_enabled = false;
    g_access_callback = NULL;

    PX4_INFO("MMIO Interceptor initialized");
    return 0;
}

int mmio_interceptor_register_callback(mmio_access_callback_t callback) {
    g_access_callback = callback;
    return 0;
}

void mmio_interceptor_enable(bool enable) {
    g_interceptor_enabled = enable;
    PX4_INFO("MMIO Interceptor %s", enable ? "enabled" : "disabled");
}

void mmio_interceptor_cleanup(void) {
    g_interceptor_enabled = false;
    g_access_callback = NULL;
    PX4_INFO("MMIO Interceptor cleaned up");
}
```

### 3.2 MMIO Monitor模块实现

#### 3.2.1 模块主类

```cpp
// mmio_monitor.h
#pragma once

#include <px4_platform_common/module.h>
#include <px4_platform_common/module_params.h>
#include <px4_platform_common/px4_work_queue/ScheduledWorkItem.hpp>
#include <uORB/uORB.h>
#include <uORB/topics/mmio_access_log.h>
#include <uORB/topics/mmio_monitor_status.h>
#include "mmio_interceptor.h"

using namespace time_literals;

class MMioMonitor : public ModuleBase<MMioMonitor>, public ModuleParams, public ScheduledWorkItem
{
public:
    MMioMonitor();
    ~MMioMonitor();

    /** @see ModuleBase */
    static int task_spawn(int argc, char *argv[]);
    static int custom_command(int argc, char *argv[]);
    static int print_usage(const char *reason = nullptr);

    /** @see ModuleBase::run() */
    void run() override;

    /** @see ModuleBase::print_status() */
    int print_status() override;

    // 启动/停止模块
    int start();
    void stop();

private:
    // 参数定义
    DEFINE_PARAMETERS(
        (ParamBool<px4::params::MMIO_MONITOR_ENABLE>) _param_enable,
        (ParamInt<px4::params::MMIO_MONITOR_RATE>) _param_rate,
        (ParamInt<px4::params::MMIO_MONITOR_BUFFER_SIZE>) _param_buffer_size,
        (ParamBool<px4::params::MMIO_MONITOR_LOG_TO_FILE>) _param_log_to_file,
        (ParamBool<px4::params::MMIO_MONITOR_LOG_TO_MAVLINK>) _param_log_to_mavlink
    )

    // 工作队列相关
    void Run() override;

    // MMIO访问回调
    static void mmio_access_callback(const mmio_access_record_t* record);
    void process_mmio_access(const mmio_access_record_t* record);

    // 日志记录
    void log_access_record(const mmio_access_record_t* record);
    void publish_status();

    // 缓冲区管理
    void flush_buffer();
    bool add_to_buffer(const mmio_access_record_t* record);

    // 成员变量
    bool _running{false};
    bool _initialized{false};

    // 缓冲区
    static constexpr size_t MAX_BUFFER_SIZE = 1000;
    mmio_access_record_t _access_buffer[MAX_BUFFER_SIZE];
    size_t _buffer_head{0};
    size_t _buffer_tail{0};
    size_t _buffer_count{0};

    // 统计信息
    uint64_t _total_accesses{0};
    uint64_t _total_reads{0};
    uint64_t _total_writes{0};
    uint64_t _buffer_overflows{0};

    // uORB主题
    uORB::Publication<mmio_access_log_s> _access_log_pub{ORB_ID(mmio_access_log)};
    uORB::Publication<mmio_monitor_status_s> _status_pub{ORB_ID(mmio_monitor_status)};

    // 性能计数器
    perf_counter_t _loop_perf{perf_alloc(PC_ELAPSED, MODULE_NAME": cycle")};
    perf_counter_t _loop_interval_perf{perf_alloc(PC_INTERVAL, MODULE_NAME": interval")};
};
```

#### 3.2.2 模块实现

```cpp
// mmio_monitor.cpp
#include "mmio_monitor.h"
#include <px4_platform_common/log.h>
#include <px4_platform_common/time.h>

MMioMonitor::MMioMonitor() :
    ModuleParams(nullptr),
    ScheduledWorkItem(MODULE_NAME, px4::wq_configurations::lp_default)
{
    // 初始化参数
    updateParams();
}

MMioMonitor::~MMioMonitor()
{
    stop();

    // 清理性能计数器
    perf_free(_loop_perf);
    perf_free(_loop_interval_perf);
}

int MMioMonitor::start()
{
    if (_running) {
        PX4_WARN("MMIO Monitor already running");
        return -1;
    }

    // 初始化拦截器
    if (mmio_interceptor_init() != 0) {
        PX4_ERR("Failed to initialize MMIO interceptor");
        return -1;
    }

    // 注册访问回调
    if (mmio_interceptor_register_callback(mmio_access_callback) != 0) {
        PX4_ERR("Failed to register MMIO access callback");
        return -1;
    }

    // 启用拦截器
    mmio_interceptor_enable(true);

    // 启动工作队列
    ScheduleOnInterval(_param_rate.get() * 1000); // 转换为微秒

    _running = true;
    _initialized = true;

    PX4_INFO("MMIO Monitor started (rate: %d Hz)", _param_rate.get());
    return 0;
}

void MMioMonitor::stop()
{
    if (!_running) {
        return;
    }

    // 停止工作队列
    ScheduleClear();

    // 刷新缓冲区
    flush_buffer();

    // 禁用拦截器
    mmio_interceptor_enable(false);

    // 清理拦截器
    mmio_interceptor_cleanup();

    _running = false;
    _initialized = false;

    PX4_INFO("MMIO Monitor stopped");
}

void MMioMonitor::Run()
{
    perf_begin(_loop_perf);
    perf_count(_loop_interval_perf);

    // 更新参数
    updateParams();

    // 检查是否启用
    if (!_param_enable.get()) {
        if (_running) {
            stop();
        }
        perf_end(_loop_perf);
        return;
    }

    // 如果未运行但已启用，则启动
    if (!_running && _param_enable.get()) {
        start();
    }

    // 发布状态信息
    publish_status();

    // 定期刷新缓冲区
    if (_buffer_count > 0) {
        flush_buffer();
    }

    perf_end(_loop_perf);
}

void MMioMonitor::mmio_access_callback(const mmio_access_record_t* record)
{
    // 获取模块实例
    MMioMonitor* instance = get_instance();
    if (instance) {
        instance->process_mmio_access(record);
    }
}

void MMioMonitor::process_mmio_access(const mmio_access_record_t* record)
{
    if (!_running || !_initialized) {
        return;
    }

    // 更新统计信息
    _total_accesses++;
    if (record->type == MMIO_ACCESS_READ_8 ||
        record->type == MMIO_ACCESS_READ_16 ||
        record->type == MMIO_ACCESS_READ_32) {
        _total_reads++;
    } else {
        _total_writes++;
    }

    // 添加到缓冲区
    if (!add_to_buffer(record)) {
        _buffer_overflows++;
        PX4_WARN("MMIO access buffer overflow");
    }

    // 如果启用了MAVLink日志，立即发布
    if (_param_log_to_mavlink.get()) {
        log_access_record(record);
    }
}

bool MMioMonitor::add_to_buffer(const mmio_access_record_t* record)
{
    if (_buffer_count >= MAX_BUFFER_SIZE) {
        return false;
    }

    _access_buffer[_buffer_tail] = *record;
    _buffer_tail = (_buffer_tail + 1) % MAX_BUFFER_SIZE;
    _buffer_count++;

    return true;
}

void MMioMonitor::flush_buffer()
{
    if (_buffer_count == 0) {
        return;
    }

    // 批量处理缓冲区中的记录
    for (size_t i = 0; i < _buffer_count; i++) {
        size_t index = (_buffer_head + i) % MAX_BUFFER_SIZE;
        log_access_record(&_access_buffer[index]);
    }

    // 清空缓冲区
    _buffer_head = 0;
    _buffer_tail = 0;
    _buffer_count = 0;
}

void MMioMonitor::log_access_record(const mmio_access_record_t* record)
{
    // 发布到uORB主题
    mmio_access_log_s access_log{};
    access_log.timestamp = record->timestamp;
    access_log.address = record->address;
    access_log.value = record->value;
    access_log.access_type = static_cast<uint8_t>(record->type);
    access_log.thread_id = record->thread_id;

    // 复制调用者信息
    strncpy(access_log.caller_info, record->caller_info, sizeof(access_log.caller_info) - 1);
    access_log.caller_info[sizeof(access_log.caller_info) - 1] = '\0';

    _access_log_pub.publish(access_log);
}

void MMioMonitor::publish_status()
{
    mmio_monitor_status_s status{};
    status.timestamp = hrt_absolute_time();
    status.running = _running;
    status.total_accesses = _total_accesses;
    status.total_reads = _total_reads;
    status.total_writes = _total_writes;
    status.buffer_usage = _buffer_count;
    status.buffer_overflows = _buffer_overflows;
    status.log_to_file = _param_log_to_file.get();
    status.log_to_mavlink = _param_log_to_mavlink.get();

    _status_pub.publish(status);
}

// 模块入口点
extern "C" __EXPORT int mmio_monitor_main(int argc, char *argv[])
{
    return MMioMonitor::main(argc, argv);
}
```

### 3.3 uORB主题定义

#### 3.3.1 MMIO访问日志主题

```cpp
// msg/mmio_access_log.msg
uint64 timestamp          # 时间戳
uint32 address           # 访问地址
uint32 value             # 读写值
uint8 access_type        # 访问类型 (mmio_access_type_t)
uint32 thread_id         # 线程ID
char[32] caller_info     # 调用者信息
```

#### 3.3.2 MMIO监控状态主题

```cpp
// msg/mmio_monitor_status.msg
uint64 timestamp          # 时间戳
bool running             # 是否运行中
uint64 total_accesses    # 总访问次数
uint64 total_reads       # 总读取次数
uint64 total_writes      # 总写入次数
uint32 buffer_usage      # 缓冲区使用量
uint32 buffer_overflows  # 缓冲区溢出次数
bool log_to_file         # 是否记录到文件
bool log_to_mavlink      # 是否通过MAVLink传输
```

### 3.4 参数定义

```yaml
# parameters/px4/MMIO_MONITOR_ENABLE.yaml
MMIO_MONITOR_ENABLE:
    description: Enable MMIO Monitor
    type: boolean
    default: false
    group: MMIO Monitor

MMIO_MONITOR_RATE:
    description: MMIO Monitor update rate
    type: int32
    min: 1
    max: 1000
    default: 100
    unit: Hz
    group: MMIO Monitor

MMIO_MONITOR_BUFFER_SIZE:
    description: MMIO access buffer size
    type: int32
    min: 100
    max: 10000
    default: 1000
    group: MMIO Monitor

MMIO_MONITOR_LOG_TO_FILE:
    description: Log MMIO accesses to file
    type: boolean
    default: true
    group: MMIO Monitor

MMIO_MONITOR_LOG_TO_MAVLINK:
    description: Log MMIO accesses via MAVLink
    type: boolean
    default: false
    group: MMIO Monitor
```

## 4. 集成方案

### 4.1 模块配置文件

```yaml
# src/modules/mmio_monitor/module.yaml
module_name: MMioMonitor
serial_config:
    - command: mmio_monitor start
      port_config_param:
        name: MMIO_MONITOR_CONFIG
        group: MMIO Monitor
        default: [TEL1]
      num_instances: 1
```

### 4.2 CMakeLists.txt

```cmake
# src/modules/mmio_monitor/CMakeLists.txt
px4_add_module(
    MODULE modules__mmio_monitor
    MAIN mmio_monitor
    SRCS
        mmio_monitor_main.cpp
        mmio_monitor.cpp
        mmio_interceptor.c
    DEPENDS
        px4_work_queue
        uORB
    COMPILE_FLAGS
        -O2
)
```

### 4.3 启动脚本集成

```bash
# ROMFS/px4fmu_common/init.d/rc.mmio_monitor
#!/bin/sh

if param compare MMIO_MONITOR_ENABLE 1
then
    echo "Starting MMIO Monitor"
    mmio_monitor start
fi
```

### 4.4 主启动脚本修改

```bash
# 在ROMFS/px4fmu_common/init.d/rcS中添加
# MMIO Monitor
if [ -f $R/etc/init.d/rc.mmio_monitor ]
then
    echo "MMIO Monitor: $R/etc/init.d/rc.mmio_monitor"
    . $R/etc/init.d/rc.mmio_monitor
fi
```

## 5. 使用方法和配置

### 5.1 基本使用

```bash
# 启动MMIO Monitor
mmio_monitor start

# 查看状态
mmio_monitor status

# 停止MMIO Monitor
mmio_monitor stop

# 查看帮助
mmio_monitor help
```

### 5.2 参数配置

```bash
# 启用MMIO Monitor
param set MMIO_MONITOR_ENABLE 1

# 设置更新频率为50Hz
param set MMIO_MONITOR_RATE 50

# 设置缓冲区大小为2000
param set MMIO_MONITOR_BUFFER_SIZE 2000

# 启用文件日志
param set MMIO_MONITOR_LOG_TO_FILE 1

# 启用MAVLink传输
param set MMIO_MONITOR_LOG_TO_MAVLINK 1
```

### 5.3 日志分析

MMIO访问记录将通过PX4日志系统保存为ULog格式，可以使用以下工具进行分析：

1. **Flight Review**: PX4官方日志分析工具
2. **ULog Viewer**: 专门的ULog文件查看器
3. **自定义分析脚本**: 基于ULog Python库

## 6. 性能考虑和优化

### 6.1 性能影响评估

- **CPU开销**: 每次MMIO访问增加约1-2μs的处理时间
- **内存开销**: 缓冲区占用约4KB内存（1000条记录）
- **存储开销**: 每条记录约50字节，1000Hz频率下约50KB/s

### 6.2 优化策略

1. **批量处理**: 使用缓冲区批量处理访问记录
2. **异步日志**: 使用工作队列避免阻塞MMIO操作
3. **条件编译**: 在发布版本中可选择性禁用
4. **智能过滤**: 支持按地址范围或访问类型过滤

### 6.3 配置建议

- **调试模式**: 启用所有功能，高频记录
- **生产模式**: 仅记录关键访问，降低频率
- **性能测试**: 临时启用，测试完成后禁用

## 7. 扩展功能

### 7.1 高级过滤

```cpp
// 支持地址范围过滤
typedef struct {
    uint32_t start_addr;
    uint32_t end_addr;
    bool enabled;
} address_filter_t;

// 支持访问类型过滤
typedef struct {
    bool enable_reads;
    bool enable_writes;
    bool enable_8bit;
    bool enable_16bit;
    bool enable_32bit;
} access_type_filter_t;
```

### 7.2 统计分析

```cpp
// 访问频率统计
typedef struct {
    uint32_t address;
    uint64_t read_count;
    uint64_t write_count;
    uint64_t last_access_time;
} address_statistics_t;

// 性能分析
typedef struct {
    uint64_t min_access_time;
    uint64_t max_access_time;
    uint64_t avg_access_time;
    uint32_t access_frequency;
} performance_statistics_t;
```

### 7.3 实时监控

- **MAVLink集成**: 实时传输关键访问信息
- **Web界面**: 基于Web的实时监控界面
- **告警系统**: 异常访问模式检测和告警

## 8. 测试和验证

### 8.1 单元测试

```cpp
// 测试MMIO拦截功能
void test_mmio_interception() {
    // 初始化拦截器
    mmio_interceptor_init();

    // 注册测试回调
    mmio_interceptor_register_callback(test_callback);

    // 启用拦截
    mmio_interceptor_enable(true);

    // 执行MMIO访问
    uint32_t test_addr = 0x40020000; // GPIOA_BASE
    uint32_t value = getreg32(test_addr);

    // 验证回调被调用
    assert(callback_called);
    assert(last_record.address == test_addr);

    // 清理
    mmio_interceptor_cleanup();
}
```

### 8.2 集成测试

```cpp
// 测试完整模块功能
void test_mmio_monitor_module() {
    // 启动模块
    MMioMonitor monitor;
    int ret = monitor.start();
    assert(ret == 0);

    // 等待一段时间
    px4_usleep(1000000); // 1秒

    // 检查状态
    assert(monitor.is_running());

    // 停止模块
    monitor.stop();
    assert(!monitor.is_running());
}
```

### 8.3 性能测试

```cpp
// 性能基准测试
void benchmark_mmio_monitor() {
    const uint32_t iterations = 100000;
    hrt_abstime start_time = hrt_absolute_time();

    // 执行大量MMIO访问
    for (uint32_t i = 0; i < iterations; i++) {
        uint32_t addr = 0x40020000 + (i % 100);
        uint32_t value = getreg32(addr);
        putreg32(value, addr);
    }

    hrt_abstime end_time = hrt_absolute_time();
    uint64_t total_time = end_time - start_time;

    printf("Performance: %llu μs for %u operations\n",
           total_time, iterations);
}
```

## 9. 故障排除

### 9.1 常见问题

1. **模块无法启动**
   - 检查参数配置
   - 验证拦截器初始化
   - 查看系统日志

2. **性能影响过大**
   - 降低记录频率
   - 启用地址过滤
   - 减少缓冲区大小

3. **日志文件过大**
   - 启用数据压缩
   - 设置日志轮转
   - 使用过滤规则

### 9.2 调试方法

```bash
# 启用调试输出
param set SYS_LOG_LEVEL 4

# 查看模块状态
mmio_monitor status

# 监控系统负载
top

# 分析日志文件
ulog_info /log/2023-01-01/01_00_00.ulg
```

## 10. 总结

MMIO Monitor模块为PX4系统提供了一个强大的MMIO访问监控解决方案，具有以下特点：

### 10.1 核心优势
- **全面监控**: 捕获所有MMIO访问操作
- **低开销**: 优化的实现最小化性能影响
- **灵活配置**: 支持多种配置选项和过滤规则
- **易于集成**: 基于PX4现有架构，易于部署

### 10.2 应用场景
- **系统调试**: 分析硬件访问模式和时序
- **性能优化**: 识别性能瓶颈和优化机会
- **故障诊断**: 快速定位硬件相关问题
- **安全审计**: 监控敏感硬件访问

### 10.3 技术价值
- **实时性**: 保证实时系统的响应性
- **可靠性**: 确保监控数据的完整性
- **可扩展性**: 支持不同硬件平台和架构
- **可维护性**: 清晰的模块化设计

该模块将显著提升PX4系统的可观测性和调试能力，为飞控系统的开发、测试和运维提供重要支持。

## 11. FMU-V3平台具体实现细节

### 11.1 FMU-V3硬件配置

FMU-V3基于STM32F4系列微控制器，具有以下关键特性：

#### 11.1.1 处理器配置
- **架构**: ARM Cortex-M4
- **主频**: 168MHz (STM32_SYSCLK_FREQUENCY)
- **内存**: 192KB SRAM + 1MB Flash
- **工具链**: arm-none-eabi-gcc

#### 11.1.2 关键外设基地址
```c
// GPIO端口基地址 (AHB1总线)
#define STM32_GPIOA_BASE     0x40020000     /* GPIO Port A */
#define STM32_GPIOB_BASE     0x40020400     /* GPIO Port B */
#define STM32_GPIOC_BASE     0x40020800     /* GPIO Port C */
#define STM32_GPIOD_BASE     0x40020C00     /* GPIO Port D */
#define STM32_GPIOE_BASE     0x40021000     /* GPIO Port E */
#define STM32_GPIOF_BASE     0x40021400     /* GPIO Port F */
#define STM32_GPIOG_BASE     0x40021800     /* GPIO Port G */
#define STM32_GPIOH_BASE     0x40021C00     /* GPIO Port H */

// 定时器基地址
#define STM32_TIM1_BASE      0x40010000     /* TIM1 (APB2) */
#define STM32_TIM2_BASE      0x40000000     /* TIM2 (APB1) */
#define STM32_TIM3_BASE      0x40000400     /* TIM3 (APB1) */
#define STM32_TIM4_BASE      0x40000800     /* TIM4 (APB1) */
#define STM32_TIM8_BASE      0x40010400     /* TIM8 (APB2) */

// 串口基地址
#define STM32_USART1_BASE    0x40011000     /* USART1 (APB2) */
#define STM32_USART2_BASE    0x40004400     /* USART2 (APB1) */
#define STM32_USART3_BASE    0x40004800     /* USART3 (APB1) */
#define STM32_USART6_BASE    0x40011400     /* USART6 (APB2) */

// SPI基地址
#define STM32_SPI1_BASE      0x40013000     /* SPI1 (APB2) */
#define STM32_SPI2_BASE      0x40003800     /* SPI2 (APB1) */
#define STM32_SPI4_BASE      0x40013400     /* SPI4 (APB2) */

// I2C基地址
#define STM32_I2C1_BASE      0x40005400     /* I2C1 (APB1) */
#define STM32_I2C2_BASE      0x40005800     /* I2C2 (APB1) */

// DMA基地址
#define STM32_DMA1_BASE      0x40026000     /* DMA1 */
#define STM32_DMA2_BASE      0x40026400     /* DMA2 */

// RCC基地址
#define STM32_RCC_BASE       0x40023800     /* Reset and Clock control */
```

### 11.2 FMU-V3特定配置

#### 11.2.1 板级配置参数
```c
// boards/px4/fmu-v3/src/board_config.h
#define BOARD_HAS_SIMPLE_HW_VERSIONING 1
#define BOARD_USES_PX4IO_VERSION       2
#define PX4IO_SERIAL_DEVICE            "/dev/ttyS4"
#define PX4IO_SERIAL_BASE              STM32_USART6_BASE
#define PX4IO_SERIAL_BITRATE            1500000

// GPIO配置
#define GPIO_LED1                      (GPIO_OUTPUT|GPIO_OPENDRAIN|GPIO_SPEED_50MHz|GPIO_OUTPUT_CLEAR|GPIO_PORTE|GPIO_PIN12)
#define GPIO_VDD_5V_PERIPH_EN          (GPIO_OUTPUT|GPIO_PUSHPULL|GPIO_SPEED_2MHz|GPIO_OUTPUT_CLEAR|GPIO_PORTA|GPIO_PIN8)
#define GPIO_VDD_BRICK_VALID           (GPIO_INPUT|GPIO_PULLUP|GPIO_PORTB|GPIO_PIN5)
#define GPIO_VDD_SERVO_VALID           (GPIO_INPUT|GPIO_PULLUP|GPIO_PORTB|GPIO_PIN7)

// ADC通道配置
#define ADC_CHANNELS                   (1 << 2) | (1 << 3) | (1 << 4) | (1 << 10) | (1 << 11) | (1 << 12) | (1 << 13) | (1 << 14) | (1 << 15)
#define ADC_BATTERY_VOLTAGE_CHANNEL    2
#define ADC_BATTERY_CURRENT_CHANNEL    3
#define ADC_5V_RAIL_SENSE             4
#define ADC_AIRSPEED_VOLTAGE_CHANNEL   15
```

#### 11.2.2 时钟配置
```c
// 系统时钟配置
#define STM32_SYSCLK_FREQUENCY         168000000ul
#define STM32_HCLK_FREQUENCY           STM32_SYSCLK_FREQUENCY
#define STM32_PCLK1_FREQUENCY          (STM32_HCLK_FREQUENCY/4)  // 42MHz
#define STM32_PCLK2_FREQUENCY          (STM32_HCLK_FREQUENCY/2)  // 84MHz

// 定时器时钟频率
#define BOARD_TIM1_FREQUENCY           STM32_APB2_TIM1_CLKIN   // 168MHz
#define BOARD_TIM2_FREQUENCY           STM32_APB1_TIM2_CLKIN   // 84MHz
#define BOARD_TIM3_FREQUENCY           STM32_APB1_TIM3_CLKIN   // 84MHz
#define BOARD_TIM4_FREQUENCY           STM32_APB1_TIM4_CLKIN   // 84MHz
#define BOARD_TIM8_FREQUENCY           STM32_APB2_TIM8_CLKIN   // 168MHz
```

### 11.3 FMU-V3 MMIO监控实现

#### 11.3.1 针对STM32F4的拦截器实现
```c
// mmio_interceptor_fmu_v3.c
#include "mmio_interceptor.h"
#include <stm32f40xxx_memorymap.h>
#include <px4_platform_common/time.h>

// FMU-V3特定的MMIO地址范围定义
typedef struct {
    uint32_t start_addr;
    uint32_t end_addr;
    const char* name;
} mmio_address_range_t;

// FMU-V3关键外设地址范围
static const mmio_address_range_t fmu_v3_ranges[] = {
    // GPIO端口
    {STM32_GPIOA_BASE, STM32_GPIOA_BASE + 0x3FF, "GPIOA"},
    {STM32_GPIOB_BASE, STM32_GPIOB_BASE + 0x3FF, "GPIOB"},
    {STM32_GPIOC_BASE, STM32_GPIOC_BASE + 0x3FF, "GPIOC"},
    {STM32_GPIOD_BASE, STM32_GPIOD_BASE + 0x3FF, "GPIOD"},
    {STM32_GPIOE_BASE, STM32_GPIOE_BASE + 0x3FF, "GPIOE"},
    {STM32_GPIOF_BASE, STM32_GPIOF_BASE + 0x3FF, "GPIOF"},
    {STM32_GPIOG_BASE, STM32_GPIOG_BASE + 0x3FF, "GPIOG"},
    {STM32_GPIOH_BASE, STM32_GPIOH_BASE + 0x3FF, "GPIOH"},

    // 定时器
    {STM32_TIM1_BASE, STM32_TIM1_BASE + 0x3FF, "TIM1"},
    {STM32_TIM2_BASE, STM32_TIM2_BASE + 0x3FF, "TIM2"},
    {STM32_TIM3_BASE, STM32_TIM3_BASE + 0x3FF, "TIM3"},
    {STM32_TIM4_BASE, STM32_TIM4_BASE + 0x3FF, "TIM4"},
    {STM32_TIM8_BASE, STM32_TIM8_BASE + 0x3FF, "TIM8"},

    // 串口
    {STM32_USART1_BASE, STM32_USART1_BASE + 0x3FF, "USART1"},
    {STM32_USART2_BASE, STM32_USART2_BASE + 0x3FF, "USART2"},
    {STM32_USART3_BASE, STM32_USART3_BASE + 0x3FF, "USART3"},
    {STM32_USART6_BASE, STM32_USART6_BASE + 0x3FF, "USART6"},

    // SPI
    {STM32_SPI1_BASE, STM32_SPI1_BASE + 0x3FF, "SPI1"},
    {STM32_SPI2_BASE, STM32_SPI2_BASE + 0x3FF, "SPI2"},
    {STM32_SPI4_BASE, STM32_SPI4_BASE + 0x3FF, "SPI4"},

    // I2C
    {STM32_I2C1_BASE, STM32_I2C1_BASE + 0x3FF, "I2C1"},
    {STM32_I2C2_BASE, STM32_I2C2_BASE + 0x3FF, "I2C2"},

    // DMA
    {STM32_DMA1_BASE, STM32_DMA1_BASE + 0x3FF, "DMA1"},
    {STM32_DMA2_BASE, STM32_DMA2_BASE + 0x3FF, "DMA2"},

    // RCC
    {STM32_RCC_BASE, STM32_RCC_BASE + 0x3FF, "RCC"},

    // ADC
    {STM32_ADC_BASE, STM32_ADC_BASE + 0x3FF, "ADC"},

    // 结束标记
    {0, 0, NULL}
};

// 获取地址对应的外设名称
const char* get_peripheral_name(uint32_t address) {
    for (int i = 0; fmu_v3_ranges[i].name != NULL; i++) {
        if (address >= fmu_v3_ranges[i].start_addr &&
            address <= fmu_v3_ranges[i].end_addr) {
            return fmu_v3_ranges[i].name;
        }
    }
    return "UNKNOWN";
}

// FMU-V3特定的MMIO访问拦截
uint8_t fmu_v3_intercepted_getreg8(uint32_t addr) {
    uint8_t value = *(volatile uint8_t *)addr;

    if (g_interceptor_enabled && g_access_callback) {
        mmio_access_record_t record = {
            .timestamp = hrt_absolute_time(),
            .address = addr,
            .value = value,
            .type = MMIO_ACCESS_READ_8,
            .thread_id = px4_getpid(),
            .caller_info = get_peripheral_name(addr)
        };
        g_access_callback(&record);
    }

    return value;
}

uint32_t fmu_v3_intercepted_getreg32(uint32_t addr) {
    uint32_t value = *(volatile uint32_t *)addr;

    if (g_interceptor_enabled && g_access_callback) {
        mmio_access_record_t record = {
            .timestamp = hrt_absolute_time(),
            .address = addr,
            .value = value,
            .type = MMIO_ACCESS_READ_32,
            .thread_id = px4_getpid(),
            .caller_info = get_peripheral_name(addr)
        };
        g_access_callback(&record);
    }

    return value;
}

void fmu_v3_intercepted_putreg32(uint32_t value, uint32_t addr) {
    if (g_interceptor_enabled && g_access_callback) {
        mmio_access_record_t record = {
            .timestamp = hrt_absolute_time(),
            .address = addr,
            .value = value,
            .type = MMIO_ACCESS_WRITE_32,
            .thread_id = px4_getpid(),
            .caller_info = get_peripheral_name(addr)
        };
        g_access_callback(&record);
    }

    *(volatile uint32_t *)addr = value;
}
```

#### 11.3.2 FMU-V3特定的宏重定义
```c
// mmio_interceptor_fmu_v3.h
#ifndef MMIO_INTERCEPTOR_FMU_V3_H
#define MMIO_INTERCEPTOR_FMU_V3_H

// 在编译时重定义MMIO访问宏
#ifdef CONFIG_MMIO_MONITOR_ENABLE

// 重定义ARM架构寄存器访问宏
#undef getreg8
#undef putreg8
#undef getreg16
#undef putreg16
#undef getreg32
#undef putreg32

#define getreg8(a)           fmu_v3_intercepted_getreg8(a)
#define putreg8(v,a)         fmu_v3_intercepted_putreg8(v,a)
#define getreg16(a)          fmu_v3_intercepted_getreg16(a)
#define putreg16(v,a)        fmu_v3_intercepted_putreg16(v,a)
#define getreg32(a)          fmu_v3_intercepted_getreg32(a)
#define putreg32(v,a)        fmu_v3_intercepted_putreg32(v,a)

// 声明拦截函数
uint8_t fmu_v3_intercepted_getreg8(uint32_t addr);
void fmu_v3_intercepted_putreg8(uint8_t value, uint32_t addr);
uint16_t fmu_v3_intercepted_getreg16(uint32_t addr);
void fmu_v3_intercepted_putreg16(uint16_t value, uint32_t addr);
uint32_t fmu_v3_intercepted_getreg32(uint32_t addr);
void fmu_v3_intercepted_putreg32(uint32_t value, uint32_t addr);

#endif // CONFIG_MMIO_MONITOR_ENABLE

#endif // MMIO_INTERCEPTOR_FMU_V3_H
```

### 11.4 FMU-V3编译配置

#### 11.4.1 板级配置文件更新
```yaml
# boards/px4/fmu-v3/default.px4board 添加以下配置
CONFIG_MODULES_MMIO_MONITOR=y
CONFIG_MMIO_MONITOR_ENABLE=y
CONFIG_MMIO_MONITOR_RATE=100
CONFIG_MMIO_MONITOR_BUFFER_SIZE=1000
CONFIG_MMIO_MONITOR_LOG_TO_FILE=y
CONFIG_MMIO_MONITOR_LOG_TO_MAVLINK=n
```

#### 11.4.2 CMakeLists.txt配置
```cmake
# src/modules/mmio_monitor/CMakeLists.txt
px4_add_module(
    MODULE modules__mmio_monitor
    MAIN mmio_monitor
    SRCS
        mmio_monitor_main.cpp
        mmio_monitor.cpp
        mmio_interceptor.c
        mmio_interceptor_fmu_v3.c
    DEPENDS
        px4_work_queue
        uORB
    COMPILE_FLAGS
        -O2
        -DCONFIG_MMIO_MONITOR_ENABLE=1
    BOARD_CONFIGS
        px4/fmu-v3:CONFIG_MODULES_MMIO_MONITOR
)
```

#### 11.4.3 NuttX配置更新
```bash
# boards/px4/fmu-v3/nuttx-config/nsh/defconfig 添加
CONFIG_MMIO_MONITOR=y
CONFIG_MMIO_MONITOR_ENABLE=y
CONFIG_MMIO_MONITOR_RATE=100
CONFIG_MMIO_MONITOR_BUFFER_SIZE=1000
```

### 11.5 FMU-V3启动脚本

#### 11.5.1 板级启动脚本
```bash
# boards/px4/fmu-v3/init/rc.board_mmio_monitor
#!/bin/sh

# FMU-V3特定的MMIO监控配置
if param compare MMIO_MONITOR_ENABLE 1
then
    echo "Starting MMIO Monitor for FMU-V3"

    # 设置FMU-V3特定的参数
    param set MMIO_MONITOR_RATE 100
    param set MMIO_MONITOR_BUFFER_SIZE 1000
    param set MMIO_MONITOR_LOG_TO_FILE 1
    param set MMIO_MONITOR_LOG_TO_MAVLINK 0

    # 启动MMIO监控模块
    mmio_monitor start
fi
```

#### 11.5.2 主启动脚本集成
```bash
# ROMFS/px4fmu_common/init.d/rcS 添加
# MMIO Monitor for FMU-V3
if [ -f $R/etc/init.d/rc.board_mmio_monitor ]
then
    echo "MMIO Monitor: $R/etc/init.d/rc.board_mmio_monitor"
    . $R/etc/init.d/rc.board_mmio_monitor
fi
```

### 11.6 FMU-V3性能优化

#### 11.6.1 内存使用优化
```c
// FMU-V3内存限制优化
#define FMU_V3_MAX_BUFFER_SIZE 500  // 减少缓冲区大小以适应192KB SRAM
#define FMU_V3_STACK_SIZE 2048      // 优化栈大小

// 针对FMU-V3的缓冲区管理
typedef struct {
    mmio_access_record_t records[FMU_V3_MAX_BUFFER_SIZE];
    volatile size_t head;
    volatile size_t tail;
    volatile size_t count;
    volatile bool overflow;
} fmu_v3_buffer_t;
```

#### 11.6.2 性能监控
```c
// FMU-V3特定的性能计数器
typedef struct {
    uint64_t gpio_accesses;
    uint64_t timer_accesses;
    uint64_t uart_accesses;
    uint64_t spi_accesses;
    uint64_t i2c_accesses;
    uint64_t dma_accesses;
    uint64_t rcc_accesses;
    uint64_t adc_accesses;
} fmu_v3_peripheral_stats_t;
```

### 11.7 FMU-V3测试和验证

#### 11.7.1 硬件测试
```bash
# FMU-V3硬件测试脚本
#!/bin/bash

echo "Testing MMIO Monitor on FMU-V3..."

# 启动MMIO监控
mmio_monitor start

# 测试GPIO访问
echo "Testing GPIO access..."
gpio test

# 测试定时器访问
echo "Testing timer access..."
pwm test

# 测试串口访问
echo "Testing UART access..."
serial_test

# 测试SPI访问
echo "Testing SPI access..."
spi test

# 查看MMIO监控状态
mmio_monitor status

# 停止MMIO监控
mmio_monitor stop
```

#### 11.7.2 性能基准测试
```c
// FMU-V3性能测试
void fmu_v3_performance_test() {
    const uint32_t iterations = 10000;
    hrt_abstime start_time = hrt_absolute_time();

    // 测试GPIO访问性能
    for (uint32_t i = 0; i < iterations; i++) {
        uint32_t value = getreg32(STM32_GPIOA_BASE);
        putreg32(value, STM32_GPIOA_BASE);
    }

    hrt_abstime end_time = hrt_absolute_time();
    uint64_t total_time = end_time - start_time;

    printf("FMU-V3 GPIO Performance: %llu μs for %u operations\n",
           total_time, iterations);
}
```

## 12. 参考文献

1. PX4-Autopilot源码: `src/modules/logger/logger.cpp`
2. PX4 MMIO访问机制分析: `Document/PX4_MMIO访问机制分析.md`
3. PX4日志系统分析: `Document/PX4日志系统分析.md`
4. PX4模块后台运行机制分析: `Document/PX4模块后台运行机制分析.md`
5. NuttX操作系统源码: `platforms/nuttx/NuttX/nuttx/arch/arm/src/common/arm_arch.h`
6. STM32F4硬件定义: `platforms/nuttx/NuttX/nuttx/arch/arm/src/stm32/hardware/stm32f40xxx_memorymap.h`
7. FMU-V3板级配置: `boards/px4/fmu-v3/src/board_config.h`
8. FMU-V3 NuttX配置: `boards/px4/fmu-v3/nuttx-config/include/board.h`
9. PX4 Developer Guide: https://dev.px4.io/
