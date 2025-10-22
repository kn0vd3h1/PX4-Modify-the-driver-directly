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
 *
 * @author PX4 Development Team
 */

#include <px4_platform_common/px4_config.h>
#include <px4_platform_common/log.h>
#include <px4_platform_common/module.h>
#include <unistd.h>
#include "mmio_wrap.h"

__EXPORT int mmio_monitor_main(int argc, char *argv[]);

int mmio_monitor_main(int argc, char *argv[])
{
    PX4_INFO("mmio_monitor starting...");
    /* 添加参数检查，支持测试模式 */
    if (argc > 1 && strcmp(argv[1], "test") == 0) {
        PX4_INFO("mmio_monitor test mode - not starting monitoring");
        PX4_INFO("Use 'mmio_monitor' to start full monitoring");
        return 0;
    }

    /* 添加攻击模拟模式 */
    if (argc > 1 && strcmp(argv[1], "attack") == 0) {
        PX4_INFO("mmio_monitor attack mode - running attack simulation");
        PX4_INFO("mmio_monitor initializing...");

        /* 延迟启动，让系统先稳定 */
        PX4_INFO("mmio_monitor waiting 2 seconds for system stability...");
        sleep(2);

        mmio_monitor_init();

        /* 等待writer启动 */
        sleep(1);

        /* 运行攻击模拟 */
        PX4_INFO("Starting MMIO attack simulation...");
        for (int i = 0; i < 1000; i++) {
            mmio_mon_putreg32(i, 0x40010000U);
            usleep(1000);  /* 1 kHz 写入 */
        }
        PX4_INFO("MMIO attack simulation completed");

        /* 继续监控 */
        while (1) {
            sleep(1);
        }
        return 0;
    }

    PX4_INFO("mmio_monitor initializing...");

    /* 延迟启动，让系统先稳定 */
    PX4_INFO("mmio_monitor waiting 2 seconds for system stability...");
    sleep(2);

    mmio_monitor_init();

    /* 仅作为长期运行模块占位；实际监控写入由 writer 负责 */
    while (1) {
        sleep(1);
    }
    return 0;
}
