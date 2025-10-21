# MMIO文件日志系统技术实现细节

## 实现方案选择

基于分析，推荐使用**PX4 ulog集成 + CSV备份**方案，原因如下：

### 优势分析
1. **完全集成**：与PX4现有日志系统无缝集成
2. **高效存储**：ulog格式压缩效率高，适合高频数据
3. **工具支持**：有现成的分析工具（Flight Review、pyulog等）
4. **实时监控**：支持实时日志查看和分析
5. **备份机制**：CSV格式作为备份，便于人工分析

## 技术实现架构

```
MMIO监控模块
    ↓
ulog发布 (主要数据流)
    ↓
PX4 Logger模块
    ↓
SD卡存储 (.ulg文件)
    ↓
数据分析工具 (Flight Review, pyulog)

同时
    ↓
CSV文件输出 (备份数据)
    ↓
SD卡存储 (.csv文件)
    ↓
Excel/数据分析工具
```

## 详细实现步骤

### 第一步：定义ulog消息格式

#### 1.1 创建消息定义文件
**文件位置**: `msg/mmio_access.msg`

```msg
# MMIO访问记录消息
uint64 timestamp    # 时间戳(微秒)
uint32 address      # MMIO地址
uint32 value        # 访问的值
uint8 size          # 访问大小(8/16/32位)
uint8 type          # 访问类型(0=读,1=写)
uint8 reserved[2]   # 保留字段，用于对齐
```

#### 1.2 更新CMakeLists.txt
在`src/modules/mmio_monitor/CMakeLists.txt`中添加：
```cmake
px4_add_module(
    MODULE modules__mmio_monitor
    MAIN mmio_monitor
    SRCS
        mmio_monitor.c
        mmio_wrap.c
        mmio_log.c
        mmio_attack_sim.c
    DEPENDS
        uORB
    )
```

### 第二步：修改MMIO监控模块

#### 2.1 添加ulog支持
```c
// 在mmio_monitor.c中添加
#include <uORB/topics/mmio_access.h>
#include <uORB/uORB.h>

// 全局变量
static orb_advert_t mmio_pub = nullptr;
static struct mmio_access_s mmio_msg;

// 初始化ulog发布
static int mmio_ulog_init(void) {
    mmio_pub = orb_advertise(ORB_ID(mmio_access), &mmio_msg);
    if (mmio_pub == nullptr) {
        printf("[mmio_monitor] Failed to advertise mmio_access topic\n");
        return -1;
    }
    printf("[mmio_monitor] ulog publishing enabled\n");
    return 0;
}
```

#### 2.2 修改process_entry函数
```c
void process_entry(const mmio_log_entry_t *e) {
    // 只处理写入操作，因为读取操作通常不会造成安全问题
    if (e->type == MMIO_WRITE) {
        update_stat(e->addr, e->ts_us);  // 更新地址统计信息

        // 发布ulog消息
        if (mmio_pub != nullptr) {
            mmio_msg.timestamp = e->ts_us;
            mmio_msg.address = e->addr;
            mmio_msg.value = e->val_after;
            mmio_msg.size = e->size;
            mmio_msg.type = e->type;
            mmio_msg.reserved[0] = 0;
            mmio_msg.reserved[1] = 0;

            orb_publish(ORB_ID(mmio_access), mmio_pub, &mmio_msg);
        }
    }
}
```

#### 2.3 修改主函数
```c
__EXPORT int mmio_monitor_main(int argc, char *argv[]) {
    printf("[mmio_monitor] started.\n");

    // 初始化ulog发布
    if (mmio_ulog_init() != 0) {
        printf("[mmio_monitor] Failed to initialize ulog publishing\n");
        return -1;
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
    while (1) {
        if (mmio_ring_pop(&e) == 0) {
            process_entry(&e);
        } else {
            usleep(5000);
        }
    }
    return 0;
}
```

### 第三步：添加CSV备份功能

#### 3.1 CSV文件管理
```c
// CSV文件配置
#define CSV_LOG_ENABLE 1
#define CSV_LOG_PATH "/fs/microsd/mmio_logs/"
#define CSV_MAX_FILE_SIZE_MB 10
#define CSV_FLUSH_INTERVAL_MS 5000

// CSV文件状态
typedef struct {
    int fd;
    uint32_t current_size;
    bool is_writing;
    char current_filename[256];
} csv_file_state_t;

static csv_file_state_t g_csv_state = {0};

// 初始化CSV文件
static int csv_file_init(void) {
    char filename[256];
    struct timespec ts;
    time_t now;
    struct tm *tm_info;

    // 创建目录
    mkdir(CSV_LOG_PATH, 0755);

    // 生成文件名
    clock_gettime(CLOCK_REALTIME, &ts);
    now = ts.tv_sec;
    tm_info = localtime(&now);

    snprintf(filename, sizeof(filename),
             "%smmio_log_%04d%02d%02d_%02d%02d%02d.csv",
             CSV_LOG_PATH,
             tm_info->tm_year + 1900, tm_info->tm_mon + 1, tm_info->tm_mday,
             tm_info->tm_hour, tm_info->tm_min, tm_info->tm_sec);

    // 打开文件
    g_csv_state.fd = open(filename, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (g_csv_state.fd < 0) {
        printf("[mmio_monitor] Failed to create CSV file: %s\n", filename);
        return -1;
    }

    // 写入CSV头部
    const char *header = "timestamp,address,value,size,type,description\n";
    int written = write(g_csv_state.fd, header, strlen(header));
    if (written < 0) {
        printf("[mmio_monitor] Failed to write CSV header\n");
        close(g_csv_state.fd);
        g_csv_state.fd = -1;
        return -1;
    }

    g_csv_state.current_size = written;
    g_csv_state.is_writing = true;
    strncpy(g_csv_state.current_filename, filename, sizeof(g_csv_state.current_filename) - 1);

    printf("[mmio_monitor] CSV file created: %s\n", filename);
    return 0;
}
```

#### 3.2 CSV数据写入
```c
// 写入CSV记录
static int csv_write_entry(const mmio_log_entry_t *entry) {
    if (!g_csv_state.is_writing || g_csv_state.fd < 0) {
        return -1;
    }

    char buffer[256];
    int len;

    // 获取地址描述
    const char *desc = get_address_description(entry->addr);

    // 格式化CSV记录
    len = snprintf(buffer, sizeof(buffer),
                   "%llu,0x%08lx,0x%08lx,%d,%c,%s\n",
                   entry->ts_us,
                   (unsigned long)entry->addr,
                   (unsigned long)entry->val_after,
                   entry->size,
                   entry->type ? 'W' : 'R',
                   desc);

    if (len > 0) {
        int written = write(g_csv_state.fd, buffer, len);
        if (written > 0) {
            g_csv_state.current_size += written;
        }
        return written;
    }

    return -1;
}

// 获取地址描述
static const char *get_address_description(uint32_t addr) {
    // 根据地址返回描述
    if (addr == 0x40013c14) return "EXTI_PR";
    if (addr == 0x50003000) return "AHB2_UNKNOWN";
    if (addr == 0x40026408) return "DMA2_CTRL";
    if (addr == 0x40020818) return "GPIOC";
    if (addr == 0x4001300c) return "SPI1_DR";
    if (addr == 0x40026428) return "DMA2_ISR";
    if (addr == 0x400264b8) return "DMA2_CCR";
    if (addr == 0x40026440) return "DMA2_CNDTR";
    return "UNKNOWN";
}
```

### 第四步：集成到主循环

#### 4.1 修改process_entry函数
```c
void process_entry(const mmio_log_entry_t *e) {
    // 只处理写入操作
    if (e->type == MMIO_WRITE) {
        update_stat(e->addr, e->ts_us);

        // 发布ulog消息
        if (mmio_pub != nullptr) {
            mmio_msg.timestamp = e->ts_us;
            mmio_msg.address = e->addr;
            mmio_msg.value = e->val_after;
            mmio_msg.size = e->size;
            mmio_msg.type = e->type;
            mmio_msg.reserved[0] = 0;
            mmio_msg.reserved[1] = 0;

            orb_publish(ORB_ID(mmio_access), mmio_pub, &mmio_msg);
        }

        // 写入CSV文件
        if (CSV_LOG_ENABLE && g_csv_state.is_writing) {
            csv_write_entry(e);
        }
    }
}
```

#### 4.2 添加文件管理
```c
// 检查文件大小并轮转
static int csv_check_file_size(void) {
    if (!g_csv_state.is_writing || g_csv_state.fd < 0) {
        return 0;
    }

    if (g_csv_state.current_size > CSV_MAX_FILE_SIZE_MB * 1024 * 1024) {
        printf("[mmio_monitor] CSV file size limit reached, rotating...\n");

        // 关闭当前文件
        close(g_csv_state.fd);
        g_csv_state.fd = -1;
        g_csv_state.is_writing = false;

        // 创建新文件
        if (csv_file_init() != 0) {
            printf("[mmio_monitor] Failed to create new CSV file\n");
            return -1;
        }
    }

    return 0;
}

// 刷新文件缓冲区
static int csv_flush(void) {
    if (g_csv_state.fd >= 0) {
        fsync(g_csv_state.fd);
    }
    return 0;
}
```

#### 4.3 修改主循环
```c
__EXPORT int mmio_monitor_main(int argc, char *argv[]) {
    printf("[mmio_monitor] started.\n");

    // 初始化ulog发布
    if (mmio_ulog_init() != 0) {
        printf("[mmio_monitor] Failed to initialize ulog publishing\n");
        return -1;
    }

    // 初始化CSV文件
    if (CSV_LOG_ENABLE) {
        if (csv_file_init() != 0) {
            printf("[mmio_monitor] Failed to initialize CSV logging\n");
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
        if (current_time - last_flush_time > CSV_FLUSH_INTERVAL_MS * 1000ULL) {
            if (CSV_LOG_ENABLE) {
                csv_flush();
                csv_check_file_size();
            }
            last_flush_time = current_time;
        }
    }
    return 0;
}
```

## 配置选项

### 编译时配置
```c
// 在mmio_monitor.c顶部添加配置选项
#define MMIO_ULOG_ENABLE 1        // 启用ulog发布
#define MMIO_CSV_ENABLE 1         // 启用CSV文件日志
#define MMIO_CSV_PATH "/fs/microsd/mmio_logs/"  // CSV文件路径
#define MMIO_CSV_MAX_SIZE_MB 10   // CSV文件最大大小
#define MMIO_CSV_FLUSH_MS 5000    // CSV刷新间隔
```

### 运行时配置
```c
// 添加NSH命令支持
static int mmio_cmd_enable_csv(int argc, char *argv[]) {
    if (g_csv_state.is_writing) {
        printf("[mmio_monitor] CSV logging already enabled\n");
        return 0;
    }

    if (csv_file_init() == 0) {
        printf("[mmio_monitor] CSV logging enabled\n");
    } else {
        printf("[mmio_monitor] Failed to enable CSV logging\n");
        return -1;
    }

    return 0;
}

static int mmio_cmd_disable_csv(int argc, char *argv[]) {
    if (g_csv_state.fd >= 0) {
        csv_flush();
        close(g_csv_state.fd);
        g_csv_state.fd = -1;
        g_csv_state.is_writing = false;
        printf("[mmio_monitor] CSV logging disabled\n");
    }
    return 0;
}
```

## 性能优化

### 异步写入
- 使用内存缓冲区缓存数据
- 定期批量写入文件
- 避免阻塞主监控循环

### 数据压缩
- ulog格式自动压缩
- CSV格式可以考虑压缩存储

### 存储优化
- 按时间分片存储
- 自动清理旧文件
- 支持远程传输

## 测试验证

### 功能测试
1. 验证ulog消息发布
2. 验证CSV文件生成
3. 验证文件轮转功能
4. 验证数据完整性

### 性能测试
1. 测试高频访问下的性能
2. 测试存储空间使用
3. 测试内存使用情况

### 集成测试
1. 与PX4日志系统集成测试
2. 与现有MMIO监控功能集成测试
3. 长时间运行稳定性测试

## 总结

该实现方案提供了完整的MMIO文件日志功能，包括：
- ulog集成用于高效数据存储
- CSV备份用于人工分析
- 文件管理和轮转
- 性能优化和配置选项

该方案能够满足MMIO监控数据存储和分析的需求，同时保持与PX4现有系统的良好集成。
