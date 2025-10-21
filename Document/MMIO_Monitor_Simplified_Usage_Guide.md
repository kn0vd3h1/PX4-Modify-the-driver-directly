# MMIO监控功能恢复 - 简化版本使用指南

## 🎯 功能概述

已恢复MMIO监控功能，但移除了可能导致系统不稳定的复杂功能，确保系统稳定性的同时提供核心监控能力。

## 📋 功能特性

### ✅ 已恢复的功能
- **MMIO访问监控** - 检测MMIO读写操作
- **地址统计** - 跟踪访问频率
- **报警机制** - 检测异常高频访问
- **忽略地址** - 过滤已知正常的高频访问地址
- **状态输出** - 定期输出监控状态

### ❌ 已移除的功能
- **文件日志** - 避免文件系统问题
- **复杂统计** - 简化算法减少CPU占用
- **启动延迟** - 立即开始监控
- **大量数据结构** - 减少内存使用

## 🔧 配置参数

### 核心配置
```c
#define ALERT_THRESHOLD 1000     // 报警阈值：每秒同地址写入超过此数量时报警
#define WINDOW_MS       1000     // 时间窗口：1000毫秒（1秒）
#define MAX_TRACKED_ADDRS 32     // 最大跟踪地址数量（减少内存使用）
```

### 忽略地址列表
```c
static const uint32_t ignore_addresses[] = {
    0x40013c14,  // EXTI_PR - 外部中断挂起寄存器
    0x40011004,  // USART1_DR
    0x40020014,  // GPIOx_ODR
    0x40020818,  // GPIOC端口寄存器
    0x4001300c,  // SPI1数据/状态寄存器
    0x40026408,  // DMA2控制器寄存器
    0x40026428,  // DMA2中断状态寄存器
    0x400264b8,  // DMA2通道配置寄存器
    0x40026440,  // DMA2通道数据寄存器
};
```

## 📊 资源使用

### 内存使用情况
- **Flash使用**: 2,067,153 字节 / 2,032 KB = **99.35%**
- **SRAM使用**: 70,200 字节 / 192 KB = **35.71%**
- **CCSRAM使用**: 0 字节 / 64 KB = **0.00%**

### 与原始版本对比
| 资源类型 | 原始版本 | 简化版本 | 改善 |
|---------|---------|---------|------|
| **Flash使用** | 99.33% | 99.35% | 基本持平 |
| **SRAM使用** | 36.49% | 35.71% | 减少0.78% |
| **跟踪地址** | 128个 | 32个 | 减少75% |
| **文件操作** | 有 | 无 | 完全移除 |

## 🚀 使用步骤

### 1. 烧录固件
```bash
# 固件位置
build/px4_fmu-v3_default/px4_fmu-v3_default.px4
```

### 2. 启动监控
```bash
# 在NSH中执行
nsh> mmio_monitor start
```

### 3. 观察输出
启动后应该看到类似输出：
```
INFO  [mmio_monitor] started (SIMPLIFIED FUNCTIONAL MODE).
INFO  [mmio_monitor] monitor pid=1234
INFO  [mmio_monitor] Configuration:
INFO  [mmio_monitor]   - Alert threshold: 1000 accesses/sec
INFO  [mmio_monitor]   - Max tracked addresses: 32
INFO  [mmio_monitor]   - Ignoring 9 addresses
INFO  [mmio_monitor]   - File logging: DISABLED
INFO  [mmio_monitor] MMIO monitoring active - starting main loop
```

### 4. 监控状态
每30秒会输出状态信息：
```
INFO  [mmio_monitor] Status: processed 1234 entries, tracking 5 addresses
```

### 5. 报警信息
如果检测到异常访问，会输出：
```
WARN  [mmio_monitor] ALERT: MMIO flood at 0x40012345 count=1500
```

## 🔍 逐步验证计划

### 阶段1: 基础功能验证
1. **烧录固件** - 确保编译成功
2. **启动监控** - 验证模块正常启动
3. **观察B/E灯** - 确保红灯不常亮
4. **检查状态输出** - 验证定期状态报告

### 阶段2: 监控功能验证
1. **正常操作测试** - 进行正常的飞控操作
2. **观察监控输出** - 检查是否检测到MMIO访问
3. **验证忽略地址** - 确认已知地址不触发报警
4. **检查统计功能** - 验证地址统计正常工作

### 阶段3: 报警功能验证
1. **降低报警阈值** - 临时降低`ALERT_THRESHOLD`进行测试
2. **触发报警** - 验证报警机制工作正常
3. **恢复阈值** - 将阈值恢复到正常值
4. **长期运行测试** - 验证系统稳定性

### 阶段4: 功能扩展（可选）
1. **添加新忽略地址** - 根据需要添加更多忽略地址
2. **调整监控参数** - 根据实际情况调整阈值和窗口
3. **添加更多功能** - 逐步添加需要的功能

## ⚠️ 注意事项

### 系统稳定性
- **监控B/E灯状态** - 如果红灯常亮，立即停止使用
- **观察系统性能** - 确保不影响正常飞控功能
- **内存使用** - 监控内存使用情况

### 功能限制
- **无文件日志** - 无法保存监控数据到文件
- **有限跟踪** - 最多跟踪32个地址
- **简化统计** - 统计逻辑相对简单

### 调试建议
- **逐步测试** - 不要一次性启用所有功能
- **记录问题** - 记录任何异常情况
- **备份固件** - 保留工作正常的固件版本

## 🔧 参数调整

### 调整报警阈值
```c
// 在mmio_monitor.c中修改
#define ALERT_THRESHOLD 500   // 降低阈值，更容易触发报警
```

### 调整跟踪地址数量
```c
// 在mmio_monitor.c中修改
#define MAX_TRACKED_ADDRS 64  // 增加跟踪地址数量
```

### 添加忽略地址
```c
// 在ignore_addresses数组中添加
static const uint32_t ignore_addresses[] = {
    // 现有地址...
    0x40012345,  // 新添加的忽略地址
};
```

## 📊 监控数据解读

### 状态输出解读
```
INFO  [mmio_monitor] Status: processed 1234 entries, tracking 5 addresses
```
- **processed 1234 entries**: 处理了1234个MMIO访问记录
- **tracking 5 addresses**: 当前跟踪5个不同的地址

### 报警输出解读
```
WARN  [mmio_monitor] ALERT: MMIO flood at 0x40012345 count=1500
```
- **0x40012345**: 发生异常访问的MMIO地址
- **count=1500**: 在1秒时间窗口内访问了1500次

## 🎯 下一步计划

1. **立即测试** - 烧录固件并验证基础功能
2. **逐步验证** - 按照验证计划逐步测试
3. **记录结果** - 记录测试结果和发现的问题
4. **功能扩展** - 根据需要逐步添加功能

## 📄 相关文档

- **`MMIO_Monitor_Red_Light_Analysis_Report.md`** - 问题分析报告
- **`MMIO_File_Logging_Usage_Guide.md`** - 文件日志使用说明（已禁用）
- **`MMIO_Flood_Alert_Analysis.md`** - MMIO flood报警分析

---

**总结**: 已恢复MMIO监控功能，移除了可能导致系统不稳定的复杂功能。现在可以逐步验证功能，确保系统稳定性的同时实现MMIO监控目标。
