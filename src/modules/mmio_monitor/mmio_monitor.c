// mmio_monitor.c - CSV文件日志版本
// 将MMIO详细信息保存为CSV文件，避免NSH输出消耗CPU

#include "mmio_monitor.h"
#include <px4_platform_common/px4_config.h>
#include <px4_platform_common/module.h>
#include <stdio.h>
#include <unistd.h>
#include <fcntl.h>
#include <string.h>

// 配置参数
#define CSV_FILE_PATH "/fs/microsd/mmio_log.csv"  // CSV文件路径
#define MAX_FILE_SIZE (1024 * 1024)               // 最大文件大小：1MB
#define FLUSH_INTERVAL 100                        // 每100条记录刷新一次

// 全局变量
bool g_mmio_monitor_ready = false;
uint16_t g_monitor_task_id = 0;
static int csv_fd = -1;                           // CSV文件描述符
static uint32_t record_count = 0;                 // 记录计数
static uint32_t file_size = 0;                    // 当前文件大小

// 时间戳转换函数
static void format_timestamp(uint64_t ts_us, char* buffer, size_t buffer_size)
{
    // 将微秒时间戳转换为可读格式
    uint64_t seconds = ts_us / 1000000ULL;
    uint64_t microseconds = ts_us % 1000000ULL;

    // 格式：秒.微秒 (例如: 1234567890.123456)
    snprintf(buffer, buffer_size, "%llu.%06llu",
             (unsigned long long)seconds, (unsigned long long)microseconds);
}

// CSV文件操作函数
static int csv_file_init(void)
{
    // 打开CSV文件
    csv_fd = open(CSV_FILE_PATH, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (csv_fd < 0) {
        PX4_ERR("[mmio_monitor] Failed to open CSV file: %s", CSV_FILE_PATH);
        return -1;
    }

    // 写入CSV头部
    const char* header = "timestamp_sec_usec,task_id,pc,type,addr,size,val_before,val_after,seq\n";
    int ret = write(csv_fd, header, strlen(header));
    if (ret < 0) {
        PX4_ERR("[mmio_monitor] Failed to write CSV header");
        close(csv_fd);
        csv_fd = -1;
        return -1;
    }

    file_size = ret;
    record_count = 0;
    PX4_INFO("[mmio_monitor] CSV file initialized: %s", CSV_FILE_PATH);
    return 0;
}

static void csv_file_write_entry(const mmio_log_entry_t *e)
{
    if (csv_fd < 0) return;

    // 格式化时间戳
    char timestamp_str[32];
    format_timestamp(e->ts_us, timestamp_str, sizeof(timestamp_str));

    // 简单的CSV格式写入，使用格式化的时间戳
    char buffer[256];
    int len = snprintf(buffer, sizeof(buffer),
                      "%s,%u,%u,%u,0x%08x,%u,0x%08x,0x%08x,%u\n",
                      timestamp_str, (unsigned)e->task_id, (unsigned)e->pc, (unsigned)e->type,
                      (unsigned)e->addr, (unsigned)e->size, (unsigned)e->val_before, (unsigned)e->val_after, (unsigned)e->seq);

    if (len > 0 && (size_t)len < sizeof(buffer)) {
        int ret = write(csv_fd, buffer, len);
        if (ret > 0) {
            file_size += ret;
            record_count++;
        }
    }
}

static void csv_file_flush(void)
{
    if (csv_fd >= 0) {
        fsync(csv_fd);  // 强制刷新到磁盘
    }
}

static void csv_file_close(void)
{
    if (csv_fd >= 0) {
        csv_file_flush();
        close(csv_fd);
        csv_fd = -1;
        PX4_INFO("[mmio_monitor] CSV file closed. Records: %u, Size: %u bytes",
                 (unsigned)record_count, (unsigned)file_size);
    }
}

static int csv_check_file_size(void)
{
    if (file_size >= MAX_FILE_SIZE) {
        PX4_INFO("[mmio_monitor] CSV file size limit reached (%u bytes), rotating...", (unsigned)file_size);
        csv_file_close();
        return csv_file_init();  // 重新初始化文件
    }
    return 0;
}

// MMIO监控主函数 - CSV文件日志版本
__EXPORT int mmio_monitor_main(int argc, char *argv[])
{
    PX4_INFO("[mmio_monitor] started (CSV LOGGING MODE).");

    // 设置监控器自身 task id
    g_monitor_task_id = (uint16_t)getpid();
    PX4_INFO("[mmio_monitor] monitor pid=%u", (unsigned)g_monitor_task_id);

    // 初始化CSV文件
    if (csv_file_init() != 0) {
        PX4_ERR("[mmio_monitor] Failed to initialize CSV file, exiting");
        return -1;
    }

    // 初始化 ring buffer
    mmio_ring_init();
    g_mmio_monitor_ready = true;

    // 输出配置信息
    PX4_INFO("[mmio_monitor] Configuration:");
    PX4_INFO("[mmio_monitor]   - Mode: CSV FILE LOGGING");
    PX4_INFO("[mmio_monitor]   - File: %s", CSV_FILE_PATH);
    PX4_INFO("[mmio_monitor]   - Max file size: %u bytes", (unsigned)MAX_FILE_SIZE);
    PX4_INFO("[mmio_monitor]   - Flush interval: %u records", (unsigned)FLUSH_INTERVAL);
    PX4_INFO("[mmio_monitor]   - No NSH output to save CPU");

    PX4_INFO("[mmio_monitor] MMIO monitoring active - starting CSV logging loop");

    mmio_log_entry_t e;
    uint32_t processed_count = 0;

    // CSV日志主循环：将MMIO访问信息写入CSV文件
    while (1) {
        // 尝试从环形缓冲区弹出日志条目
        int pop_ret = mmio_ring_pop(&e);
        if (pop_ret == 0) {
            // 如果该条目来自监控器自身，则忽略
            if ((uint16_t)e.task_id != g_monitor_task_id) {
                csv_file_write_entry(&e);  // 写入CSV文件
                processed_count++;

                // 定期刷新文件
                if (processed_count % FLUSH_INTERVAL == 0) {
                    csv_file_flush();
                }

                // 检查文件大小
                csv_check_file_size();
            }
        } else {
            // 缓冲区为空，长时间休眠
            usleep(500000);     // 休眠500毫秒，减少CPU占用
        }

        // 每10分钟输出一次状态（最小化输出）
        if (processed_count >= 1200) {  // 约10分钟（1200 * 500ms）
            PX4_INFO("[mmio_monitor] CSV status: processed %u entries, file size %u bytes",
                     (unsigned)processed_count, (unsigned)file_size);
            processed_count = 0;  // 重置计数器
        }
    }

    // 清理资源（通常不会到达这里）
    csv_file_close();
    return 0;
}
