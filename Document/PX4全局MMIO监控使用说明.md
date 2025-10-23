# PX4全局MMIO监控使用说明

## 概述

PX4全局MMIO监控系统通过替换底层寄存器访问宏，实现了对所有外设MMIO访问的透明监控。系统会自动记录所有寄存器读写操作，并将日志保存到SD卡中。

## 功能特点

### 1. 全局监控覆盖
- **所有外设访问**：GPIO、SPI、I2C、UART、定时器、DMA、RCC等
- **透明监控**：对现有代码无影响，无需修改应用层代码
- **实时记录**：所有寄存器访问都会被实时记录

### 2. 详细日志信息
- **时间戳**：精确到微秒的访问时间
- **任务ID**：执行访问的任务/进程ID
- **程序计数器**：调用者PC地址
- **操作类型**：读取或写入
- **访问地址**：寄存器地址
- **访问大小**：8位、16位或32位
- **数据值**：操作前后的寄存器值
- **序列号**：单调递增的访问序列

### 3. 性能优化
- **频率限制**：最多每1ms记录一次，防止系统过载
- **非阻塞**：使用环形缓冲区，不影响系统实时性
- **内存优化**：小缓冲区设计，减少内存占用

## 使用方法

### 1. 启用全局监控

在编译前需要启用全局MMIO监控：

```bash
# 方法1：通过menuconfig配置
make px4_fmu-v3_default menuconfig
# 在配置中启用 CONFIG_MMIO_MONITOR_ENABLED=y

# 方法2：直接修改defconfig文件
echo "CONFIG_MMIO_MONITOR_ENABLED=y" >> boards/px4/fmu-v3/nuttx-config/nsh/defconfig
```

### 2. 编译固件

```bash
make px4_fmu-v3_default
```

### 3. 运行监控

在QGC的NSH终端中执行：

```bash
# 启动全局MMIO监控
nsh> mmio_monitor

# 检查监控状态
nsh> mmio_monitor test

# 运行攻击模拟测试
nsh> mmio_monitor attack

# 显示帮助信息
nsh> mmio_monitor help
```

## 命令说明

### `mmio_monitor`
启动全局MMIO监控，开始记录所有寄存器访问。

**输出示例：**
```
INFO  [mmio_monitor] MMIO Monitor starting...
INFO  [mmio_monitor] Global MMIO monitoring is ENABLED
INFO  [mmio_monitor] All register accesses will be monitored and logged
INFO  [mmio_monitor] Starting global MMIO monitoring...
INFO  [mmio_monitor] All register accesses will be logged to SD card
INFO  [mmio_monitor] Waiting 2 seconds for system stability...
INFO  [mmio_monitor] MMIO monitoring initialized successfully
INFO  [mmio_monitor] Monitoring all register accesses...
INFO  [mmio_monitor] Log files will be saved to SD card with format: MMIO_YYMMDDHHMM.CSV
INFO  [mmio_monitor] MMIO monitoring active - 60 seconds elapsed
```

### `mmio_monitor test`
检查全局MMIO监控是否已启用。

**输出示例：**
```
INFO  [mmio_monitor] Test mode - checking if monitoring is enabled
INFO  [mmio_monitor] Global MMIO monitoring status: ENABLED
```

### `mmio_monitor attack`
运行攻击模拟，生成测试MMIO访问以验证监控功能。

**输出示例：**
```
INFO  [mmio_monitor] Attack simulation mode - generating test MMIO accesses
INFO  [mmio_monitor] Initializing MMIO monitoring...
INFO  [mmio_monitor] Waiting 2 seconds for system stability...
INFO  [mmio_monitor] Starting MMIO attack simulation...
INFO  [mmio_monitor] MMIO attack simulation completed
```

### `mmio_monitor help`
显示使用帮助信息。

**输出示例：**
```
INFO  [mmio_monitor] MMIO Monitor Usage:
INFO  [mmio_monitor]   mmio_monitor          - Start global MMIO monitoring
INFO  [mmio_monitor]   mmio_monitor test     - Test if monitoring is enabled
INFO  [mmio_monitor]   mmio_monitor attack   - Run attack simulation with monitoring
INFO  [mmio_monitor]   mmio_monitor help     - Show this help
```

## 日志文件格式

### 文件命名
日志文件保存在SD卡的`/fs/microsd/`目录下，命名格式为：
```
MMIO_YYMMDDHHMM.CSV
```
例如：`MMIO_2410230945.CSV`（2024年10月23日09:45）

### CSV格式
日志文件采用CSV格式，包含以下字段：

```csv
timestamp,seq,task_id,pc,type,addr,size,val_before,val_after
1737523456789,1,123,0x08001234,R,0x40020000,4,0,0x00000001
1737523456790,2,123,0x08001238,W,0x40020004,4,0x00000000,0x00000002
```

**字段说明：**
- `timestamp`：时间戳（微秒）
- `seq`：序列号
- `task_id`：任务ID
- `pc`：程序计数器（十六进制）
- `type`：操作类型（R=读取，W=写入）
- `addr`：访问地址（十六进制）
- `size`：访问大小（字节）
- `val_before`：操作前值（十六进制）
- `val_after`：操作后值（十六进制）

## 监控范围

### 覆盖的外设
通过替换`arm_arch.h`中的寄存器访问宏，系统可以监控：

1. **GPIO访问**
   - 所有GPIO端口的配置和读写操作
   - 地址范围：0x40020000-0x40022000

2. **SPI访问**
   - SPI1-SPI6的所有寄存器操作
   - 地址范围：0x40013000-0x40016000

3. **I2C访问**
   - I2C1-I2C3的所有寄存器操作
   - 地址范围：0x40005400-0x40006000

4. **UART访问**
   - USART1-USART6的所有寄存器操作
   - 地址范围：0x40011000-0x40012000

5. **定时器访问**
   - TIM1-TIM14的所有寄存器操作
   - 地址范围：0x40000000-0x40015000

6. **DMA访问**
   - DMA1-DMA2的所有寄存器操作
   - 地址范围：0x40026000-0x40027000

7. **RCC访问**
   - 时钟控制寄存器的所有操作
   - 地址范围：0x40023800-0x40024000

8. **其他外设**
   - ADC、DAC、CAN、USB等所有外设访问

## 性能影响

### 系统开销
- **CPU开销**：每次寄存器访问增加约1-2μs延迟
- **内存开销**：环形缓冲区占用约2KB内存
- **存储开销**：日志文件大小约1MB/小时（取决于访问频率）

### 优化措施
- **频率限制**：最多每1ms记录一次，减少日志量
- **非阻塞设计**：不影响系统实时性
- **小缓冲区**：减少内存占用

## 故障排除

### 常见问题

1. **监控未启用**
   ```
   WARN  [mmio_monitor] Global MMIO monitoring is DISABLED
   ```
   **解决方案**：确保在编译前启用了`CONFIG_MMIO_MONITOR_ENABLED`

2. **日志文件未创建**
   - 检查SD卡是否正确插入
   - 检查SD卡是否有足够空间
   - 检查文件系统是否正常挂载

3. **系统性能下降**
   - 检查是否启用了频率限制
   - 考虑增加频率限制间隔
   - 检查环形缓冲区是否溢出

### 调试命令

```bash
# 检查SD卡状态
nsh> ls /fs/microsd/

# 检查日志文件
nsh> ls /fs/microsd/MMIO_*

# 查看系统内存使用
nsh> free

# 查看任务状态
nsh> ps
```

## 技术实现

### 架构设计
```
应用层 → 设备驱动层 → STM32 HAL层 → [监控层] → ARM架构层 → 硬件寄存器
```

### 关键文件
- `platforms/nuttx/NuttX/nuttx/arch/arm/src/common/arm_arch.h`：寄存器访问宏定义
- `src/modules/mmio_monitor/mmio_wrap.c`：监控包装函数
- `src/modules/mmio_monitor/mmio_writer.c`：日志写入器
- `src/modules/mmio_monitor/mmio_log.c`：环形缓冲区管理

### 编译配置
- `src/modules/mmio_monitor/Kconfig`：配置选项
- `src/modules/mmio_monitor/CMakeLists.txt`：编译规则

## 总结

PX4全局MMIO监控系统提供了一个强大的工具来分析和调试外设访问行为。通过透明的监控机制，开发者可以：

1. **分析系统行为**：了解外设访问模式和频率
2. **调试硬件问题**：追踪异常的寄存器访问
3. **性能优化**：识别性能瓶颈和优化机会
4. **安全分析**：检测潜在的硬件攻击行为

系统设计充分考虑了实时性和性能要求，在提供详细监控信息的同时，最小化对系统性能的影响。
