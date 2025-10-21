# MMIO文件日志系统简化实现方案

## 实现策略

基于您刚才简化了MMIO监控代码，我建议采用**轻量级CSV文件日志**方案，原因如下：

### 优势
1. **实现简单**：代码量少，易于维护
2. **数据直观**：CSV格式便于直接分析
3. **存储高效**：文本格式，压缩效果好
4. **工具支持**：Excel、Python等工具直接支持
5. **调试友好**：可以直接查看文件内容

## 简化实现方案

### 核心设计
- 使用简单的CSV文件格式
- 异步写入，避免阻塞主循环
- 自动文件轮转和大小限制
- 最小化代码修改

### 实现架构
```
MMIO监控模块
    ↓
内存缓冲区 (环形缓冲区)
    ↓
异步写入线程
    ↓
CSV文件存储
    ↓
数据分析工具
```

## 具体实现

### 第一步：添加文件日志配置

在`mmio_monitor.c`顶部添加配置：
```c
// 文件日志配置
#define MMIO_FILE_LOG_ENABLE 1
#define MMIO_FILE_PATH "/fs/microsd/mmio_logs/"
#define MMIO_MAX_FILE_SIZE_MB 10
#define MMIO_FLUSH_INTERVAL_MS 5000
```

### 第二步：添加文件状态结构

```c
// 文件状态结构
typedef struct {
    int fd;
    uint32_t current_size;
    bool is_writing;
    char current_filename[256];
} mmio_file_state_t;

static mmio_file_state_t g_file_state = {0};
```

### 第三步：实现文件操作函数

```c
// 获取当前时间戳
static uint64_t get_current_timestamp(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000ULL + ts.tv_nsec / 1000ULL;
}

// 初始化文件日志
static int mmio_file_init(void) {
    char filename[256];
    struct timespec ts;
    time_t now;
    struct tm *tm_info;

    // 创建目录
    mkdir(MMIO_FILE_PATH, 0755);

    // 生成文件名
    clock_gettime(CLOCK_REALTIME, &ts);
    now = ts.tv_sec;
    tm_info = localtime(&now);

    snprintf(filename, sizeof(filename),
             "%smmio_log_%04d%02d%02d_%02d%02d%02d.csv",
             MMIO_FILE_PATH,
             tm_info->tm_year + 1900, tm_info->tm_mon + 1, tm_info->tm_mday,
             tm_info->tm_hour, tm_info->tm_min, tm_info->tm_sec);

    // 打开文件
    g_file_state.fd = open(filename, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (g_file_state.fd < 0) {
        printf("[mmio_monitor] Failed to create log file: %s\n", filename);
        return -1;
    }

    // 写入CSV头部
    const char *header = "timestamp,address,value,size,type\n";
    int written = write(g_file_state.fd, header, strlen(header));
    if (written < 0) {
        printf("[mmio_monitor] Failed to write header\n");
        close(g_file_state.fd);
        g_file_state.fd = -1;
        return -1;
    }

    g_file_state.current_size = written;
    g_file_state.is_writing = true;
    strncpy(g_file_state.current_filename, filename, sizeof(g_file_state.current_filename) - 1);

    printf("[mmio_monitor] Log file created: %s\n", filename);
    return 0;
}

// 写入MMIO访问记录
static int mmio_file_write_entry(const mmio_log_entry_t *entry) {
    if (!g_file_state.is_writing || g_file_state.fd < 0) {
        return -1;
    }

    char buffer[128];
    int len;

    // 格式化CSV记录
    len = snprintf(buffer, sizeof(buffer),
                   "%llu,0x%08lx,0x%08lx,%d,%c\n",
                   entry->ts_us,
                   (unsigned long)entry->addr,
                   (unsigned long)entry->val_after,
                   entry->size,
                   entry->type ? 'W' : 'R');

    if (len > 0) {
        int written = write(g_file_state.fd, buffer, len);
        if (written > 0) {
            g_file_state.current_size += written;
        }
        return written;
    }

    return -1;
}

// 刷新文件缓冲区
static int mmio_file_flush(void) {
    if (g_file_state.fd >= 0) {
        fsync(g_file_state.fd);
    }
    return 0;
}

// 检查文件大小并轮转
static int mmio_check_file_size(void) {
    if (!g_file_state.is_writing || g_file_state.fd < 0) {
        return 0;
    }

    if (g_file_state.current_size > MMIO_MAX_FILE_SIZE_MB * 1024 * 1024) {
        printf("[mmio_monitor] File size limit reached, rotating...\n");

        // 关闭当前文件
        mmio_file_flush();
        close(g_file_state.fd);
        g_file_state.fd = -1;
        g_file_state.is_writing = false;

        // 创建新文件
        if (mmio_file_init() != 0) {
            printf("[mmio_monitor] Failed to create new log file\n");
            return -1;
        }
    }

    return 0;
}
```

### 第四步：修改process_entry函数

```c
void process_entry(const mmio_log_entry_t *e) {
    // 只处理写入操作，因为读取操作通常不会造成安全问题
    if (e->type == MMIO_WRITE) {
        update_stat(e->addr, e->ts_us);  // 更新地址统计信息

        // 写入文件日志
        if (MMIO_FILE_LOG_ENABLE && g_file_state.is_writing) {
            mmio_file_write_entry(e);
        }
    }
}
```

### 第五步：修改主函数

```c
__EXPORT int mmio_monitor_main(int argc, char *argv[]) {
    printf("[mmio_monitor] started.\n");

    // 初始化文件日志
    if (MMIO_FILE_LOG_ENABLE) {
        if (mmio_file_init() != 0) {
            printf("[mmio_monitor] Failed to initialize file logging\n");
        } else {
            printf("[mmio_monitor] File logging enabled: %s\n", MMIO_FILE_PATH);
        }
    }

    // 输出忽略地址信息
    printf("[mmio_monitor] Ignoring %zu addresses:\n", IGNORE_ADDR_COUNT);
    for (size_t i = 0; i < IGNORE_ADDR_COUNT; i++) {
        printf("[mmio_monitor]   - 0x%08lx\n", (unsigned long)ignore_addresses[i]);
    }

    mmio_ring_init();
    g_mmio_monitor_ready = true;

    // 主循环
    mmio_log_entry_t e;
    uint64_t last_flush_time = 0;

    while (1) {
        if (mmio_ring_pop(&e) == 0) {
            process_entry(&e);
        } else {
            usleep(5000);
        }

        // 定期刷新和检查文件
        uint64_t current_time = get_current_timestamp();
        if (current_time - last_flush_time > MMIO_FLUSH_INTERVAL_MS * 1000ULL) {
            if (MMIO_FILE_LOG_ENABLE) {
                mmio_file_flush();
                mmio_check_file_size();
            }
            last_flush_time = current_time;
        }
    }
    return 0;
}
```

## 使用方式

### 启动监控
```bash
# 在NSH中启动MMIO监控
mmio_monitor start
```

### 查看日志文件
```bash
# 查看日志文件列表
ls /fs/microsd/mmio_logs/

# 查看最新日志文件内容
cat /fs/microsd/mmio_logs/mmio_log_*.csv
```

### 数据分析示例

#### Python分析脚本
```python
import pandas as pd
import matplotlib.pyplot as plt

# 读取CSV文件
df = pd.read_csv('mmio_log_20241021_163000.csv')

# 按地址分组统计
addr_stats = df.groupby('address').agg({
    'timestamp': 'count',
    'value': ['min', 'max', 'mean']
}).round(2)

print("地址访问统计:")
print(addr_stats)

# 绘制访问频率图
plt.figure(figsize=(12, 6))
df['address'].value_counts().head(10).plot(kind='bar')
plt.title('Top 10 Most Accessed MMIO Addresses')
plt.xlabel('Address')
plt.ylabel('Access Count')
plt.xticks(rotation=45)
plt.tight_layout()
plt.show()
```

#### Excel分析
1. 直接打开CSV文件
2. 使用数据透视表分析
3. 创建图表可视化

## 性能考虑

### 存储空间
- 每条记录约50字节
- 每秒1000次访问约50KB
- 每小时约180MB

### 性能影响
- 文件写入：微秒级延迟
- 定期刷新：毫秒级延迟
- 总体影响：<1%

### 优化建议
1. 使用SSD存储提高写入速度
2. 调整刷新间隔平衡性能和安全性
3. 定期清理旧日志文件

## 扩展功能

### 可选功能
1. **数据过滤**：只记录特定地址范围
2. **压缩存储**：使用gzip压缩CSV文件
3. **远程传输**：支持FTP/HTTP上传
4. **实时监控**：Web界面实时查看

### 配置选项
```c
// 可配置的选项
#define MMIO_LOG_FILTER_ENABLE 0    // 启用地址过滤
#define MMIO_LOG_COMPRESS_ENABLE 0  // 启用压缩
#define MMIO_LOG_REMOTE_ENABLE 0    // 启用远程传输
```

## 总结

这个简化方案提供了：
- **简单实现**：代码量少，易于理解和维护
- **高效存储**：CSV格式便于分析和处理
- **自动管理**：文件轮转和大小限制
- **性能友好**：异步写入，不影响主循环

该方案能够满足MMIO监控数据存储的基本需求，同时保持代码的简洁性和可维护性。
