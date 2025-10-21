// MMIO监控主程序
// 监控MMIO访问模式，检测异常访问行为（如高频写入攻击）

#include "mmio_monitor.h"                    // 包含MMIO监控模块头文件
#include <px4_platform_common/px4_config.h> // PX4平台配置头文件
#include <px4_platform_common/module.h>     // PX4模块框架头文件
#include <stdio.h>                          // 标准输入输出库
#include <unistd.h>                         // Unix标准库，用于usleep函数
#include <fcntl.h>                          // 文件控制库
#include <string.h>                         // 字符串操作库
#include <sys/stat.h>                       // 文件状态库
#include <time.h>                           // 时间库
#include <errno.h>                          // 错误号库

#define ALERT_THRESHOLD 600   // 报警阈值：每秒同地址写入超过此数量时报警
#define WINDOW_MS       1000  // 时间窗口：1000毫秒（1秒）

// 文件日志配置
#define MMIO_FILE_LOG_ENABLE 1
#define MMIO_FILE_PATH "/fs/microsd/mmio_logs/"
#define MMIO_MAX_FILE_SIZE_MB 10
#define MMIO_FLUSH_INTERVAL_MS 5000

// 忽略地址名单 - 这些地址的访问不会触发报警
static const uint32_t ignore_addresses[] = {
    0x40013c14,  // EXTI_PR - 外部中断挂起寄存器（正常高频访问）
    0x50003000,  // AHB2区域未知外设（可能是STM32F427特有）
    0x40026408,  // DMA2控制器寄存器（DMA传输控制）
    0x40020818,  // GPIOC端口寄存器（GPIO操作）
    0x4001300c,  // SPI1数据/状态寄存器（传感器通信）
    0x40026428,  // DMA2中断状态寄存器（DMA状态检查）
    0x400264b8,  // DMA2通道配置寄存器（DMA通道控制）
    0x40026440,  // DMA2通道数据寄存器（DMA数据传输）
    // 可以在这里添加更多需要忽略的地址
};
#define IGNORE_ADDR_COUNT (sizeof(ignore_addresses) / sizeof(ignore_addresses[0]))

// 全局变量：MMIO监控就绪标志
bool g_mmio_monitor_ready = false;

// 文件状态结构
typedef struct {
    int fd;                        // 文件描述符
    uint32_t current_size;         // 当前文件大小
    bool is_writing;              // 是否正在写入
    char current_filename[256];   // 当前文件名
} mmio_file_state_t;

// 地址统计结构体
// 用于跟踪特定地址的访问频率
typedef struct {
    uint32_t addr;      // MMIO地址
    uint32_t count;     // 在时间窗口内的访问次数
    uint64_t last_ts;   // 最后一次访问的时间戳
} addr_stat_t;

// 地址统计数组，最多跟踪128个不同地址
static addr_stat_t stats[128];
// 当前统计的地址数量
static int stat_count = 0;

// 文件状态全局变量
static mmio_file_state_t g_file_state = {0};

// 获取当前时间戳（微秒）
static uint64_t get_current_timestamp(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000ULL + ts.tv_nsec / 1000ULL;
}

// 初始化文件日志
static int mmio_file_init(void)
{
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
        printf("[mmio_monitor] Failed to create log file: %s (errno=%d)\n", filename, errno);
        return -1;
    }

    // 写入CSV头部
    const char *header = "timestamp,address,value,size,type\n";
    int written = write(g_file_state.fd, header, strlen(header));
    if (written < 0) {
        printf("[mmio_monitor] Failed to write header (errno=%d)\n", errno);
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
static int mmio_file_write_entry(const mmio_log_entry_t *entry)
{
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
static int mmio_file_flush(void)
{
    if (g_file_state.fd >= 0) {
        fsync(g_file_state.fd);
    }
    return 0;
}

// 检查文件大小并轮转
static int mmio_check_file_size(void)
{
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

// 检查地址是否在忽略名单中
// 参数：addr - 要检查的MMIO地址
// 返回值：true表示应该忽略，false表示需要监控
static bool is_ignored_address(uint32_t addr)
{
    for (size_t i = 0; i < IGNORE_ADDR_COUNT; i++) {
        if (ignore_addresses[i] == addr) {
            return true;  // 地址在忽略名单中
        }
    }
    return false;  // 地址不在忽略名单中，需要监控
}

// 更新地址统计信息
// 参数：addr - MMIO地址，ts - 当前时间戳
static void update_stat(uint32_t addr, uint64_t ts)
{
    // 检查地址是否在忽略名单中
    if (is_ignored_address(addr)) {
        return;  // 忽略此地址，不进行统计和报警
    }

    // 遍历现有统计记录，查找匹配的地址
    for (int i = 0; i < stat_count; i++) {
        if (stats[i].addr == addr) {  // 找到匹配的地址
            // 检查是否超过时间窗口，如果是则重置计数器
            if (ts - stats[i].last_ts > WINDOW_MS * 1000ULL) {
                stats[i].count = 0;      // 重置访问计数
                stats[i].last_ts = ts;   // 更新最后访问时间
            }
            stats[i].count++;  // 增加访问计数
            // 检查是否超过报警阈值
            if (stats[i].count > ALERT_THRESHOLD) {
                printf("[ALERT] MMIO flood at 0x%08lx count=%lu\n",
                       (unsigned long)addr, (unsigned long)stats[i].count);
            }
            return;  // 找到匹配地址，直接返回
        }
    }
    // 未找到匹配地址，添加新的统计记录
    if (stat_count < 128) {  // 检查是否还有空间
        stats[stat_count++] = (addr_stat_t){.addr = addr, .count = 1, .last_ts = ts};
    }
}

// 处理MMIO日志条目
// 参数：e - 指向MMIO日志条目的指针
void process_entry(const mmio_log_entry_t *e)
{
    // 只处理写入操作，因为读取操作通常不会造成安全问题
    if (e->type == MMIO_WRITE) {
        update_stat(e->addr, e->ts_us);  // 更新地址统计信息

        // 写入文件日志
        if (MMIO_FILE_LOG_ENABLE && g_file_state.is_writing) {
            mmio_file_write_entry(e);
        }
    }
}

// MMIO监控主函数
// 参数：argc - 命令行参数个数，argv - 命令行参数数组
// 返回值：程序退出状态码
__EXPORT int mmio_monitor_main(int argc, char *argv[])
{
    printf("[mmio_monitor] started.\n");  // 输出监控程序启动信息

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

    mmio_ring_init();                     // 初始化MMIO环形缓冲区
    g_mmio_monitor_ready = true;
    mmio_log_entry_t e;  // MMIO日志条目变量
    uint64_t last_flush_time = 0;        // 上次刷新时间

    // 主循环：持续监控MMIO访问
    while (1) {
        // 尝试从环形缓冲区弹出日志条目
        if (mmio_ring_pop(&e) == 0) {
            process_entry(&e);  // 处理日志条目
        } else {
            usleep(5000);       // 缓冲区为空时休眠5毫秒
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
    return 0;  // 程序不会到达这里，但为了完整性返回0
}
