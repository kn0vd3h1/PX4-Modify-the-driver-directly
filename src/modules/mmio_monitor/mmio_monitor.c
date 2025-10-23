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
 * MMIO access monitor module for PX4 - monitors and logs MMIO operations
 * PX4的MMIO访问监控模块 - 监控和记录MMIO操作
 *
 * @author PX4 Development Team
 */

#include <px4_platform_common/px4_config.h>
#include <px4_platform_common/log.h>
#include <px4_platform_common/module.h>
#include <unistd.h>
#include <string.h>
#include "mmio_wrap.h"
#include "mmio_log.h"

__EXPORT int mmio_monitor_main(int argc, char *argv[]);

int mmio_monitor_main(int argc, char *argv[])
{
    PX4_INFO("MMIO Monitor starting...");

    // 检查是否启用了全局MMIO监控
    #ifdef CONFIG_MMIO_MONITOR_ENABLED
        PX4_INFO("Global MMIO monitoring is ENABLED");
        PX4_INFO("All register accesses will be monitored and logged");
    #else
        PX4_WARN("Global MMIO monitoring is DISABLED");
        PX4_WARN("Enable CONFIG_MMIO_MONITOR_ENABLED to monitor register accesses");
        return -1;
    #endif

    // 检查命令行参数
    if (argc > 1) {
        if (strcmp(argv[1], "test") == 0) {
            PX4_INFO("Test mode - checking if monitoring is enabled");
            PX4_INFO("Global MMIO monitoring status: %s",
                     #ifdef CONFIG_MMIO_MONITOR_ENABLED
                     "ENABLED"
                     #else
                     "DISABLED"
                     #endif
                     );

            #ifdef CONFIG_MMIO_MONITOR_ENABLED
            PX4_INFO("Testing MMIO access monitoring...");

            // 初始化监控
            mmio_monitor_init();
            sleep(1);

            // 触发一些MMIO访问
            PX4_INFO("Triggering test MMIO accesses...");
            for (int i = 0; i < 10; i++) {
                // 使用getreg/putreg宏来触发监控
                uint32_t val = getreg32(0x40020000U);  // GPIOA寄存器
                putreg32(val | 0x01, 0x40020000U);     // 设置GPIOA
                usleep(100000);  // 100ms间隔
            }
            PX4_INFO("Test MMIO accesses completed");
            #endif

            return 0;
        }
        else if (strcmp(argv[1], "attack") == 0) {
            PX4_INFO("Attack simulation mode - generating test MMIO accesses");
            PX4_INFO("Initializing MMIO monitoring...");

            // 延迟启动，让系统先稳定
            PX4_INFO("Waiting 2 seconds for system stability...");
            sleep(2);

            // 初始化MMIO监控系统
            mmio_monitor_init();

            // 等待writer启动
            sleep(1);

            // 运行攻击模拟
            PX4_INFO("Starting MMIO attack simulation...");
            for (int i = 0; i < 1000; i++) {
                mmio_mon_putreg32(i, 0x40010000U);
                usleep(1000);  /* 1 kHz 写入 */
            }
            PX4_INFO("MMIO attack simulation completed");

            // 继续监控
            while (1) {
                sleep(1);
            }
            return 0;
        }
        else if (strcmp(argv[1], "help") == 0) {
            PX4_INFO("MMIO Monitor Usage:");
            PX4_INFO("  mmio_monitor          - Start global MMIO monitoring");
            PX4_INFO("  mmio_monitor test     - Test if monitoring is enabled");
            PX4_INFO("  mmio_monitor attack   - Run attack simulation with monitoring");
            PX4_INFO("  mmio_monitor help     - Show this help");
            return 0;
        }
        else {
            PX4_ERR("Unknown parameter: %s", argv[1]);
            PX4_INFO("Use 'mmio_monitor help' for usage information");
            return -1;
        }
    }

    // 正常监控模式
    PX4_INFO("Starting global MMIO monitoring...");
    PX4_INFO("All register accesses will be logged to SD card");

    // 延迟启动，让系统先稳定
    PX4_INFO("Waiting 2 seconds for system stability...");
    sleep(2);

    // 初始化MMIO监控系统
    int ret = mmio_monitor_init();
    if (ret != 0) {
        PX4_ERR("Failed to initialize MMIO monitoring: %d", ret);
        return ret;
    }

    PX4_INFO("MMIO monitoring initialized successfully");
    PX4_INFO("Monitoring all register accesses...");
    PX4_INFO("Log files will be saved to SD card with format: MMIO_YYMMDDHHMM.CSV");

    // // 添加一个简单的测试来验证宏替换是否工作
    // PX4_INFO("Testing macro replacement...");
    // uint32_t test_val = getreg32(0x40020000U);  // GPIOA寄存器
    // PX4_INFO("Test read from GPIOA: 0x%08lx", (unsigned long)test_val);

    // // 等待一下让测试访问被记录
    // sleep(1);
    // uint32_t test_log_count = mmio_get_log_count();
    // PX4_INFO("Test log count after GPIOA read: %lu", (unsigned long)test_log_count);

    // if (test_log_count == 0) {
    //     PX4_WARN("No MMIO access detected! Macro replacement may not be working.");
    //     PX4_WARN("This could mean:");
    //     PX4_WARN("1. System is not accessing registers");
    //     PX4_WARN("2. Macro replacement is not working");
    //     PX4_WARN("3. Frequency limiting is too strict");
    // } else {
    //     PX4_INFO("MMIO access detected! Monitoring is working correctly.");
    // }

    // 主循环 - 保持监控运行
    int loop_count = 0;
    while (1) {
        sleep(1);
        loop_count++;

        // 每10秒输出一次状态信息，并检查是否有MMIO访问
        if (loop_count % 10 == 0) {
            uint32_t log_count = mmio_get_log_count();
            PX4_INFO("MMIO monitoring active - %d seconds elapsed, log_count: %lu", loop_count, (unsigned long)log_count);

            // 每30秒主动触发一些MMIO访问来测试监控
            if (loop_count % 30 == 0) {
                PX4_INFO("Triggering test MMIO accesses...");
                for (int i = 0; i < 5; i++) {
                    uint32_t val = getreg32(0x40020000U + i * 4);  // 读取不同的GPIO寄存器
                    putreg32(val, 0x40020000U + i * 4);            // 写回相同值
                }
                sleep(1);
                uint32_t new_log_count = mmio_get_log_count();
                PX4_INFO("After test accesses, log_count: %lu (increased by %lu)",
                         (unsigned long)new_log_count, (unsigned long)(new_log_count - log_count));
            }

            if (log_count == 0) {
                PX4_INFO("Waiting for MMIO accesses... (try running other commands or sensors)");
            }
        }

        // 每60秒输出一次详细状态
        if (loop_count % 60 == 0) {
            PX4_INFO("MMIO monitoring active - %d seconds elapsed", loop_count);
            PX4_INFO("If no MMIO accesses detected, try:");
            PX4_INFO("  - Running sensor commands (e.g., 'sensors status')");
            PX4_INFO("  - Starting other modules");
            PX4_INFO("  - Using 'mmio_monitor attack' for test access");
        }
    }

    return 0;
}
