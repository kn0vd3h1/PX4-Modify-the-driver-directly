# PX4 MMIO Monitor 模块完整实现文档

## 文档信息

- **文档版本**: v1.0
- **创建日期**: 2024
- **最后更新**: 2024
- **作者**: PX4 Development Team
- **模块名称**: mmio_monitor
- **功能**: 全局MMIO（内存映射I/O）访问监控系统

---

## 目录

1. [概述](#概述)
2. [设计目标](#设计目标)
3. [架构设计](#架构设计)
4. [新增文件清单](#新增文件清单)
5. [修改文件清单](#修改文件清单)
6. [详细实现](#详细实现)
7. [配置说明](#配置说明)
8. [编译集成](#编译集成)
9. [测试验证](#测试验证)
10. [问题与解决](#问题与解决)

---

## 概述

MMIO Monitor 模块是一个全局MMIO访问监控系统，通过透明地替换底层寄存器访问宏，实现对PX4系统中所有外设MMIO访问的实时监控和日志记录。

### 核心功能

1. **全局监控**: 自动拦截所有通过 `getreg8/16/32` 和 `putreg8/16/32` 宏的寄存器访问
2. **透明替换**: 对现有代码零侵入，无需修改任何应用层代码
3. **实时记录**: 记录每次访问的详细信息（时间戳、地址、数值、调用者信息等）
4. **性能优化**: 使用环形缓冲区、频率限制等技术降低系统开销
5. **数据持久化**: 将监控数据保存到SD卡的CSV文件中

---

## 设计目标

### 功能目标

- ✅ 监控所有MMIO寄存器访问（GPIO、SPI、I2C、UART、定时器等）
- ✅ 记录详细的访问元数据（时间戳、任务ID、PC地址、操作类型等）
- ✅ 最小化对系统实时性的影响
- ✅ 支持长时间运行的数据采集

### 技术目标

- ✅ 零代码侵入：通过宏替换实现透明监控
- ✅ 低开销：使用频率限制和优化算法降低CPU占用
- ✅ 线程安全：使用临界区和原子操作保证数据一致性
- ✅ 可配置：通过配置选项启用/禁用监控功能

---

## 架构设计

### 系统架构图

```
┌─────────────────────────────────────────────────────────┐
│                   应用层代码                              │
│  (GPIO/SPI/I2C/UART驱动程序等)                          │
└────────────────┬────────────────────────────────────────┘
                 │
                 │ 调用 getreg/putreg 宏
                 ▼
┌─────────────────────────────────────────────────────────┐
│            arm_arch.h (宏替换层)                         │
│  ┌──────────────────────────────────────────────────┐  │
│  │ CONFIG_MMIO_MONITOR_ENABLED=y                     │  │
│  │   ↓                                                │  │
│  │ getreg32() → mmio_mon_getreg32()                  │  │
│  │ putreg32() → mmio_mon_putreg32()                  │  │
│  │                                                   │  │
│  │ CONFIG_MMIO_MONITOR_ENABLED=n                    │  │
│  │   ↓                                                │  │
│  │ getreg32() → (*(volatile uint32_t *)(a))          │  │
│  │ putreg32() → (*(volatile uint32_t *)(a) = (v))   │  │
│  └──────────────────────────────────────────────────┘  │
└────────────────┬────────────────────────────────────────┘
                 │
                 │ 监控函数调用
                 ▼
┌─────────────────────────────────────────────────────────┐
│              mmio_wrap.c (包装函数层)                    │
│  - mmio_mon_getreg8/16/32()                             │
│  - mmio_mon_putreg8/16/32()                             │
│  - 频率限制与性能优化                                    │
│  - 调用者信息采集（PC、任务ID）                          │
└────────────────┬────────────────────────────────────────┘
                 │
                 │ 日志条目推送
                 ▼
┌─────────────────────────────────────────────────────────┐
│              mmio_log.c (日志管理层)                     │
│  - 环形缓冲区管理                                         │
│  - 双缓冲机制                                            │
│  - 线程安全的入队/出队                                  │
└────────────────┬────────────────────────────────────────┘
                 │
                 │ 批量数据获取
                 ▼
┌─────────────────────────────────────────────────────────┐
│            mmio_monitor.c (主模块)                      │
│  - 周期性批量读取日志                                    │
│  - 写入CSV文件到SD卡                                     │
│  - 信号处理和退出机制                                    │
└─────────────────────────────────────────────────────────┘
```

### 数据流

```
寄存器访问 → 宏替换 → 监控包装函数 → 日志入队 → 批量读取 → CSV文件写入
```

### 关键组件

1. **宏替换层** (`arm_arch.h`): 根据配置条件替换寄存器访问宏
2. **包装函数层** (`mmio_wrap.c`): 实际执行寄存器访问并记录日志
3. **日志管理层** (`mmio_log.c`): 管理环形缓冲区和双缓冲机制
4. **主模块** (`mmio_monitor.c`): 批量读取日志并写入文件

---

## 新增文件清单

### 1. 核心源文件

#### 1.1 `src/modules/mmio_monitor/mmio_log.h`
- **类型**: 头文件
- **功能**: 定义日志系统的数据结构和接口
- **关键内容**:
  - `mmio_log_entry_t` 结构体定义
  - 环形缓冲区大小定义（128条目）
  - 日志操作函数声明

#### 1.2 `src/modules/mmio_monitor/mmio_log.c`
- **类型**: 源文件
- **功能**: 实现日志系统的环形缓冲区和双缓冲机制
- **关键特性**:
  - 线程安全的入队/出队操作
  - 双缓冲机制防止数据丢失
  - 批量数据处理优化

#### 1.3 `src/modules/mmio_monitor/mmio_wrap.h`
- **类型**: 头文件
- **功能**: 定义MMIO监控包装函数的接口
- **关键内容**:
  - `mmio_mon_getreg8/16/32()` 函数声明
  - `mmio_mon_putreg8/16/32()` 函数声明
  - 初始化函数声明

#### 1.4 `src/modules/mmio_monitor/mmio_wrap.c`
- **类型**: 源文件
- **功能**: 实现MMIO监控包装函数
- **关键特性**:
  - 频率限制算法（自适应采样率）
  - 调用者PC地址获取（通过LR寄存器）
  - 任务ID获取（通过getpid()）
  - 时间戳缓存优化

#### 1.5 `src/modules/mmio_monitor/mmio_monitor.c`
- **类型**: 源文件
- **功能**: 主模块，负责批量读取日志并写入CSV文件
- **关键特性**:
  - 50ms周期性批量数据读取
  - CSV文件写入（带缓冲优化）
  - 信号处理（优雅退出）
  - 运行时间限制
  - 退出标志文件检测

### 2. 构建系统文件

#### 2.1 `src/modules/mmio_monitor/CMakeLists.txt`
- **类型**: CMake构建脚本
- **功能**: 定义模块的编译规则和依赖
- **关键内容**:
  - 模块源文件列表
  - 条件编译支持（CONFIG_MMIO_MONITOR_ENABLED）

#### 2.2 `src/modules/mmio_monitor/Kconfig`
- **类型**: Kconfig配置文件
- **功能**: 定义模块的配置选项
- **配置项**:
  - `MODULES_MMIO_MONITOR`: 模块启用开关
  - `MMIO_MONITOR_ENABLED`: 监控功能启用开关
  - `MMIO_MONITOR_FREQUENCY_LIMIT`: 频率限制配置

---

## 修改文件清单

### 1. NuttX内核层修改

#### 1.1 `platforms/nuttx/NuttX/nuttx/arch/arm/src/common/arm_arch.h`
- **修改类型**: 宏替换层实现
- **修改内容**:
  - 添加条件包含 `mmio_wrap.h`
  - 添加条件宏替换 `getreg/putreg` 宏
- **关键代码片段**:

```c
/* 条件包含 mmio_wrap.h */
# ifdef CONFIG_MMIO_MONITOR_ENABLED
# include "../../../../../src/modules/mmio_monitor/mmio_wrap.h"
# endif

# ifdef CONFIG_MMIO_MONITOR_ENABLED
/* 覆盖原始寄存器访问宏 - MMIO监控模式 */
# define getreg8(a)           mmio_mon_getreg8((uintptr_t)(a))
# define putreg8(v,a)         mmio_mon_putreg8((uint8_t)(v), (uintptr_t)(a))
# define getreg16(a)          mmio_mon_getreg16((uintptr_t)(a))
# define putreg16(v,a)        mmio_mon_putreg16((uint16_t)(v), (uintptr_t)(a))
# define getreg32(a)          mmio_mon_getreg32((uintptr_t)(a))
# define putreg32(v,a)        mmio_mon_putreg32((uint32_t)(v), (uintptr_t)(a))
# else
/* 禁用 MMIO 监控：使用原始直接访问（零开销） */
# define getreg8(a)           (*(volatile uint8_t *)(a))
/* ... */
# endif
```

### 2. 构建系统修改

#### 2.1 `platforms/nuttx/NuttX/CMakeLists.txt`
- **修改类型**: 编译选项传递
- **修改目的**: 将 `CONFIG_MMIO_MONITOR_ENABLED` 宏传递给NuttX内核编译
- **修改内容**:
  - 添加defconfig检查逻辑
  - 在编译arch目录时传递宏定义
- **关键代码片段**:

```cmake
###############################################################################
# Check for CONFIG_MMIO_MONITOR_ENABLED in defconfig
###############################################################################
set(MMIO_MONITOR_EXTRAFLAGS "")
file(STRINGS ${NUTTX_DEFCONFIG} DEFCONFIG_CONTENTS)
foreach(line ${DEFCONFIG_CONTENTS})
	if(line MATCHES "^CONFIG_MMIO_MONITOR_ENABLED=y")
		set(MMIO_MONITOR_EXTRAFLAGS "-DCONFIG_MMIO_MONITOR_ENABLED=1")
		message(STATUS "CONFIG_MMIO_MONITOR_ENABLED found in defconfig, will be passed to NuttX kernel compilation")
		break()
	endif()
endforeach()

# 在编译arch目录时传递宏定义
if (NOT CONFIG_BUILD_FLAT)
	add_nuttx_dir(arch arch/${CONFIG_ARCH}/src n "${MMIO_MONITOR_EXTRAFLAGS}" arch)
	add_nuttx_dir(karch arch/arm/src y "-D__KERNEL__ ${MMIO_MONITOR_EXTRAFLAGS}" karch)
else()
	add_nuttx_dir(arch arch/${CONFIG_ARCH}/src y "-D__KERNEL__ ${MMIO_MONITOR_EXTRAFLAGS}" all)
endif()
```

### 3. 配置文件修改

#### 3.1 `boards/px4/fmu-v3/nuttx-config/nsh/defconfig`
- **修改类型**: 添加配置选项
- **修改内容**:
```
CONFIG_MMIO_MONITOR_ENABLED=y
```

#### 3.2 `boards/px4/fmu-v3/default.px4board`
- **修改类型**: 添加配置选项
- **修改内容**:
```
CONFIG_MMIO_MONITOR_ENABLED=y
```

---

## 详细实现

### 1. 日志数据结构

#### 1.1 日志条目结构 (`mmio_log_entry_t`)

```c
typedef struct {
    uint64_t timestamp;    // 时间戳（微秒）
    uint16_t task_id;      // 任务ID或进程ID
    uint32_t pc;           // 调用者程序计数器（LR寄存器值）
    uint8_t  type;         // 操作类型：MMIO_READ (0) 或 MMIO_WRITE (1)
    uint32_t addr;         // MMIO访问地址
    uint8_t  size;         // 访问字节数（1/2/4）
    uint32_t val_before;   // 操作前的值（写入时有效）
    uint32_t val_after;    // 操作后的值
    uint32_t seq;          // 序列号（单调递增）
} mmio_log_entry_t;
```

#### 1.2 环形缓冲区设计

- **大小**: 128条目
- **实现**: 使用位掩码实现高效的环形索引计算
- **线程安全**: 使用临界区保护（`enter_critical_section/leave_critical_section`）

### 2. 监控包装函数实现

#### 2.1 读取函数 (`mmio_mon_getreg32`)

**关键特性**:
- 实际寄存器访问使用直接内存访问（避免循环调用）
- 自适应频率限制（根据访问频率动态调整采样间隔）
- 时间戳缓存（每10次调用更新一次，减少系统调用开销）

**实现逻辑**:
```
1. 使用DIRECT_GETREG32直接读取寄存器值
2. 检查频率限制（最小5ms间隔，高频时增加到20ms）
3. 获取调用者信息（PC、任务ID、时间戳）
4. 创建日志条目并推入环形缓冲区
5. 返回读取的值
```

#### 2.2 写入函数 (`mmio_mon_putreg32`)

**关键特性**:
- 写入前读取旧值（记录val_before）
- 执行实际写入操作
- 频率限制（1ms最小间隔）

**实现逻辑**:
```
1. 读取写入前的寄存器值
2. 执行实际写入操作
3. 检查频率限制
4. 创建日志条目（包含val_before和val_after）
5. 推入环形缓冲区
```

### 3. 调用者信息获取

#### 3.1 程序计数器（PC）获取

```c
static inline uint32_t get_caller_pc(void)
{
    uint32_t lr;
    __asm volatile("mov %0, lr" : "=r"(lr));
    return lr;
}
```

- **原理**: 读取ARM链接寄存器（LR），包含调用者返回地址
- **限制**: 在某些编译优化下可能不够准确，但足以追踪调用链

#### 3.2 任务ID获取

```c
static inline uint16_t current_task_id(void)
{
    return (uint16_t)getpid();
}
```

- **原理**: 使用NuttX的`getpid()`获取当前进程ID作为任务标识

#### 3.3 时间戳获取

```c
uint64_t now_us(void)
{
    // 每10次调用更新一次时间戳，减少系统调用开销
    if (++timestamp_counter % 10 == 0) {
        struct timespec ts;
        clock_gettime(CLOCK_REALTIME, &ts);
        cached_timestamp = (uint64_t)ts.tv_sec * 1000000ULL + ts.tv_nsec / 1000;
    }
    return cached_timestamp;
}
```

- **优化**: 使用缓存减少系统调用开销
- **精度**: 微秒级时间戳

### 4. 双缓冲机制

#### 4.1 设计目的

防止高频访问时环形缓冲区溢出导致数据丢失。

#### 4.2 实现原理

- **主缓冲区**: 实时接收监控数据
- **后台缓冲区**: 当主缓冲区使用率超过75%时，执行交换
- **交换策略**:
  - 原子交换头尾指针
  - 交换缓冲区数据
  - 后台线程从后台缓冲区读取数据写入文件

#### 4.3 关键函数

```c
bool mmio_log_should_swap(void);              // 检查是否需要交换
void mmio_log_swap_buffers(void);             // 执行缓冲区交换
int mmio_log_get_background_data(...);        // 从后台缓冲区获取数据
void mmio_log_clear_background_buffer(void); // 清空后台缓冲区
```

### 5. 主模块实现

#### 5.1 初始化流程

```
1. 检查CONFIG_MMIO_MONITOR_ENABLED是否启用
2. 初始化ulog文件（创建CSV文件，写入表头）
3. 初始化MMIO日志系统（mmio_log_init）
4. 设置信号处理器（SIGINT/SIGTERM/SIGQUIT）
5. 记录开始时间
```

#### 5.2 主循环逻辑

```
while (!_should_exit) {
    1. 休眠50ms（降低CPU负载）
    2. 检查是否需要交换缓冲区（mmio_log_should_swap）
    3. 从后台缓冲区批量读取数据
    4. 写入CSV文件（带缓冲）
    5. 定期刷新文件缓冲区
    6. 检查退出条件：
       - 退出标志文件（/fs/microsd/mmio_log/STOP）
       - 运行时间限制
       - 信号处理标志
}
```

#### 5.3 CSV文件格式

**文件头**:
```
# MMIO Monitor Log File
# Format: CSV with MMIO access records
# Generated by PX4 MMIO Monitor
```

**列标题**:
```
timestamp,seq,task_id,pc,type,size,addr,val_before,val_after
```

**数据行示例**:
```
1699123456789,1,2,0x08012345,0,4,0x40021000,0,0x00000001
1699123456790,2,2,0x08012350,1,4,0x40021004,0x00000000,0x00000010
```

### 6. 性能优化技术

#### 6.1 频率限制

- **自适应采样**: 根据访问频率动态调整采样间隔
  - 低频访问: 5ms间隔（200Hz）
  - 中频访问: 10ms间隔（100Hz）
  - 高频访问: 20ms间隔（50Hz）

#### 6.2 时间戳缓存

- 每10次调用更新一次系统时间
- 大幅减少`clock_gettime()`系统调用次数

#### 6.3 批量处理

- 50ms周期批量读取日志条目
- 减少临界区竞争
- 提高文件写入效率

#### 6.4 文件缓冲

- 使用16KB stdio缓冲区
- 每100次写入刷新一次（`fflush`）
- 每10秒同步一次（`fsync`）

---

## 配置说明

### 1. Kconfig配置选项

#### 1.1 MODULES_MMIO_MONITOR
- **类型**: bool
- **默认值**: y
- **说明**: 启用mmio_monitor模块

#### 1.2 MMIO_MONITOR_ENABLED
- **类型**: bool
- **默认值**: y
- **依赖**: MODULES_MMIO_MONITOR
- **说明**: 启用全局MMIO访问监控功能

#### 1.3 MMIO_MONITOR_FREQUENCY_LIMIT
- **类型**: int
- **默认值**: 1
- **单位**: 毫秒
- **说明**: MMIO访问日志的最小时间间隔

### 2. defconfig配置

需要在以下文件中添加配置：

**`boards/px4/fmu-v3/nuttx-config/nsh/defconfig`**:
```
CONFIG_MMIO_MONITOR_ENABLED=y
```

**`boards/px4/fmu-v3/default.px4board`**:
```
CONFIG_MMIO_MONITOR_ENABLED=y
```

### 3. 配置方法

#### 方法1: 通过menuconfig
```bash
make px4_fmu-v3_default menuconfig
# 导航到 Modules → mmio_monitor
# 启用 CONFIG_MMIO_MONITOR_ENABLED
```

#### 方法2: 直接修改配置文件
```bash
echo "CONFIG_MMIO_MONITOR_ENABLED=y" >> boards/px4/fmu-v3/nuttx-config/nsh/defconfig
echo "CONFIG_MMIO_MONITOR_ENABLED=y" >> boards/px4/fmu-v3/default.px4board
```

---

## 编译集成

### 1. 编译步骤

```bash
# 1. 确保配置已启用
grep CONFIG_MMIO_MONITOR_ENABLED boards/px4/fmu-v3/nuttx-config/nsh/defconfig

# 2. 清理之前的构建
make clean

# 3. 编译固件
make px4_fmu-v3_default

# 4. 验证符号
nm build/px4_fmu-v3_default/px4_fmu-v3_default.elf | grep mmio_mon
```

### 2. 编译验证

编译成功后，应该能看到以下符号：

```
T mmio_monitor_init
T mmio_monitor_main
T mmio_mon_getreg8
T mmio_mon_getreg16
T mmio_mon_getreg32
T mmio_mon_putreg8
T mmio_mon_putreg16
T mmio_mon_putreg32
```

### 3. 编译时宏传递验证

在CMake配置阶段，应该看到以下消息：

```
-- CONFIG_MMIO_MONITOR_ENABLED found in defconfig, will be passed to NuttX kernel compilation
```

---

## 测试验证

### 1. 基本功能测试

#### 1.1 模块启动测试
```bash
nsh> mmio_monitor test
```

**预期输出**:
```
INFO  [mmio_monitor] MMIO Monitor (ulog version) starting...
INFO  [mmio_monitor] Global MMIO monitoring ENABLED → ulog
INFO  [mmio_monitor] test mode: monitoring enabled, logger will record MMIO
```

#### 1.2 监控运行测试
```bash
nsh> mmio_monitor
```

**预期输出**:
```
INFO  [mmio_monitor] MMIO Monitor (ulog version) starting...
INFO  [mmio_monitor] Global MMIO monitoring ENABLED → ulog
INFO  [mmio_monitor] Starting MMIO monitoring → ulog (50 ms period, no time limit)
INFO  [mmio_monitor] Created ulog file: /fs/microsd/mmio_log/mmio_2412011430.csv successfully
```

#### 1.3 检查日志文件
```bash
nsh> ls /fs/microsd/mmio_log/
```

应该能看到生成的CSV文件。

### 2. 数据验证

#### 2.1 CSV文件格式验证
```bash
# 查看文件头
nsh> head -n 5 /fs/microsd/mmio_log/mmio_*.csv

# 查看数据行
nsh> tail -n 10 /fs/microsd/mmio_log/mmio_*.csv
```

#### 2.2 数据内容验证

检查CSV文件应包含：
- 时间戳列（递增）
- 序列号列（单调递增）
- 任务ID列（有效进程ID）
- PC地址列（十六进制格式）
- 操作类型列（0=读取，1=写入）
- 地址列（寄存器地址）
- 数值列（十六进制或十进制）

### 3. 性能测试

#### 3.1 运行时间限制测试
```bash
nsh> mmio_monitor time 60
```

应该运行60秒后自动退出。

#### 3.2 退出机制测试

**方法1: Ctrl+C**
```bash
nsh> mmio_monitor
# 按 Ctrl+C
```

**方法2: 退出标志文件**
```bash
nsh> touch /fs/microsd/mmio_log/STOP
```

### 4. 压力测试

#### 4.1 高频访问测试
```bash
nsh> mmio_monitor attack
```

模拟高频MMIO访问，验证系统稳定性。

---

## 问题与解决

### 问题1: 宏替换未生效

**现象**:
- 编译后使用`nm`命令检查，看不到`mmio_mon_getreg*`等函数符号
- 所有寄存器访问仍然是直接内存访问

**原因**:
- `CONFIG_MMIO_MONITOR_ENABLED`宏没有传递到NuttX内核编译阶段
- `arm_arch.h`中的条件编译判断失败

**解决方案**:
修改`platforms/nuttx/NuttX/CMakeLists.txt`，在编译arch目录时传递宏定义：

```cmake
# 检查defconfig中是否有CONFIG_MMIO_MONITOR_ENABLED=y
set(MMIO_MONITOR_EXTRAFLAGS "")
file(STRINGS ${NUTTX_DEFCONFIG} DEFCONFIG_CONTENTS)
foreach(line ${DEFCONFIG_CONTENTS})
	if(line MATCHES "^CONFIG_MMIO_MONITOR_ENABLED=y")
		set(MMIO_MONITOR_EXTRAFLAGS "-DCONFIG_MMIO_MONITOR_ENABLED=1")
		break()
	endif()
endforeach()

# 在编译arch目录时传递宏定义
add_nuttx_dir(arch arch/${CONFIG_ARCH}/src n "${MMIO_MONITOR_EXTRAFLAGS}" arch)
add_nuttx_dir(karch arch/arm/src y "-D__KERNEL__ ${MMIO_MONITOR_EXTRAFLAGS}" karch)
```

### 问题2: 头文件路径问题

**现象**:
- 编译错误：找不到`mmio_wrap.h`

**原因**:
- `arm_arch.h`中相对路径不正确

**解决方案**:
使用正确的相对路径：
```c
# include "../../../../../src/modules/mmio_monitor/mmio_wrap.h"
```

### 问题3: 环形缓冲区溢出

**现象**:
- 高频访问时数据丢失

**解决方案**:
实现双缓冲机制：
- 当主缓冲区使用率超过75%时触发交换
- 后台线程从后台缓冲区读取数据
- 主缓冲区继续接收新数据

### 问题4: 性能影响

**现象**:
- 监控启用后系统响应变慢

**解决方案**:
- 实现自适应频率限制
- 时间戳缓存（每10次调用更新一次）
- 批量数据处理（50ms周期）
- 文件缓冲优化（16KB缓冲区）

### 问题5: 文件写入风暴

**现象**:
- 频繁的`write()`系统调用导致系统负载过高

**解决方案**:
- 使用stdio文件流（`fdopen`）
- 设置16KB缓冲区（`setvbuf`）
- 每100次写入刷新一次（`fflush`）
- 每10秒同步一次（`fsync`）

---

## 代码统计

### 新增代码行数

- `mmio_log.h`: 83行
- `mmio_log.c`: 207行
- `mmio_wrap.h`: 60行
- `mmio_wrap.c`: 319行
- `mmio_monitor.c`: 477行
- `CMakeLists.txt`: 32行
- `Kconfig`: 28行

**总计**: 约1,206行新增代码

### 修改代码行数

- `arm_arch.h`: +15行（新增条件编译）
- `CMakeLists.txt`: +15行（新增宏传递逻辑）
- `defconfig`: +1行（配置选项）
- `default.px4board`: +1行（配置选项）

**总计**: 约32行修改

---

## 文件路径清单

### 新增文件

```
src/modules/mmio_monitor/
├── mmio_log.h
├── mmio_log.c
├── mmio_wrap.h
├── mmio_wrap.c
├── mmio_monitor.c
├── CMakeLists.txt
└── Kconfig
```

### 修改文件

```
platforms/nuttx/NuttX/nuttx/arch/arm/src/common/
└── arm_arch.h

platforms/nuttx/NuttX/
└── CMakeLists.txt

boards/px4/fmu-v3/nuttx-config/nsh/
└── defconfig

boards/px4/fmu-v3/
└── default.px4board
```

---

## 关键代码片段

### 1. 宏替换实现

**文件**: `platforms/nuttx/NuttX/nuttx/arch/arm/src/common/arm_arch.h`

```c
# ifdef CONFIG_MMIO_MONITOR_ENABLED
/* 覆盖原始寄存器访问宏 - MMIO监控模式 */
# define getreg8(a)           mmio_mon_getreg8((uintptr_t)(a))
# define putreg8(v,a)         mmio_mon_putreg8((uint8_t)(v), (uintptr_t)(a))
# define getreg16(a)          mmio_mon_getreg16((uintptr_t)(a))
# define putreg16(v,a)        mmio_mon_putreg16((uint16_t)(v), (uintptr_t)(a))
# define getreg32(a)          mmio_mon_getreg32((uintptr_t)(a))
# define putreg32(v,a)        mmio_mon_putreg32((uint32_t)(v), (uintptr_t)(a))
# else
/* 禁用 MMIO 监控：使用原始直接访问（零开销） */
# define getreg8(a)           (*(volatile uint8_t *)(a))
# define putreg8(v,a)         (*(volatile uint8_t *)(a) = (v))
# define getreg16(a)          (*(volatile uint16_t *)(a))
# define putreg16(v,a)        (*(volatile uint16_t *)(a) = (v))
# define getreg32(a)          (*(volatile uint32_t *)(a))
# define putreg32(v,a)        (*(volatile uint32_t *)(a) = (v))
# endif
```

### 2. 环形缓冲区实现

**文件**: `src/modules/mmio_monitor/mmio_log.c`

```c
int mmio_log_push(const mmio_log_entry_t *e)
{
    int ret = -1;
    irqstate_t flags = enter_critical_section();
    uint32_t h = g_head;
    uint32_t n = (h + 1) & MMIO_RING_MASK;

    if (n != g_tail) {
        g_ring[h] = *e;
        g_head = n;
        atomic_fetch_add_explicit(&g_total_count, 1, memory_order_seq_cst);
        ret = 0;
    }

    leave_critical_section(flags);
    return ret;
}
```

### 3. 监控包装函数实现

**文件**: `src/modules/mmio_monitor/mmio_wrap.c`

```c
uint32_t mmio_mon_getreg32(uintptr_t addr)
{
    uint32_t val = *(volatile uint32_t *)addr;

    /* 智能频率限制 */
    static uint32_t last_log_time = 0;
    static uint32_t access_count = 0;
    uint32_t current_time = now_us() / 1000;

    uint32_t min_interval = 5; // 最小5ms间隔
    if (access_count > 1000) {
        min_interval = 20; // 高频时增加到20ms
    } else if (access_count > 500) {
        min_interval = 10; // 中频时10ms
    }

    if (current_time - last_log_time < min_interval) {
        access_count++;
        return val;
    }

    last_log_time = current_time;
    access_count = 0;

    mmio_log_entry_t e = {
        .timestamp = now_us(),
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

---

## 总结

MMIO Monitor模块通过以下关键技术实现了全局MMIO访问监控：

1. **宏替换技术**: 在编译时透明替换寄存器访问宏
2. **性能优化**: 频率限制、时间戳缓存、批量处理
3. **线程安全**: 临界区和原子操作保证数据一致性
4. **数据持久化**: CSV格式文件存储，便于后续分析

该模块实现了对PX4系统所有外设MMIO访问的透明监控，为系统调试、安全分析和性能优化提供了重要支持。

---

## 附录

### A. 编译命令参考

```bash
# 完整编译流程
make clean
make px4_fmu-v3_default

# 验证宏定义
grep CONFIG_MMIO_MONITOR_ENABLED build/px4_fmu-v3_default/NuttX/nuttx/include/nuttx/config.h

# 验证符号
nm build/px4_fmu-v3_default/px4_fmu-v3_default.elf | grep mmio_mon
```

### B. 运行时命令参考

```bash
# 启动监控
mmio_monitor

# 测试模式
mmio_monitor test

# 运行60秒
mmio_monitor time 60

# 查看帮助
mmio_monitor help

# 创建退出标志
touch /fs/microsd/mmio_log/STOP
```

### C. 文件格式说明

**CSV列说明**:
- `timestamp`: 微秒时间戳
- `seq`: 序列号（单调递增）
- `task_id`: 任务/进程ID
- `pc`: 调用者PC地址（十六进制）
- `type`: 操作类型（0=读取，1=写入）
- `size`: 访问大小（1/2/4字节）
- `addr`: 寄存器地址（十六进制）
- `val_before`: 操作前值（十六进制）
- `val_after`: 操作后值（十六进制）

---

**文档结束**

