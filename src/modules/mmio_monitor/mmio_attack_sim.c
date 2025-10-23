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
 * @file mmio_attack_sim.c
 *
 * MMIO attack simulation module for testing MMIO monitoring
 * MMIO攻击模拟模块 - 用于测试MMIO监控功能
 *
 * @author PX4 Development Team
 */

// 包含PX4平台通用配置头文件
#include <px4_platform_common/px4_config.h>
// 包含PX4平台通用日志头文件
#include <px4_platform_common/log.h>
// 包含PX4平台通用模块头文件
#include <px4_platform_common/module.h>
// 包含Unix标准库
#include <unistd.h>
// 包含MMIO包装函数头文件
#include "mmio_wrap.h"

// 测试地址定义
#define TEST_ADDR 0x40010000U

// 导出mmio_attack_sim_main函数，使其可以被PX4模块系统调用
__EXPORT int mmio_attack_sim_main(int argc, char *argv[]);

// MMIO攻击模拟主函数
int mmio_attack_sim_main(int argc, char *argv[])
{
    // 输出攻击模拟开始信息
    PX4_INFO("mmio_attack_sim starting simulated MMIO attack...");

    // 循环1000次进行攻击模拟
    for (int i = 0; i < 1000; i++) {
        // 向测试地址写入值i
        mmio_mon_putreg32(i, TEST_ADDR);
        // 休眠1毫秒，实现1kHz的写入频率
        usleep(1000);  /* 1 kHz 写入 */
    }

    // 输出攻击模拟完成信息
    PX4_INFO("mmio_attack_sim done.");
    // 返回0表示成功
    return 0;
}
