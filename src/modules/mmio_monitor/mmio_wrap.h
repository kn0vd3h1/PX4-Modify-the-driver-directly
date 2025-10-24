// MMIO包装函数头文件保护宏
#ifndef MMIO_WRAP_H
#define MMIO_WRAP_H

// 包含标准整数类型定义
#include <stdint.h>

// 包含MMIO日志相关头文件
#include "mmio_log.h"

// 时间戳获取函数声明
// 获取当前时间戳（微秒）
// 返回值：当前时间戳（微秒）
uint64_t now_us(void);

#ifdef __cplusplus
extern "C" {
#endif

/* 初始化日志与 writer；在系统初始化早期调用 */
// MMIO监控系统初始化函数
// 初始化日志系统和启动写入器任务
// 返回值：0表示成功，-1表示失败
int mmio_monitor_init(void);

/* 装饰替代接口 (用于替换 getreg/putreg) */
// 8位寄存器监控读取函数
// 参数：addr - 寄存器地址
// 返回值：读取的8位值
uint8_t  mmio_mon_getreg8(uintptr_t addr);

// 16位寄存器监控读取函数
// 参数：addr - 寄存器地址
// 返回值：读取的16位值
uint16_t mmio_mon_getreg16(uintptr_t addr);

// 32位寄存器监控读取函数
// 参数：addr - 寄存器地址
// 返回值：读取的32位值
uint32_t mmio_mon_getreg32(uintptr_t addr);

// 8位寄存器监控写入函数
// 参数：val - 要写入的8位值，addr - 寄存器地址
void mmio_mon_putreg8(uint8_t val, uintptr_t addr);

// 16位寄存器监控写入函数
// 参数：val - 要写入的16位值，addr - 寄存器地址
void mmio_mon_putreg16(uint16_t val, uintptr_t addr);

// 32位寄存器监控写入函数
// 参数：val - 要写入的32位值，addr - 寄存器地址
void mmio_mon_putreg32(uint32_t val, uintptr_t addr);

#ifdef __cplusplus
}
#endif

// 头文件保护宏结束
#endif /* MMIO_WRAP_H */
