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

/****************************************************************************
 * mmio_writer.c
 *
 * 从 mmio_log 环形缓冲 pop 数据并批量写入文件（CSV格式）
 * MMIO写入器模块 - 从环形缓冲区取出数据并批量写入CSV格式文件
 *
 ****************************************************************************/

// 包含MMIO日志头文件
#include "mmio_log.h"
// 包含标准输入输出函数
#include <stdio.h>
// 包含文件控制函数
#include <fcntl.h>
// 包含Unix标准库
#include <unistd.h>
// 包含PX4平台通用配置头文件
#include <px4_platform_common/px4_config.h>
// 包含PX4平台通用任务头文件
#include <px4_platform_common/tasks.h>
// 包含错误号定义
#include <errno.h>
// 包含Unix标准库（重复包含，但保持原样）
#include <unistd.h>
// 包含字符串操作函数
#include <string.h>
// 包含时间相关函数
#include <time.h>
// 包含文件控制函数（重复包含，但保持原样）
#include <fcntl.h>
// 包含文件状态结构体
#include <sys/stat.h>
// 包含目录操作函数
#include <dirent.h>
// 包含MMIO日志头文件（重复包含，但保持原样）
#include "mmio_log.h"

// 日志文件路径前缀
#define LOG_PATH_PREFIX "/fs/microsd/mmio_log/MMIO_"
// 日志文件路径后缀
#define LOG_PATH_SUFFIX ".csv"
// 每次批量写入的最大条目数
#define WRITE_BATCH 16      /* 每次批量写入的最大条目数 */
// 无数据时的休眠时间（微秒）
#define SLEEP_US 5000       /* 无数据时 sleep */

// 写入器任务进程ID
static int writer_task_pid = -1;

// 列出SD卡上的文件（用于调试）
static void list_sdcard_files(void)
{
    // 目录指针
    DIR *dir;
    // 目录条目指针
    struct dirent *entry;

    // 输出调试信息
    printf("[mmio_writer] listing SD card files:\n");
    // 打开SD卡根目录
    dir = opendir("/fs/microsd/mmio_log");
    // 检查目录打开是否成功
    if (dir == NULL) {
        // 输出错误信息
        printf("[mmio_writer] failed to open /fs/microsd/mmio_log, errno=%d\n", errno);
        // 直接返回
        return;
    }

    // 遍历目录中的所有文件
    while ((entry = readdir(dir)) != NULL) {
        // 检查文件名是否包含"mmio_log"
        if (strstr(entry->d_name, "mmio_log") != NULL) {
            // 输出找到的文件名
            printf("[mmio_writer] found: %s\n", entry->d_name);
        }
    }
    // 关闭目录
    closedir(dir);
}

// 生成日志文件名（基于当前时间）
static void generate_log_filename(char *filename, size_t maxlen)
{
    // 时间结构体
    struct timespec ts;
    // 本地时间结构体
    struct tm tm_time;

    /* 获取当前时间 */
    // 获取实时时钟时间
    if (clock_gettime(CLOCK_REALTIME, &ts) < 0) {
        // 输出错误信息
        printf("[mmio_writer] clock_gettime failed, errno=%d\n", errno);
        /* 使用默认文件名 */
        // 生成默认文件名
        snprintf(filename, maxlen, "%sdefault%s", LOG_PATH_PREFIX, LOG_PATH_SUFFIX);
        // 直接返回
        return;
    }

    /* 使用本地时间（北京时间 UTC+8） */
    // 将时间戳转换为本地时间
    if (localtime_r(&ts.tv_sec, &tm_time) == NULL) {
        // 输出错误信息
        printf("[mmio_writer] localtime_r failed, errno=%d\n", errno);
        /* 使用默认文件名 */
        // 生成默认文件名
        snprintf(filename, maxlen, "%sdefault%s", LOG_PATH_PREFIX, LOG_PATH_SUFFIX);
        // 直接返回
        return;
    }

    /* 格式：MMIO_YYMMDDHHMM.CSV */
    /* 由于FAT32的8.3文件名限制，使用短格式：MMIO_YYMMDDHHMM.CSV */
    // 生成基于时间的文件名
    int ret = snprintf(filename, maxlen, "%s%02d%02d%02d%02d%02d%s",
                       "/fs/microsd/mmio_log/MMIO_",
                       tm_time.tm_year % 100,  /* 年份后两位 */
                       tm_time.tm_mon + 1,     /* 月份 */
                       tm_time.tm_mday,        /* 日期 */
                       tm_time.tm_hour,        /* 小时 */
                       tm_time.tm_min,         /* 分钟 */
                       ".CSV");

    // 输出生成的文件名信息
    printf("[mmio_writer] generated filename: %s (ret=%d, maxlen=%d)\n", filename, ret, (int)maxlen);
    // 输出详细时间信息
    printf("[mmio_writer] time: %04d-%02d-%02d %02d:%02d:%02d\n",
           tm_time.tm_year + 1900, tm_time.tm_mon + 1, tm_time.tm_mday,
           tm_time.tm_hour, tm_time.tm_min, tm_time.tm_sec);
}

// 将MMIO日志条目格式化为CSV格式
static void format_entry_csv(const mmio_log_entry_t *e, char *buf, size_t bufsz)
{
    /* CSV: timestamp,seq,task_id,pc,type,addr,size,val_before,val_after\n */
    // 根据操作类型设置字符串：W表示写入，R表示读取
    const char *tstr = (e->type == MMIO_WRITE) ? "W" : "R";
    // 格式化CSV行：时间戳,序列号,任务ID,程序计数器,类型,地址,大小,操作前值,操作后值
    snprintf(buf, bufsz, "%llu,%lu,%u,0x%08lx,%s,0x%08lx,%u,0x%08lx,0x%08lx\n",
	     (unsigned long long)e->timestamp, (unsigned long)e->seq, e->task_id, (unsigned long)e->pc,
	     tstr, (unsigned long)e->addr, e->size, (unsigned long)e->val_before, (unsigned long)e->val_after);
}

// 写入器主循环函数
static int writer_loop(int argc, char *argv[])
{
    // 文件描述符
    int fd = -1;
    // 日志文件名缓冲区
    char log_filename[64];

    // 输出启动信息
    printf("[mmio_writer] starting writer loop...\n");

    /* 步骤1：根据命名格式生成文件名 */
    // 生成基于当前时间的日志文件名
    generate_log_filename(log_filename, sizeof(log_filename));
    // 输出生成的文件名
    printf("[mmio_writer] generated filename: %s\n", log_filename);

    /* 步骤2：根据生成的文件名创建.csv文件 */
    // 输出文件创建信息
    printf("[mmio_writer] creating file: %s\n", log_filename);
    // 创建文件：只写模式，如果不存在则创建，如果存在则截断
    fd = open(log_filename, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    // 检查文件创建是否成功
    if (fd < 0) {
        // 输出错误信息并切换到内存模式
        printf("[mmio_writer] file creation failed (errno=%d), using memory logging\n", errno);
        fd = -1; /* 标记为内存模式 */
    } else {
        // 输出成功信息
        printf("[mmio_writer] file created successfully, fd=%d\n", fd);

        /* 步骤3：验证文件是否真正创建 */
        // 文件状态结构体
        struct stat st;
        // 获取文件状态
        if (stat(log_filename, &st) < 0) {
            // 输出验证失败信息
            printf("[mmio_writer] file verification failed, errno=%d\n", errno);
            // 关闭文件
            close(fd);
            // 标记为内存模式
            fd = -1;
        } else {
            // 输出验证成功信息
            printf("[mmio_writer] file verified, size=%d bytes\n", (int)st.st_size);

            /* 步骤4：打开文件写入数据（写入CSV头部） */
            // CSV文件头部
            const char *header = "timestamp,seq,task_id,pc,type,addr,size,val_before,val_after\n";
            // 写入头部
            ssize_t written = write(fd, header, strlen(header));
            // 检查写入是否成功
            if (written < 0) {
                // 输出写入失败信息
                printf("[mmio_writer] header write failed, errno=%d\n", errno);
                // 关闭文件
                close(fd);
                // 标记为内存模式
                fd = -1;
            } else {
                // 输出写入成功信息
                printf("[mmio_writer] header written successfully, %d bytes\n", (int)written);
                // 强制同步到磁盘
                fsync(fd); /* 强制同步到磁盘 */

                /* 步骤5：再次验证文件信息，确认SD卡上的实际状态 */
                // 文件状态结构体
                struct stat st2;
                // 再次获取文件状态
                if (stat(log_filename, &st2) == 0) {
                    // 输出最终验证信息
                    printf("[mmio_writer] final file verification: %s, size=%d bytes\n",
                           log_filename, (int)st2.st_size);
                } else {
                    // 输出最终验证失败信息
                    printf("[mmio_writer] final verification failed, errno=%d\n", errno);
                }

                // 输出文件准备就绪信息
                printf("[mmio_writer] file ready for data logging\n");

                /* 步骤6：列出SD卡上的实际文件，确认文件名 */
                // 列出SD卡文件用于调试
                list_sdcard_files();
            }
        }
    }

    // 批量处理缓冲区
    mmio_log_entry_t batch[WRITE_BATCH];
    // 行缓冲区
    char linebuf[256];
    // 日志计数
    int log_count = 0;

    // 循环计数器
    int loop_count = 0;
    // 主循环：持续处理日志条目
    while (1) {
	 // 增加循环计数
	 loop_count++;

	 /* 防止无限循环，每1000次循环输出一次状态 */
	 // 每1000次循环输出一次状态信息
	 if (loop_count % 1000 == 0) {
	     printf("[mmio_writer] loop %d, log_count %d\n", loop_count, log_count);
	 }

	 // 批量处理的条目数
	 int n = 0;
	 /* pop up to WRITE_BATCH entries */
	 // 从环形缓冲区取出最多WRITE_BATCH个条目
	 for (int i = 0; i < WRITE_BATCH; i++) {
	     // 尝试取出一个条目
	     if (mmio_log_pop(&batch[i]) == 0) {
		 // 成功取出，增加计数
		 n++;
	     } else {
		 // 失败（缓冲区为空），退出循环
		 break;
	     }
	 }

	 // 如果有数据需要处理
	 if (n > 0) {
	     /* write them sequentially */
	     // 顺序写入所有取出的条目
	     for (int i = 0; i < n; i++) {
		 // 将条目格式化为CSV格式
		 format_entry_csv(&batch[i], linebuf, sizeof(linebuf));

		 // 检查是否在文件模式
		 if (fd >= 0) {
		     /* 文件模式：写入文件 */
		     // 计算行长度
		     size_t L = strlen(linebuf);
		     // 写入文件
		     ssize_t w = write(fd, linebuf, L);
		     // 检查写入是否成功
		     if (w < 0) {
		         // 写入失败，输出错误信息并切换到内存模式
		         printf("[mmio_writer] write failed, errno=%d, switching to memory mode\n", errno);
		         // 关闭文件
		         close(fd);
		         // 标记为内存模式
		         fd = -1; /* 切换到内存模式 */
		     } else if (w != (ssize_t)L) {
		         // 部分写入，输出警告信息
		         printf("[mmio_writer] partial write: %d/%d bytes\n", (int)w, (int)L);
		     }
		 } else {
		     /* 内存模式：输出到控制台 */
		     // 输出到控制台
		     printf("[mmio_log] %s", linebuf);
		 }
	     }

	     // 如果在文件模式，强制同步到磁盘
	     if (fd >= 0) {
		 // 强制同步文件缓冲区到磁盘
		 if (fsync(fd) < 0) {
		     // 同步失败，输出错误信息
		     printf("[mmio_writer] fsync failed, errno=%d\n", errno);
		 }
	     }

	     // 增加日志计数
	     log_count += n;
	     // 每100条日志输出一次统计信息
	    //  if (log_count % 100 == 0) {
		//  printf("[mmio_writer] logged %d entries\n", log_count);
	    //  }

	     /* yield to allow other tasks */
	     // 让出CPU时间给其他任务
	     usleep(1000);
	 } else {
	     /* no data, sleep a bit */
	     // 没有数据，休眠一段时间
	     usleep(SLEEP_US);
	 }
    }

    // 如果在文件模式，关闭文件
    if (fd >= 0) {
        close(fd);
    }
    // 返回0表示成功
    return 0;
}

// 启动MMIO写入器任务
int mmio_writer_start(void)
{
    // 检查任务是否已经启动
    if (writer_task_pid > 0) return 0; /* already started */

    /* spawn writer task using PX4 standard method */
    // 使用PX4标准方法创建写入器任务
    writer_task_pid = px4_task_spawn_cmd("mmio_writer",        // 任务名称
                                         SCHED_DEFAULT,        // 调度策略：默认
                                         SCHED_PRIORITY_DEFAULT, // 优先级：默认
                                         4096,                // 栈大小：4096字节（从2048增加到4096）
                                         writer_loop,          // 任务入口函数
                                         (char * const *)NULL); // 参数：无
    // 检查任务创建是否成功
    if (writer_task_pid < 0) {
	 // 任务创建失败，输出错误信息
	 printf("[mmio_writer] task_create failed\n");
	 // 返回-1表示失败
	 return -1;
    }
    // 返回0表示成功
    return 0;
}
