# PX4 IRQ寄存器地址分析

## 1. 概述

本文档分析PX4系统中IRQ（Interrupt Request，中断请求）相关的寄存器地址。PX4主要运行在ARM Cortex-M系列微控制器上（如STM32），中断管理通过NVIC（Nested Vectored Interrupt Controller，嵌套向量中断控制器）实现。

## 2. ARM Cortex-M架构IRQ寄存器

### 2.1 NVIC基地址

NVIC寄存器基地址通常为：
- **NVIC基地址**: `0xE000E000`
- 这是ARM Cortex-M标准定义的基地址

### 2.2 主要NVIC寄存器地址

#### 2.2.1 中断使能寄存器组（ISER - Interrupt Set-Enable Register）

| 寄存器 | 偏移地址 | 完整地址 | 功能 |
|--------|----------|----------|------|
| ISER0 | 0x000 | 0xE000E100 | 使能中断0-31 |
| ISER1 | 0x004 | 0xE000E104 | 使能中断32-63 |
| ISER2 | 0x008 | 0xE000E108 | 使能中断64-95 |
| ISER3 | 0x00C | 0xE000E10C | 使能中断96-127 |
| ... | ... | ... | ... |
| ISER7 | 0x01C | 0xE000E11C | 使能中断224-255 |

**说明**：写入1使能对应中断，写入0无效。读取1表示中断已使能。

#### 2.2.2 中断禁用寄存器组（ICER - Interrupt Clear-Enable Register）

| 寄存器 | 偏移地址 | 完整地址 | 功能 |
|--------|----------|----------|------|
| ICER0 | 0x080 | 0xE000E180 | 禁用中断0-31 |
| ICER1 | 0x084 | 0xE000E184 | 禁用中断32-63 |
| ICER2 | 0x088 | 0xE000E188 | 禁用中断64-95 |
| ICER3 | 0x08C | 0xE000E18C | 禁用中断96-127 |
| ... | ... | ... | ... |
| ICER7 | 0x09C | 0xE000E19C | 禁用中断224-255 |

**说明**：写入1禁用对应中断，写入0无效。

#### 2.2.3 中断挂起寄存器组（ISPR - Interrupt Set-Pending Register）

| 寄存器 | 偏移地址 | 完整地址 | 功能 |
|--------|----------|----------|------|
| ISPR0 | 0x100 | 0xE000E200 | 挂起中断0-31 |
| ISPR1 | 0x104 | 0xE000E204 | 挂起中断32-63 |
| ISPR2 | 0x108 | 0xE000E208 | 挂起中断64-95 |
| ISPR3 | 0x10C | 0xE000E20C | 挂起中断96-127 |
| ... | ... | ... | ... |
| ISPR7 | 0x11C | 0xE000E21C | 挂起中断224-255 |

**说明**：写入1挂起对应中断，可软件触发中断。

#### 2.2.4 中断清除挂起寄存器组（ICPR - Interrupt Clear-Pending Register）

| 寄存器 | 偏移地址 | 完整地址 | 功能 |
|--------|----------|----------|------|
| ICPR0 | 0x180 | 0xE000E280 | 清除挂起中断0-31 |
| ICPR1 | 0x184 | 0xE000E284 | 清除挂起中断32-63 |
| ICPR2 | 0x188 | 0xE000E288 | 清除挂起中断64-95 |
| ICPR3 | 0x18C | 0xE000E28C | 清除挂起中断96-127 |
| ... | ... | ... | ... |
| ICPR7 | 0x19C | 0xE000E29C | 清除挂起中断224-255 |

**说明**：写入1清除对应中断的挂起状态。

#### 2.2.5 中断活动状态寄存器组（IABR - Interrupt Active Bit Register）

| 寄存器 | 偏移地址 | 完整地址 | 功能 |
|--------|----------|----------|------|
| IABR0 | 0x200 | 0xE000E300 | 中断0-31活动状态 |
| IABR1 | 0x204 | 0xE000E304 | 中断32-63活动状态 |
| IABR2 | 0x208 | 0xE000E308 | 中断64-95活动状态 |
| IABR3 | 0x20C | 0xE000E30C | 中断96-127活动状态 |
| ... | ... | ... | ... |
| IABR7 | 0x21C | 0xE000E31C | 中断224-255活动状态 |

**说明**：只读寄存器，1表示中断正在执行。

#### 2.2.6 中断优先级寄存器组（IPR - Interrupt Priority Register）

| 寄存器 | 偏移地址 | 完整地址 | 功能 |
|--------|----------|----------|------|
| IPR0 | 0x300 | 0xE000E400 | 中断0-3优先级 |
| IPR1 | 0x304 | 0xE000E404 | 中断4-7优先级 |
| IPR2 | 0x308 | 0xE000E408 | 中断8-11优先级 |
| ... | ... | ... | ... |
| IPR59 | 0x3EC | 0xE000E4EC | 中断236-239优先级 |

**说明**：每个寄存器包含4个中断的优先级，每个中断占用8位（实际使用高4位）。

### 2.3 其他重要NVIC寄存器

| 寄存器名称 | 偏移地址 | 完整地址 | 功能 |
|-----------|----------|----------|------|
| STIR | 0xE00 | 0xE000EF00 | Software Trigger Interrupt Register（软件触发中断寄存器） |

## 3. STM32特定IRQ寄存器

### 3.1 EXTI（外部中断/事件控制器）

对于STM32系列，外部中断通过EXTI控制器管理：

| 寄存器 | 偏移地址 | 功能 |
|--------|----------|------|
| IMR | 0x00 | 中断屏蔽寄存器 |
| EMR | 0x04 | 事件屏蔽寄存器 |
| RTSR | 0x08 | 上升沿触发选择寄存器 |
| FTSR | 0x0C | 下降沿触发选择寄存器 |
| SWIER | 0x10 | 软件中断事件寄存器 |
| PR | 0x14 | 挂起寄存器 |

**EXTI基地址**：
- STM32F1系列：`0x40010400`
- STM32F4系列：`0x40013C00`
- STM32F7系列：`0x40013C00`
- STM32H7系列：`0x58021800`

### 3.2 SYSCFG（系统配置控制器）

用于配置外部中断线映射：

| 寄存器 | 偏移地址 | 功能 |
|--------|----------|------|
| EXTICR1 | 0x08 | 外部中断配置寄存器1（EXTI0-3） |
| EXTICR2 | 0x0C | 外部中断配置寄存器2（EXTI4-7） |
| EXTICR3 | 0x10 | 外部中断配置寄存器3（EXTI8-11） |
| EXTICR4 | 0x14 | 外部中断配置寄存器4（EXTI12-15） |

**SYSCFG基地址**：
- STM32F1系列：`0x40010000`
- STM32F4系列：`0x40013800`
- STM32F7系列：`0x40013800`
- STM32H7系列：`0x58000400`

## 4. PX4中的IRQ中断向量

### 4.1 常见中断向量号

PX4系统中常见的中断向量号（IRQn）包括：

| 中断向量 | IRQ号 | 功能 |
|---------|-------|------|
| Reset_IRQn | -15 | 复位中断 |
| NonMaskableInt_IRQn | -14 | 不可屏蔽中断 |
| HardFault_IRQn | -13 | 硬件错误中断 |
| MemoryManagement_IRQn | -12 | 内存管理错误 |
| BusFault_IRQn | -11 | 总线错误 |
| UsageFault_IRQn | -10 | 用法错误 |
| SVCall_IRQn | -5 | 系统服务调用 |
| PendSV_IRQn | -2 | 可挂起的系统调用 |
| SysTick_IRQn | -1 | 系统滴答定时器 |

### 4.2 外设中断向量

| 中断向量 | IRQ号 | 功能 |
|---------|-------|------|
| TIM1_IRQn | 24 | 定时器1中断 |
| TIM2_IRQn | 28 | 定时器2中断 |
| TIM3_IRQn | 29 | 定时器3中断 |
| TIM4_IRQn | 30 | 定时器4中断 |
| USART1_IRQn | 37 | USART1中断 |
| USART2_IRQn | 38 | USART2中断 |
| USART3_IRQn | 39 | USART3中断 |
| EXTI0_IRQn | 6 | 外部中断线0 |
| EXTI1_IRQn | 7 | 外部中断线1 |
| EXTI2_IRQn | 8 | 外部中断线2 |
| EXTI3_IRQn | 9 | 外部中断线3 |
| EXTI4_IRQn | 10 | 外部中断线4 |
| EXTI9_5_IRQn | 23 | 外部中断线5-9 |
| EXTI15_10_IRQn | 40 | 外部中断线10-15 |

**注意**：具体的中断向量号取决于使用的STM32型号，以上为常见配置。

## 5. 寄存器访问方式

### 5.1 直接寄存器访问

```c
// 使能中断
#define NVIC_ISER0     (*(volatile uint32_t *)0xE000E100)
#define NVIC_ICER0     (*(volatile uint32_t *)0xE000E180)
#define NVIC_ISPR0     (*(volatile uint32_t *)0xE000E200)
#define NVIC_ICPR0     (*(volatile uint32_t *)0xE000E280)
#define NVIC_IABR0     (*(volatile uint32_t *)0xE000E300)
#define NVIC_IPR0      (*(volatile uint32_t *)0xE000E400)

// 使能中断IRQn（假设IRQn < 32）
void enable_irq(uint8_t irqn) {
    NVIC_ISER0 = (1 << irqn);
}

// 禁用中断
void disable_irq(uint8_t irqn) {
    NVIC_ICER0 = (1 << irqn);
}

// 设置中断优先级（每个中断8位，只用高4位）
void set_irq_priority(uint8_t irqn, uint8_t priority) {
    uint8_t reg_idx = irqn / 4;
    uint8_t bit_pos = (irqn % 4) * 8;
    uint32_t mask = 0xFF << bit_pos;
    uint32_t value = (priority << 4) << bit_pos;

    volatile uint32_t *ipr = (volatile uint32_t *)(0xE000E400 + reg_idx * 4);
    *ipr = (*ipr & ~mask) | value;
}
```

### 5.2 使用HAL库函数（推荐）

PX4通常使用STM32 HAL库或CMSIS库：

```c
#include "stm32h7xx.h"  // 根据具体芯片型号

// 使能中断
HAL_NVIC_EnableIRQ(IRQn_Type IRQn);

// 禁用中断
HAL_NVIC_DisableIRQ(IRQn_Type IRQn);

// 设置中断优先级
HAL_NVIC_SetPriority(IRQn_Type IRQn, uint32_t PreemptPriority, uint32_t SubPriority);

// 获取中断优先级
uint32_t HAL_NVIC_GetPriority(IRQn_Type IRQn);

// 清除挂起中断
HAL_NVIC_ClearPendingIRQ(IRQn_Type IRQn);

// 获取挂起状态
uint32_t HAL_NVIC_GetPendingIRQ(IRQn_Type IRQn);
```

## 6. 中断优先级分组

### 6.1 优先级分组配置

NVIC支持优先级分组，通过SCB->AIRCR寄存器配置：

**SCB->AIRCR寄存器地址**: `0xE000ED0C`

| 分组 | PreemptPriority位 | SubPriority位 | 抢占优先级范围 | 子优先级范围 |
|------|-------------------|---------------|----------------|--------------|
| 0 | 0 | 4 | 0 | 0-15 |
| 1 | 1 | 3 | 0-1 | 0-7 |
| 2 | 2 | 2 | 0-3 | 0-3 |
| 3 | 3 | 1 | 0-7 | 0-1 |
| 4 | 4 | 0 | 0-15 | 0 |

**配置代码**：
```c
void NVIC_PriorityGroupConfig(uint32_t PriorityGroup) {
    SCB->AIRCR = 0x05FA0000 | PriorityGroup << 8;
}
```

## 7. PX4驱动中的IRQ使用示例

### 7.1 传感器中断配置

典型的传感器驱动中断配置流程：

```c
// 1. 配置GPIO为外部中断模式
// 2. 配置EXTI寄存器
// 3. 在NVIC中使能中断
// 4. 实现中断服务函数

void sensor_irq_init(void) {
    // 配置GPIO
    GPIO_InitTypeDef GPIO_InitStruct = {0};
    GPIO_InitStruct.Pin = GPIO_PIN_0;
    GPIO_InitStruct.Mode = GPIO_MODE_IT_RISING;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    // 配置EXTI
    HAL_NVIC_SetPriority(EXTI0_IRQn, 5, 0);
    HAL_NVIC_EnableIRQ(EXTI0_IRQn);
}

// 中断服务函数
void EXTI0_IRQHandler(void) {
    HAL_GPIO_EXTI_IRQHandler(GPIO_PIN_0);
}
```

## 8. 寄存器地址映射总结表

### 8.1 NVIC寄存器地址映射

| 寄存器类型 | 基地址 | 偏移范围 | 说明 |
|-----------|--------|----------|------|
| ISER | 0xE000E100 | 0x000-0x01C | 中断使能寄存器 |
| ICER | 0xE000E180 | 0x080-0x09C | 中断禁用寄存器 |
| ISPR | 0xE000E200 | 0x100-0x11C | 中断挂起寄存器 |
| ICPR | 0xE000E280 | 0x180-0x19C | 中断清除挂起寄存器 |
| IABR | 0xE000E300 | 0x200-0x21C | 中断活动寄存器 |
| IPR | 0xE000E400 | 0x300-0x3EC | 中断优先级寄存器 |

### 8.2 系统控制寄存器（SCB）

| 寄存器 | 地址 | 功能 |
|--------|------|------|
| SCB->CPUID | 0xE000ED00 | CPU标识寄存器 |
| SCB->ICSR | 0xE000ED04 | 中断控制和状态寄存器 |
| SCB->VTOR | 0xE000ED08 | 向量表偏移寄存器 |
| SCB->AIRCR | 0xE000ED0C | 应用中断和复位控制寄存器 |
| SCB->SCR | 0xE000ED10 | 系统控制寄存器 |
| SCB->CCR | 0xE000ED14 | 配置和控制寄存器 |

## 9. 调试和诊断

### 9.1 查看当前中断状态

```c
// 检查中断是否使能
bool is_irq_enabled(uint8_t irqn) {
    uint8_t reg_idx = irqn / 32;
    uint8_t bit_pos = irqn % 32;
    volatile uint32_t *iser = (volatile uint32_t *)(0xE000E100 + reg_idx * 4);
    return (*iser >> bit_pos) & 0x1;
}

// 检查中断是否挂起
bool is_irq_pending(uint8_t irqn) {
    uint8_t reg_idx = irqn / 32;
    uint8_t bit_pos = irqn % 32;
    volatile uint32_t *ispr = (volatile uint32_t *)(0xE000E200 + reg_idx * 4);
    return (*ispr >> bit_pos) & 0x1;
}

// 检查中断是否活动
bool is_irq_active(uint8_t irqn) {
    uint8_t reg_idx = irqn / 32;
    uint8_t bit_pos = irqn % 32;
    volatile uint32_t *iabr = (volatile uint32_t *)(0xE000E300 + reg_idx * 4);
    return (*iabr >> bit_pos) & 0x1;
}
```

### 9.2 获取当前中断优先级

```c
uint8_t get_irq_priority(uint8_t irqn) {
    uint8_t reg_idx = irqn / 4;
    uint8_t bit_pos = (irqn % 4) * 8;
    volatile uint32_t *ipr = (volatile uint32_t *)(0xE000E400 + reg_idx * 4);
    return ((*ipr >> bit_pos) & 0xFF) >> 4;  // 返回高4位
}
```

## 10. 注意事项

1. **寄存器访问权限**：某些寄存器只能在特权模式下访问
2. **中断优先级**：数值越小优先级越高（0为最高优先级）
3. **中断嵌套**：高优先级中断可以打断低优先级中断
4. **中断向量表**：系统启动时需要正确配置中断向量表地址
5. **原子操作**：修改中断寄存器时注意中断安全
6. **芯片差异**：不同STM32系列的寄存器地址可能略有差异

## 11. 参考资料

- ARM Cortex-M3/M4/M7技术参考手册
- STM32系列参考手册
- PX4开发文档
- CMSIS标准文档

## 12. 版本信息

- 文档版本：v1.0
- 创建日期：2024年
- 适用平台：PX4 Autopilot on ARM Cortex-M系列微控制器

