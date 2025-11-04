/****************************************************************************
 *
 *   Copyright (c) 2024 PX4 Development Team. All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 *
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in
 *    the documentation and/or other materials provided with the
 *    distribution.
 * 3. Neither the name PX4 nor the names of its contributors may be
 *    used to endorse or promote products derived from this software
 *    without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
 * "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
 * LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS
 * FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE
 * COPYRIGHT OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING,
 * BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS
 * OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED
 * AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN
 * ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 *
 ****************************************************************************/

/**
 * @file mmio_monitor.c
 *
 * MMIO access monitor module for PX4 – ulog version
 *  1. 拦截所有 MMIO 访问
 *  2. 每 10 ms 批量搬数据 → uORB → ulog
 *  3. 不再启动 CSV writer，彻底干掉 write() 风暴
 */

#include <px4_platform_common/px4_config.h>
#include <px4_platform_common/log.h>
#include <px4_platform_common/module.h>
#include <px4_platform_common/time.h>
#include <unistd.h>
#include <string.h>
#include <fcntl.h>
#include <time.h>
#include <stdio.h>
#include <stdlib.h>  // 用于malloc/free
#include <sys/stat.h>
#include <errno.h>
#include <signal.h>

#include "mmio_wrap.h"
#include "mmio_log.h"
#include "mmio_anomaly_risk.h"


 __EXPORT int mmio_monitor_main(int argc, char *argv[]);

// 异常检测状态
static mmio_anomaly_risk_state_t _anom_risk_state;


// csv文件描述符和stdio流
static int _ulog_fd = -1;
static FILE *_ulog_fp = NULL;  // stdio文件流，用于高效缓冲写入
static char _ulog_filename[64];
static uint32_t _total_written = 0;  // 总写入字节数
static uint32_t _entry_count = 0;    // 总条目数
static volatile bool _should_exit = false;  // 退出标志
static uint32_t _write_count = 0;    // 写入次数计数器
static uint32_t _max_runtime_seconds = 0;  // 最大运行时间（秒），0表示无限制
static uint64_t _start_time_us = 0;  // 开始时间（微秒）

// 初始化ulog文件
static int init_csv_file(void)
{
    // 获取真实的当前时间戳
    struct timespec ts;
    if (clock_gettime(CLOCK_REALTIME, &ts) != 0) {
        PX4_ERR("Failed to get current time");
        return -1;
    }

    // 转换为北京时间（UTC+8）
    time_t beijing_time = ts.tv_sec + 8 * 3600;  // 加8小时
    struct tm *tm = gmtime(&beijing_time);
    if (tm == NULL) {
        PX4_ERR("Failed to convert time");
        return -1;
    }

    // 先检查SD卡是否挂载
    struct stat st;
    if (stat("/fs/microsd", &st) != 0) {
        PX4_ERR("SD card not mounted at /fs/microsd");
        PX4_INFO("Trying alternative path: /fs/microsd/");
        // 尝试使用根目录
        snprintf(_ulog_filename, sizeof(_ulog_filename),
                 "/fs/microsd/mmio_%02d%02d%02d%02d%02d.csv",
                 tm->tm_year % 100, tm->tm_mon + 1, tm->tm_mday,
                 tm->tm_hour, tm->tm_min);
    } else {
        // 生成文件名：mmio_YYMMDDHHMM.csv
        snprintf(_ulog_filename, sizeof(_ulog_filename),
                 "/fs/microsd/mmio_log/mmio_%02d%02d%02d%02d%02d.csv",
                 tm->tm_year % 100, tm->tm_mon + 1, tm->tm_mday,
                 tm->tm_hour, tm->tm_min);
    }

    // 确保log目录存在（只有在使用子目录时才创建）
    if (strstr(_ulog_filename, "/mmio_log/") != NULL) {
        if (stat("/fs/microsd/mmio_log", &st) != 0) {
            PX4_WARN("Creating /fs/microsd/mmio_log directory");
            if (mkdir("/fs/microsd/mmio_log", 0755) != 0) {
                PX4_ERR("Failed to create log directory: /fs/microsd/mmio_log (errno: %d)", errno);
                return -1;
            }
            PX4_INFO("Successfully created log directory: /fs/microsd/mmio_log");
        } else {
            PX4_INFO("Log directory already exists: /fs/microsd/mmio_log");
        }
    }

    _ulog_fd = open(_ulog_filename, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (_ulog_fd < 0) {
        PX4_ERR("Failed to create ulog file: %s (errno: %d)", _ulog_filename, errno);
        return -1;
    }

    // 创建stdio文件流，使用大缓冲区提高效率
    _ulog_fp = fdopen(_ulog_fd, "w");
    if (_ulog_fp == NULL) {
        PX4_ERR("Failed to create stdio stream (errno: %d)", errno);
        close(_ulog_fd);
        _ulog_fd = -1;
        return -1;
    }

    // 设置大缓冲区（16KB），减少系统调用
    char *buffer = malloc(16384);
    if (buffer != NULL) {
        setvbuf(_ulog_fp, buffer, _IOFBF, 16384);
        PX4_INFO("Set 16KB stdio buffer for efficient writing");
    } else {
        PX4_WARN("Failed to allocate stdio buffer, using default");
    }

    // 写入CSV文件头（使用stdio）
    const char *csv_header = "# MMIO Monitor Log File\n# Format: CSV with MMIO access records\n# Generated by PX4 MMIO Monitor\n";
    if (fprintf(_ulog_fp, "%s", csv_header) < 0) {
        PX4_ERR("Failed to write CSV header (errno: %d)", errno);
        fclose(_ulog_fp);
        _ulog_fp = NULL;
        close(_ulog_fd);
        _ulog_fd = -1;
        return -1;
    }

    // 写入CSV列标题
    const char *csv_columns = "seq,timestamp,process_id,bus_type,addr,access_type,pc,size,val_before,val_after,frequency_hz\n";
    if (fprintf(_ulog_fp, "%s", csv_columns) < 0) {
        PX4_ERR("Failed to write CSV columns (errno: %d)", errno);
        fclose(_ulog_fp);
        _ulog_fp = NULL;
        close(_ulog_fd);
        _ulog_fd = -1;
        return -1;
    }

    // 强制刷新缓冲区，确保文件头写入磁盘
    if (fflush(_ulog_fp) != 0) {
        PX4_ERR("Failed to flush file header (errno: %d)", errno);
        fclose(_ulog_fp);
        _ulog_fp = NULL;
        close(_ulog_fd);
        _ulog_fd = -1;
        return -1;
    }

    PX4_INFO("Created ulog file: %s successfully", _ulog_filename);
    return 0;
}

// 检查运行时间限制
static bool check_runtime_limit(uint32_t loop_count)
{
    if (_max_runtime_seconds == 0) return false;  // 无时间限制

    // 使用精确的系统时间计算
    uint64_t current_time_us = hrt_absolute_time();
    uint64_t elapsed_us = current_time_us - _start_time_us;
    uint64_t elapsed_seconds = elapsed_us / 1000000;  // 转换为秒

    if (elapsed_seconds >= _max_runtime_seconds) {
        PX4_INFO("Runtime limit reached (%lu seconds), preparing to exit...",
                 (unsigned long)_max_runtime_seconds);
        return true;
    }

    // 每10秒输出一次剩余时间（50ms * 200 = 10秒）
    if (loop_count % 200 == 0 && elapsed_seconds > 0) {
        uint64_t remaining = _max_runtime_seconds - elapsed_seconds;
        PX4_INFO("Runtime: %lu/%lu seconds (remaining: %lu seconds)",
                 (unsigned long)elapsed_seconds, (unsigned long)_max_runtime_seconds, (unsigned long)remaining);
    }

    return false;
}

// 检查退出标志文件
static bool check_exit_flag(void)
{
    struct stat st;
    if (stat("/fs/microsd/mmio_log/STOP", &st) == 0) {
        PX4_INFO("Exit flag file detected, preparing to exit...");
        return true;
    }
    return false;
}

// 信号处理函数
static void signal_handler(int sig)
{
    PX4_INFO("Received signal %d, preparing to exit gracefully...", sig);
    _should_exit = true;
}

// 设置信号处理
static void setup_signal_handlers(void)
{
    signal(SIGINT, signal_handler);   // Ctrl+C
    signal(SIGTERM, signal_handler);  // 终止信号
    signal(SIGQUIT, signal_handler);  // Ctrl+反斜杠
}

// 关闭ulog文件
static void close_csv_file(void)
{
    if (_ulog_fp != NULL) {
        // 写入CSV文件尾标记
        const char *footer = "# End of MMIO log file\n";
        if (fprintf(_ulog_fp, "%s", footer) < 0) {
            PX4_ERR("Failed to write CSV footer (errno: %d)", errno);
        }

        // 最后刷新一次缓冲区并关闭文件
        if (fflush(_ulog_fp) != 0) {
            PX4_ERR("Failed to final flush (errno: %d)", errno);
        }

        fclose(_ulog_fp);
        _ulog_fp = NULL;

        // 关闭文件描述符
        if (_ulog_fd >= 0) {
            close(_ulog_fd);
            _ulog_fd = -1;
        }

        PX4_INFO("Closed ulog file: %s", _ulog_filename);
    }
}

// 写入CSV数据（批量写入优化）
static void write_ulog_data(const mmio_log_entry_t *entries, int count)
{
    if (_ulog_fp == NULL || count <= 0) return;

    // 使用stdio的fprintf进行高效格式化写入
    for (int i = 0; i < count; i++) {
        if (fprintf(_ulog_fp, "%lu,%llu,%d,%d,0x%08lX,%d,0x%08lX,%d,0x%08lX,0x%08lX,%.2f\n",
                    (unsigned long)entries[i].seq,
                    (unsigned long long)entries[i].timestamp,
                    entries[i].task_id,
                    entries[i].bus_type,
                    (unsigned long)entries[i].addr,
                    entries[i].type,
                    (unsigned long)entries[i].pc,
                    entries[i].size,
                    (unsigned long)entries[i].val_before,
                    (unsigned long)entries[i].val_after,
                    (double)entries[i].frequency_hz) < 0) {
            PX4_ERR("Failed to write CSV data (errno: %d)", errno);
            return;
        }
    }

    _total_written += count;
    _entry_count += count;
    _write_count++;

    // 每100次写入刷新一次缓冲区（减少fsync调用）
    static uint32_t flush_counter = 0;
    flush_counter++;
    if (flush_counter % 100 == 0) {
        if (fflush(_ulog_fp) != 0) {
            PX4_ERR("Failed to flush buffer (errno: %d)", errno);
        }
    }

    // 每1000次写入输出一次统计信息
    if (_write_count % 1000 == 0) {
        PX4_INFO("Write #%lu: %d entries | Total: %lu entries, %lu bytes",
                 (unsigned long)_write_count, count,
                 (unsigned long)_entry_count, (unsigned long)_total_written);
    }
}

/* 50 ms 周期批量搬数据，降低CPU负载 */
 static void mmio_publish_loop(void)
 {
     px4_usleep(50000);               // 50ms = 50000us，20 Hz，降低CPU负载
     if (mmio_log_should_swap())
         mmio_log_swap_buffers();

     // 使用静态变量避免栈帧过大
     static mmio_log_entry_t ents[MMIO_RING_SIZE];
     int n = mmio_log_get_background_data(ents, MMIO_RING_SIZE);
     if (n == 0) return;

     // 直接写入ulog文件
     write_ulog_data(ents, n);

    // 实时异常检测
    for(int i=0;i<n;i++){
        mmio_feature_risk_t feat;
        mmio_anomaly_risk_extract_feature(&_anom_risk_state, &ents[i], &feat);

        // 判断是否高风险
        reg_risk_t risk = REG_LOW_RISK;
        for(int j=0;j<NUM_HIGH_RISK;j++){
            if(feat.addr==high_risk_regs[j]){
                risk=REG_HIGH_RISK;
                break;
            }
        }

        mmio_reg_state_risk_t *reg = mmio_anomaly_risk_get_reg(&_anom_risk_state, feat.addr, risk);
        if(!reg) continue;

        float d = mmio_anomaly_risk_mahalanobis(reg, &feat);
        float threshold = (risk==REG_HIGH_RISK)?MMIO_HIGH_RISK_THRESHOLD:MMIO_LOW_RISK_THRESHOLD;
        if(d>threshold){
            PX4_WARN("MMIO anomaly! addr=0x%08lX risk=%d dist=%.2f", (unsigned long)feat.addr, risk, (double)d);
        }

        mmio_anomaly_risk_update(reg,&feat);
    }

     mmio_log_clear_background_buffer();
 }

 int mmio_monitor_main(int argc, char *argv[])
 {
     PX4_INFO("MMIO Monitor (ulog version) starting...");

 #ifdef CONFIG_MMIO_MONITOR_ENABLED
     PX4_INFO("Global MMIO monitoring ENABLED → ulog");
 #else
     PX4_WARN("MMIO monitoring DISABLED (CONFIG_MMIO_MONITOR_ENABLED not set)");
     return -1;
 #endif

     /* ---------- 命令行解析 ---------- */
     if (argc > 1) {
         if (!strcmp(argv[1], "test")) {
             PX4_INFO("test mode: monitoring enabled, logger will record MMIO");
             mmio_monitor_init();
             return 0;
         }
         if (!strcmp(argv[1], "attack")) {
             PX4_INFO("attack sim: high-rate MMIO will be logged to ulog");
             mmio_monitor_init();
             /* 这里可插入攻击模拟代码，或留空 */
             while (1) px4_sleep(1);
             return 0;
         }
        else if (!strcmp(argv[1], "help")) {
            PX4_INFO("usage: mmio_monitor [test|attack|help|stop|time]");
            PX4_INFO("  test  - 测试模式，监控启用但不持续运行");
            PX4_INFO("  attack- 攻击模拟模式，高频率MMIO记录");
            PX4_INFO("  help  - 显示此帮助信息");
            PX4_INFO("  stop  - 停止正在运行的mmio_monitor");
            PX4_INFO("  time  - 运行指定时间后自动退出");
            PX4_INFO("");
            PX4_INFO("时间限制示例:");
            PX4_INFO("  mmio_monitor time 60   - 运行60秒后自动退出");
            PX4_INFO("  mmio_monitor time 300  - 运行5分钟后自动退出");
            PX4_INFO("");
            PX4_INFO("退出方法:");
            PX4_INFO("  1. Ctrl+C (如果信号处理正常)");
            PX4_INFO("  2. 创建文件: touch /fs/microsd/mmio_log/STOP");
            PX4_INFO("  3. 时间限制自动退出");
            PX4_INFO("  4. 重启系统");
            return 0;
        }
        else if (!strcmp(argv[1], "time")) {
            if (argc < 3) {
                PX4_ERR("Usage: mmio_monitor time <seconds>");
                PX4_INFO("Example: mmio_monitor time 60  (run for 60 seconds)");
                return -1;
            }
            _max_runtime_seconds = atoi(argv[2]);
            if (_max_runtime_seconds == 0) {
                PX4_ERR("Invalid time value: %s", argv[2]);
                return -1;
            }
            PX4_INFO("Time limit mode: will run for %lu seconds", (unsigned long)_max_runtime_seconds);
            // 注意：这里不return，继续执行到主循环
        }
        else {
            PX4_ERR("unknown arg: %s", argv[1]);
            return -1;
        }
     }

    /* ---------- 正常监控模式 ---------- */
     if (_max_runtime_seconds > 0) {
         PX4_INFO("Starting MMIO monitoring → ulog (50 ms period, %lu seconds limit)",
                  (unsigned long)_max_runtime_seconds);
     } else {
         PX4_INFO("Starting MMIO monitoring → ulog (50 ms period, no time limit)");
     }
    PX4_INFO("Exit methods: Ctrl+C, create /fs/microsd/mmio_log/STOP, or time limit");
    px4_sleep(5);               // 给系统稳定时间

    // 设置信号处理
    setup_signal_handlers();

    if (mmio_monitor_init() != 0) {
         PX4_ERR("MMIO monitor init failed");
         return -1;
     }

     // 初始化异常检测状态
     mmio_anomaly_risk_init(&_anom_risk_state);
     PX4_INFO("MMIO anomaly detection initialized");

     // 初始化.csv文件
     if (init_csv_file() != 0) {
         PX4_ERR("Failed to initialize .csv file");
         return -1;
     }

     /* 主循环：每 10 ms 批量搬数据 */
     uint32_t loop_count = 0;

     // 记录开始时间
     _start_time_us = hrt_absolute_time();
     PX4_INFO("Starting main loop at time: %llu us", (unsigned long long)_start_time_us);

     while (!_should_exit) {
         mmio_publish_loop();
         loop_count++;

        // 每20次循环检查一次退出条件（50ms * 20 = 1秒）
        if (loop_count % 20 == 0) {
             // 检查退出标志文件
             if (check_exit_flag()) {
                 _should_exit = true;
                 break;
             }
             // 检查运行时间限制
             if (check_runtime_limit(loop_count)) {
                 _should_exit = true;
                 break;
             }
         }

         // 每200次循环（约10秒）强制刷新一次
         if (loop_count % 200 == 0) {
             if (_ulog_fd >= 0) {
                 fsync(_ulog_fd);
                 // 每10次同步才输出一次信息
                 if ((loop_count / 200) % 10 == 0) {
                     PX4_INFO("Periodic sync #%lu: %lu entries, %lu bytes",
                              (unsigned long)(loop_count / 200), (unsigned long)_entry_count, (unsigned long)_total_written);
                 }
             }
         }
     }

     PX4_INFO("Exiting gracefully...");
     // 程序退出时关闭文件
     close_csv_file();

     return 0;
 }
