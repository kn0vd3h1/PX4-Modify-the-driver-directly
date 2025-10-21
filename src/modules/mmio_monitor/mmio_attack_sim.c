// MMIO攻击模拟程序
// 用于模拟MMIO攻击行为，测试MMIO监控系统的检测能力

#include "mmio_wrap.h"  // 包含MMIO包装函数头文件
#include <stdio.h>      // 标准输入输出库
#include <unistd.h>     // Unix标准库，用于usleep函数

#define TEST_ADDR 0x40010000U  // 测试地址：STM32F4系列GPIOA基地址

// MMIO攻击模拟主函数
// 参数：argc - 命令行参数个数，argv - 命令行参数数组
// 返回值：程序退出状态码
__EXPORT int mmio_attack_sim_main(int argc, char *argv[])
{
    printf("[mmio_attack_sim] starting simulated MMIO attack...\n");  // 输出攻击模拟开始信息

    // 循环1000次，模拟高频MMIO写入攻击
    for (int i = 0; i < 1000; i++) {
        mmio_write32(i, TEST_ADDR);  // 向测试地址写入递增的值
        usleep(1000);              // 休眠1毫秒，实现1kHz的写入频率
    }

    printf("[mmio_attack_sim] done.\n");  // 输出攻击模拟完成信息
    return 0;  // 返回成功状态码
}
