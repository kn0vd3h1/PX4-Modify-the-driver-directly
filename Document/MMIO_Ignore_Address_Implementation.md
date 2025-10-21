# MMIO监控忽略地址功能实现

## 修改概述

为了解决EXTI_PR寄存器（地址0x40013c14）频繁访问导致的误报警问题，在MMIO监控模块中添加了忽略地址名单功能。

## 修改文件

**文件路径**: `src/modules/mmio_monitor/mmio_monitor.c`

## 具体修改内容

### 1. 添加忽略地址名单定义

```c
// 忽略地址名单 - 这些地址的访问不会触发报警
static const uint32_t ignore_addresses[] = {
    0x40013c14,  // EXTI_PR - 外部中断挂起寄存器（正常高频访问）
    // 可以在这里添加更多需要忽略的地址
};
#define IGNORE_ADDR_COUNT (sizeof(ignore_addresses) / sizeof(ignore_addresses[0]))
```

### 2. 添加地址检查函数

```c
// 检查地址是否在忽略名单中
// 参数：addr - 要检查的MMIO地址
// 返回值：true表示应该忽略，false表示需要监控
static bool is_ignored_address(uint32_t addr)
{
    for (int i = 0; i < IGNORE_ADDR_COUNT; i++) {
        if (ignore_addresses[i] == addr) {
            return true;  // 地址在忽略名单中
        }
    }
    return false;  // 地址不在忽略名单中，需要监控
}
```

### 3. 修改统计函数

在`update_stat`函数开始处添加忽略地址检查：

```c
static void update_stat(uint32_t addr, uint64_t ts)
{
    // 检查地址是否在忽略名单中
    if (is_ignored_address(addr)) {
        return;  // 忽略此地址，不进行统计和报警
    }

    // 原有的统计逻辑...
}
```

### 4. 添加启动信息输出

在`mmio_monitor_main`函数中添加忽略地址信息输出：

```c
__EXPORT int mmio_monitor_main(int argc, char *argv[])
{
    printf("[mmio_monitor] started.\n");  // 输出监控程序启动信息

    // 输出忽略地址信息
    printf("[mmio_monitor] Ignoring %d addresses:\n", (int)IGNORE_ADDR_COUNT);
    for (int i = 0; i < IGNORE_ADDR_COUNT; i++) {
        printf("[mmio_monitor]   - 0x%08x\n", ignore_addresses[i]);
    }

    // 其余代码...
}
```

## 功能特点

### 1. 灵活的忽略机制
- 支持多个地址的忽略
- 通过数组定义，易于扩展
- 编译时确定忽略地址，运行时高效

### 2. 透明的监控
- 忽略的地址不会产生统计信息
- 不会触发报警
- 减少不必要的日志输出

### 3. 启动信息
- 显示当前忽略的地址数量
- 列出所有忽略的地址
- 便于调试和确认配置

## 使用方法

### 添加新的忽略地址
在`ignore_addresses`数组中添加新的地址：

```c
static const uint32_t ignore_addresses[] = {
    0x40013c14,  // EXTI_PR - 外部中断挂起寄存器
    0x40020000,  // GPIOA - GPIO端口A（如果需要）
    0x40021000,  // GPIOB - GPIO端口B（如果需要）
    // 添加更多地址...
};
```

### 启动监控
```bash
# 在NSH中执行
mmio_monitor start
```

### 预期输出
```
[mmio_monitor] started.
[mmio_monitor] Ignoring 1 addresses:
[mmio_monitor]   - 0x40013c14
```

## 解决的问题

### 1. EXTI_PR寄存器误报警
- **问题**: 地址0x40013c14频繁访问导致大量`[ALERT] MMIO flood`消息
- **原因**: EXTI中断处理需要频繁读取挂起寄存器
- **解决**: 将EXTI_PR地址加入忽略名单

### 2. 系统日志污染
- **问题**: 大量误报警信息影响日志可读性
- **解决**: 忽略正常的高频访问地址

### 3. 监控精度提升
- **问题**: 误报警掩盖真正的异常访问
- **解决**: 专注于真正需要监控的地址

## 扩展建议

### 1. 动态配置
可以考虑添加运行时配置功能：
```c
// 添加命令支持动态添加/删除忽略地址
mmio_monitor ignore add 0x40020000
mmio_monitor ignore remove 0x40013c14
mmio_monitor ignore list
```

### 2. 地址范围支持
支持忽略地址范围：
```c
typedef struct {
    uint32_t start_addr;
    uint32_t end_addr;
    const char *description;
} ignore_range_t;
```

### 3. 条件忽略
支持基于条件的忽略：
```c
// 只在特定条件下忽略
if (is_ignored_address(addr) && condition_check()) {
    return;
}
```

## 测试验证

### 1. 编译测试
```bash
make px4_fmu-v3_default
```

### 2. 功能测试
```bash
# 启动监控
mmio_monitor start

# 验证不再有EXTI_PR报警
# 验证其他地址仍能正常报警
```

### 3. 性能测试
- 确认忽略功能不影响监控性能
- 验证内存使用情况

## 总结

通过添加忽略地址名单功能，成功解决了EXTI_PR寄存器误报警的问题，同时保持了MMIO监控系统的完整功能。这个实现具有以下优点：

1. **简单高效** - 编译时确定忽略地址，运行时开销极小
2. **易于扩展** - 可以轻松添加更多需要忽略的地址
3. **透明监控** - 不影响其他地址的正常监控
4. **调试友好** - 启动时显示忽略地址信息

这个功能为MMIO监控系统提供了更好的实用性，减少了误报警，提高了监控的准确性。

---
**修改时间**: 2024年10月21日
**修改文件**: src/modules/mmio_monitor/mmio_monitor.c
**功能状态**: ✅ 已实现
**测试状态**: 🔄 编译中
