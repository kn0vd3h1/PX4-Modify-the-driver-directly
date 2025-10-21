/****************************************************************************
 * arch/arm/src/common/mmio_wrap.h
 * MMIO访问包装函数头文件
 * 定义安全的MMIO访问接口和便捷宏，用于替换系统级寄存器访问宏
 ****************************************************************************/
 #pragma once  // 防止头文件重复包含

 #include <stdint.h>  // 标准整数类型定义

 #ifdef __cplusplus  // C++兼容性处理开始
 extern "C" {        // 使用C链接约定
 #endif

 // 初始化函数声明
 void mmio_wrap_init(void);  // MMIO包装模块初始化函数
 void mmio_dump_logs(void); // MMIO日志转储函数

 // 8/16/32位MMIO读取函数声明
 uint8_t  mmio_read8(uintptr_t addr);   // 8位MMIO读取函数
 uint16_t mmio_read16(uintptr_t addr);  // 16位MMIO读取函数
 uint32_t mmio_read32(uintptr_t addr);  // 32位MMIO读取函数

// 8/16/32位MMIO写入函数声明
void mmio_write8(uint8_t val, uintptr_t addr);   // 8位MMIO写入函数
void mmio_write16(uint16_t val, uintptr_t addr); // 16位MMIO写入函数
void mmio_write32(uint32_t val, uintptr_t addr); // 32位MMIO写入函数

// HW_READ32/HW_WRITE32函数声明，用于NuttX内核GPIO驱动
uint32_t HW_READ32(uintptr_t addr);              // 硬件32位读取函数
void HW_WRITE32(uintptr_t addr, uint32_t val);  // 硬件32位写入函数

 /* 覆盖原始寄存器访问宏 */
 #define getreg8(a)     mmio_read8((uintptr_t)(a))                    // 8位寄存器读取宏，替换系统级getreg8
 #define getreg16(a)    mmio_read16((uintptr_t)(a))                  // 16位寄存器读取宏，替换系统级getreg16
 #define getreg32(a)    mmio_read32((uintptr_t)(a))                  // 32位寄存器读取宏，替换系统级getreg32
#define putreg8(v,a)   mmio_write8((uint8_t)(v),(uintptr_t)(a))     // 8位寄存器写入宏，替换系统级putreg8
#define putreg16(v,a)  mmio_write16((uint16_t)(v),(uintptr_t)(a))   // 16位寄存器写入宏，替换系统级putreg16
#define putreg32(v,a)  mmio_write32((uint32_t)(v),(uintptr_t)(a))   // 32位寄存器写入宏，替换系统级putreg32
 #define modreg32(v,m,a) putreg32((getreg32(a) & ~(m)) | ((v) & (m)), a)  // 32位寄存器修改宏，读-改-写操作

 #ifdef __cplusplus  // C++兼容性处理结束
 }                   // 结束C链接约定
 #endif
