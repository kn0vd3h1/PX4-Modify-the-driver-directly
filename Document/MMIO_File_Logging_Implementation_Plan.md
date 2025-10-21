# MMIO文件日志系统实现方案

## 需求分析

### 当前问题
- MMIO访问非常频繁，控制台输出无法有效记录所有数据
- 需要将监控到的MMIO访问数据保存为文件
- 方便后续进行数据分析和处理
- 需要借助现有日志系统实现

### 目标
1. 将MMIO访问数据保存到文件
2. 支持多种数据格式（CSV、二进制等）
3. 实现文件轮转和大小限制
4. 提供数据查询和统计功能
5. 集成到PX4现有日志系统

## 实现方案

### 方案一：基于PX4日志系统集成

#### 1.1 使用PX4的ulog系统
**优点**：
- 与PX4现有日志系统完全集成
- 支持数据压缩和高效存储
- 有现成的工具链支持数据分析
- 支持实时日志查看

**实现步骤**：
1. 定义MMIO访问的ulog消息格式
2. 在MMIO监控模块中集成ulog发布
3. 使用PX4的日志记录机制

**消息格式**：
```c
struct mmio_access_s {
    uint64_t timestamp;    // 时间戳
    uint32_t address;      // MMIO地址
    uint32_t value;        // 访问的值
    uint8_t size;         // 访问大小(8/16/32位)
    uint8_t type;         // 访问类型(读/写)
    uint8_t padding[2];   // 对齐填充
};
```

#### 1.2 使用PX4的logger模块
**优点**：
- 自动文件管理
- 支持SD卡存储
- 支持日志轮转
- 集成到PX4启动流程

### 方案二：独立文件日志系统

#### 2.1 CSV格式日志
**优点**：
- 易于阅读和解析
- 支持Excel等工具直接打开
- 便于数据分析和可视化

**文件格式**：
```csv
timestamp,address,value,size,type,description
1234567890,0x40013c14,0x00000001,32,W,EXTI_PR
1234567891,0x4001300c,0x12345678,32,R,SPI1_DR
```

#### 2.2 二进制格式日志
**优点**：
- 存储效率高
- 读写速度快
- 支持大数据量

**文件格式**：
```c
struct mmio_log_entry {
    uint64_t timestamp;
    uint32_t address;
    uint32_t value;
    uint8_t size;
    uint8_t type;
    uint8_t reserved[2];
};
```

### 方案三：混合方案

#### 3.1 实时数据流 + 定期文件输出
- 使用内存缓冲区存储实时数据
- 定期将数据写入文件
- 支持多种输出格式

#### 3.2 分级日志记录
- 关键地址：详细记录
- 普通地址：统计记录
- 忽略地址：不记录

## 推荐实现方案

### 主推方案：PX4 ulog集成 + CSV备份

#### 优势
1. **完全集成**：与PX4现有日志系统无缝集成
2. **高效存储**：ulog格式压缩效率高
3. **工具支持**：有现成的分析工具
4. **实时监控**：支持实时日志查看
5. **备份机制**：CSV格式作为备份，便于人工分析

#### 实现架构

```
MMIO监控模块
    ↓
ulog发布 (主要)
    ↓
PX4 Logger模块
    ↓
SD卡存储 (.ulg文件)
    ↓
数据分析工具

同时
    ↓
CSV文件输出 (备份)
    ↓
SD卡存储 (.csv文件)
    ↓
Excel/数据分析工具
```

#### 技术实现

1. **ulog消息定义**
```c
// 在msg/mmio_access.msg中定义
uint64 timestamp    # 时间戳(微秒)
uint32 address      # MMIO地址
uint32 value        # 访问的值
uint8 size          # 访问大小(8/16/32位)
uint8 type          # 访问类型(0=读,1=写)
```

2. **MMIO监控模块修改**
```c
// 添加ulog发布
#include <uORB/topics/mmio_access.h>

// 在process_entry函数中发布消息
void process_entry(const mmio_log_entry_t *e) {
    struct mmio_access_s mmio_msg;
    mmio_msg.timestamp = e->ts_us;
    mmio_msg.address = e->addr;
    mmio_msg.value = e->val_after;
    mmio_msg.size = e->size;
    mmio_msg.type = e->type;

    orb_publish(ORB_ID(mmio_access), mmio_pub, &mmio_msg);
}
```

3. **CSV备份机制**
```c
// 定期将数据写入CSV文件
static void write_csv_backup(void) {
    // 实现CSV文件写入逻辑
}
```

## 实现步骤

### 第一阶段：基础ulog集成
1. 定义MMIO访问消息格式
2. 修改MMIO监控模块发布ulog消息
3. 测试基本功能

### 第二阶段：文件管理优化
1. 实现文件轮转机制
2. 添加文件大小限制
3. 优化存储效率

### 第三阶段：数据分析支持
1. 开发数据分析工具
2. 实现实时监控界面
3. 添加统计和报告功能

### 第四阶段：高级功能
1. 实现数据过滤和采样
2. 添加数据压缩
3. 支持远程日志传输

## 性能考虑

### 存储空间
- ulog格式：约1KB/1000条记录
- CSV格式：约2KB/1000条记录
- 建议：每小时约10-50MB数据

### 性能影响
- ulog发布：微秒级延迟
- 文件写入：毫秒级延迟
- 建议：异步写入，避免阻塞主循环

### 内存使用
- 消息缓冲区：约1MB
- 文件缓冲区：约4KB
- 总内存开销：<2MB

## 配置选项

### 日志级别
- DEBUG：记录所有MMIO访问
- INFO：记录重要MMIO访问
- WARN：只记录异常访问

### 存储选项
- 启用/禁用文件日志
- 选择存储格式(ulog/CSV/两者)
- 设置文件大小限制
- 配置轮转策略

### 过滤选项
- 按地址范围过滤
- 按访问类型过滤
- 按频率过滤

## 总结

推荐使用**PX4 ulog集成 + CSV备份**的混合方案，既能充分利用PX4现有基础设施，又能提供灵活的数据分析能力。该方案具有良好的扩展性和维护性，能够满足MMIO监控数据存储和分析的需求。
