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
 *
 ****************************************************************************/

#include "mmio_log.h"
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <px4_platform_common/px4_config.h>
#include <px4_platform_common/tasks.h>
#include <errno.h>
#include <unistd.h>
#include <string.h>
#include <time.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <dirent.h>
#include "mmio_log.h"

#define LOG_PATH_PREFIX "/fs/microsd/mmio_log/MMIO_"
#define LOG_PATH_SUFFIX ".csv"
#define WRITE_BATCH 16      /* 每次批量写入的最大条目数 */
#define SLEEP_US 5000       /* 无数据时 sleep */

static int writer_task_pid = -1;

static void list_sdcard_files(void)
{
    DIR *dir;
    struct dirent *entry;

    printf("[mmio_writer] listing SD card files:\n");
    dir = opendir("/fs/microsd");
    if (dir == NULL) {
        printf("[mmio_writer] failed to open /fs/microsd, errno=%d\n", errno);
        return;
    }

    while ((entry = readdir(dir)) != NULL) {
        if (strstr(entry->d_name, "mmio_log") != NULL) {
            printf("[mmio_writer] found: %s\n", entry->d_name);
        }
    }
    closedir(dir);
}

static void generate_log_filename(char *filename, size_t maxlen)
{
    struct timespec ts;
    struct tm tm_time;

    /* 获取当前时间 */
    if (clock_gettime(CLOCK_REALTIME, &ts) < 0) {
        printf("[mmio_writer] clock_gettime failed, errno=%d\n", errno);
        /* 使用默认文件名 */
        snprintf(filename, maxlen, "%sdefault%s", LOG_PATH_PREFIX, LOG_PATH_SUFFIX);
        return;
    }

    /* 使用本地时间（北京时间 UTC+8） */
    if (localtime_r(&ts.tv_sec, &tm_time) == NULL) {
        printf("[mmio_writer] localtime_r failed, errno=%d\n", errno);
        /* 使用默认文件名 */
        snprintf(filename, maxlen, "%sdefault%s", LOG_PATH_PREFIX, LOG_PATH_SUFFIX);
        return;
    }

    /* 格式：MMIO_YYMMDDHHMM.CSV */
    /* 由于FAT32的8.3文件名限制，使用短格式：MMIO_YYMMDDHHMM.CSV */
    int ret = snprintf(filename, maxlen, "%s%02d%02d%02d%02d%02d%s",
                       "/fs/microsd/mmio_log/MMIO_",
                       tm_time.tm_year % 100,  /* 年份后两位 */
                       tm_time.tm_mon + 1,     /* 月份 */
                       tm_time.tm_mday,        /* 日期 */
                       tm_time.tm_hour,        /* 小时 */
                       tm_time.tm_min,         /* 分钟 */
                       ".CSV");

    printf("[mmio_writer] generated filename: %s (ret=%d, maxlen=%d)\n", filename, ret, (int)maxlen);
    printf("[mmio_writer] time: %04d-%02d-%02d %02d:%02d:%02d\n",
           tm_time.tm_year + 1900, tm_time.tm_mon + 1, tm_time.tm_mday,
           tm_time.tm_hour, tm_time.tm_min, tm_time.tm_sec);
}

static void format_entry_csv(const mmio_log_entry_t *e, char *buf, size_t bufsz)
{
    /* CSV: ts_us,seq,task_id,pc,type,addr,size,val_before,val_after\n */
    const char *tstr = (e->type == MMIO_WRITE) ? "W" : "R";
    snprintf(buf, bufsz, "%llu,%lu,%u,0x%08lx,%s,0x%08lx,%u,0x%08lx,0x%08lx\n",
	     (unsigned long long)e->ts_us, (unsigned long)e->seq, e->task_id, (unsigned long)e->pc,
	     tstr, (unsigned long)e->addr, e->size, (unsigned long)e->val_before, (unsigned long)e->val_after);
}

static int writer_loop(int argc, char *argv[])
{
    int fd = -1;
    char log_filename[64];

    printf("[mmio_writer] starting writer loop...\n");

    /* 步骤1：根据命名格式生成文件名 */
    generate_log_filename(log_filename, sizeof(log_filename));
    printf("[mmio_writer] generated filename: %s\n", log_filename);

    /* 步骤2：根据生成的文件名创建.csv文件 */
    printf("[mmio_writer] creating file: %s\n", log_filename);
    fd = open(log_filename, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        printf("[mmio_writer] file creation failed (errno=%d), using memory logging\n", errno);
        fd = -1; /* 标记为内存模式 */
    } else {
        printf("[mmio_writer] file created successfully, fd=%d\n", fd);

        /* 步骤3：验证文件是否真正创建 */
        struct stat st;
        if (stat(log_filename, &st) < 0) {
            printf("[mmio_writer] file verification failed, errno=%d\n", errno);
            close(fd);
            fd = -1;
        } else {
            printf("[mmio_writer] file verified, size=%d bytes\n", (int)st.st_size);

            /* 步骤4：打开文件写入数据（写入CSV头部） */
            const char *header = "ts_us,seq,task_id,pc,type,addr,size,val_before,val_after\n";
            ssize_t written = write(fd, header, strlen(header));
            if (written < 0) {
                printf("[mmio_writer] header write failed, errno=%d\n", errno);
                close(fd);
                fd = -1;
            } else {
                printf("[mmio_writer] header written successfully, %d bytes\n", (int)written);
                fsync(fd); /* 强制同步到磁盘 */

                /* 步骤5：再次验证文件信息，确认SD卡上的实际状态 */
                struct stat st2;
                if (stat(log_filename, &st2) == 0) {
                    printf("[mmio_writer] final file verification: %s, size=%d bytes\n",
                           log_filename, (int)st2.st_size);
                } else {
                    printf("[mmio_writer] final verification failed, errno=%d\n", errno);
                }

                printf("[mmio_writer] file ready for data logging\n");

                /* 步骤6：列出SD卡上的实际文件，确认文件名 */
                list_sdcard_files();
            }
        }
    }

    mmio_log_entry_t batch[WRITE_BATCH];
    char linebuf[256];
    int log_count = 0;

    int loop_count = 0;
    while (1) {
	 loop_count++;

	 /* 防止无限循环，每1000次循环输出一次状态 */
	 if (loop_count % 1000 == 0) {
	     printf("[mmio_writer] loop %d, log_count %d\n", loop_count, log_count);
	 }

	 int n = 0;
	 /* pop up to WRITE_BATCH entries */
	 for (int i = 0; i < WRITE_BATCH; i++) {
	     if (mmio_log_pop(&batch[i]) == 0) {
		 n++;
	     } else {
		 break;
	     }
	 }

	 if (n > 0) {
	     /* write them sequentially */
	     for (int i = 0; i < n; i++) {
		 format_entry_csv(&batch[i], linebuf, sizeof(linebuf));

		 if (fd >= 0) {
		     /* 文件模式：写入文件 */
		     size_t L = strlen(linebuf);
		     ssize_t w = write(fd, linebuf, L);
		     if (w < 0) {
		         printf("[mmio_writer] write failed, errno=%d, switching to memory mode\n", errno);
		         close(fd);
		         fd = -1; /* 切换到内存模式 */
		     } else if (w != (ssize_t)L) {
		         printf("[mmio_writer] partial write: %d/%d bytes\n", (int)w, (int)L);
		     }
		 } else {
		     /* 内存模式：输出到控制台 */
		     printf("[mmio_log] %s", linebuf);
		 }
	     }

	     if (fd >= 0) {
		 if (fsync(fd) < 0) {
		     printf("[mmio_writer] fsync failed, errno=%d\n", errno);
		 }
	     }

	     log_count += n;
	     if (log_count % 100 == 0) {
		 printf("[mmio_writer] logged %d entries\n", log_count);
	     }

	     /* yield to allow other tasks */
	     usleep(1000);
	 } else {
	     /* no data, sleep a bit */
	     usleep(SLEEP_US);
	 }
    }

    if (fd >= 0) {
        close(fd);
    }
    return 0;
}

int mmio_writer_start(void)
{
    if (writer_task_pid > 0) return 0; /* already started */

    /* spawn writer task using PX4 standard method */
    writer_task_pid = px4_task_spawn_cmd("mmio_writer",
                                         SCHED_DEFAULT,
                                         SCHED_PRIORITY_DEFAULT,
                                         4096,  /* 增加栈大小从2048到4096 */
                                         writer_loop,
                                         (char * const *)NULL);
    if (writer_task_pid < 0) {
	 printf("[mmio_writer] task_create failed\n");
	 return -1;
    }
    return 0;
}
