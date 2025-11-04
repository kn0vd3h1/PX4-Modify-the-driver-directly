# PX4定时器寄存器地址分析

## 文档信息

- **分析对象**: PX4定时器（Timer）寄存器地址
- **涉及平台**: STM32F4/F7/H7系列
- **文档版本**: v1.0
- **创建日期**: 2024

---

## 目录

1. [概述](#概述)
2. [定时器分类与基地址](#定时器分类与基地址)
3. [定时器寄存器偏移地址](#定时器寄存器偏移地址)
4. [定时器寄存器完整地址](#定时器寄存器完整地址)
5. [高级定时器寄存器](#高级定时器寄存器)
6. [通用定时器寄存器](#通用定时器寄存器)
7. [基本定时器寄存器](#基本定时器寄存器)
8. [SysTick系统定时器寄存器](#systick系统定时器寄存器)
9. [寄存器访问示例](#寄存器访问示例)
10. [PX4中的定时器使用](#px4中的定时器使用)
11. [SysTick与TIM定时器的区别](#systick与tim定时器的区别)

---

## 概述

PX4基于STM32微控制器，使用NuttX实时操作系统。定时器是STM32中重要的外设，用于PWM输出、输入捕获、定时等功能。本文档详细分析PX4中定时器寄存器的地址定义和使用。

### 定时器类型

STM32定时器分为三类：

1. **高级定时器（Advanced Timer）**: TIM1, TIM8, TIM20
   - 支持互补输出、死区控制
   - 用于电机控制、PWM生成

2. **通用定时器（General Timer）**: TIM2-TIM5, TIM9-TIM14, TIM15-TIM17
   - 支持输入捕获、输出比较、PWM
   - 用于传感器数据采集、PWM输出

3. **基本定时器（Basic Timer）**: TIM6, TIM7
   - 仅用于定时功能
   - 用于系统定时、DAC触发

4. **系统定时器（SysTick）**: ARM Cortex-M内核定时器
   - 位于NVIC（嵌套向量中断控制器）中
   - 用于系统滴答、任务调度
   - 地址空间：0xE000E000（NVIC基地址）

---

## 定时器分类与基地址

### 2.1 STM32F4系列定时器基地址

#### APB1总线定时器（低速外设）

```c
#define STM32_TIM2_BASE      0x40000000     /* TIM2 timer */
#define STM32_TIM3_BASE      0x40000400     /* TIM3 timer */
#define STM32_TIM4_BASE      0x40000800     /* TIM4 timer */
#define STM32_TIM5_BASE      0x40000c00     /* TIM5 timer */
#define STM32_TIM6_BASE      0x40001000     /* TIM6 timer */
#define STM32_TIM7_BASE      0x40001400     /* TIM7 timer */
#define STM32_TIM12_BASE     0x40001800     /* TIM12 timer */
#define STM32_TIM13_BASE     0x40001c00     /* TIM13 timer */
#define STM32_TIM14_BASE     0x40002000     /* TIM14 timer */
```

地址范围：每个定时器占用1KB（0x400字节）地址空间。

#### APB2总线定时器（高速外设）

```c
#define STM32_TIM1_BASE      0x40010000     /* TIM1 timer */
#define STM32_TIM8_BASE      0x40010400     /* TIM8 timer */
#define STM32_TIM9_BASE      0x40014000     /* TIM9 timer */
#define STM32_TIM10_BASE     0x40014400     /* TIM10 timer */
#define STM32_TIM11_BASE     0x40014800     /* TIM11 timer */
```

### 2.2 地址映射规律

```
APB1定时器基地址：
  TIM2:  0x40000000 (起始)
  TIM3:  0x40000400 (+0x400)
  TIM4:  0x40000800 (+0x400)
  TIM5:  0x40000c00 (+0x400)
  TIM6:  0x40001000 (+0x400)
  TIM7:  0x40001400 (+0x400)
  TIM12: 0x40001800 (+0x400)
  TIM13: 0x40001c00 (+0x400)
  TIM14: 0x40002000 (+0x400)

APB2定时器基地址：
  TIM1:  0x40010000 (起始)
  TIM8:  0x40010400 (+0x400)
  TIM9:  0x40014000 (+0x380)
  TIM10: 0x40014400 (+0x400)
  TIM11: 0x40014800 (+0x400)
```

---

## 定时器寄存器偏移地址

### 3.1 高级定时器寄存器偏移（TIM1, TIM8）

```c
/* Advanced Timers - TIM1, TIM8 */
#define STM32_ATIM_CR1_OFFSET      0x0000  /* Control register 1 (16-bit) */
#define STM32_ATIM_CR2_OFFSET      0x0004  /* Control register 2 (16-bit) */
#define STM32_ATIM_SMCR_OFFSET    0x0008  /* Slave mode control register (16-bit) */
#define STM32_ATIM_DIER_OFFSET    0x000c  /* DMA/Interrupt enable register (16-bit) */
#define STM32_ATIM_SR_OFFSET      0x0010  /* Status register (16-bit) */
#define STM32_ATIM_EGR_OFFSET     0x0014  /* Event generation register (16-bit) */
#define STM32_ATIM_CCMR1_OFFSET   0x0018  /* Capture/compare mode register 1 (16-bit) */
#define STM32_ATIM_CCMR2_OFFSET   0x001c  /* Capture/compare mode register 2 (16-bit) */
#define STM32_ATIM_CCER_OFFSET    0x0020  /* Capture/compare enable register (16-bit) */
#define STM32_ATIM_CNT_OFFSET     0x0024  /* Counter (16-bit) */
#define STM32_ATIM_PSC_OFFSET     0x0028  /* Prescaler (16-bit) */
#define STM32_ATIM_ARR_OFFSET     0x002c  /* Auto-reload register (16-bit) */
#define STM32_ATIM_RCR_OFFSET     0x0030  /* Repetition counter register (16-bit) */
#define STM32_ATIM_CCR1_OFFSET    0x0034  /* Capture/compare register 1 (16-bit) */
#define STM32_ATIM_CCR2_OFFSET    0x0038  /* Capture/compare register 2 (16-bit) */
#define STM32_ATIM_CCR3_OFFSET    0x003c  /* Capture/compare register 3 (16-bit) */
#define STM32_ATIM_CCR4_OFFSET    0x0040  /* Capture/compare register 4 (16-bit) */
#define STM32_ATIM_BDTR_OFFSET    0x0044  /* Break and dead-time register (16-bit) */
#define STM32_ATIM_DCR_OFFSET     0x0048  /* DMA control register (16-bit) */
#define STM32_ATIM_DMAR_OFFSET    0x004c  /* DMA address for burst mode (16-bit) */
```

### 3.2 通用定时器寄存器偏移（TIM2-TIM5）

```c
/* General Timers - TIM2, TIM3, TIM4, TIM5 */
#define STM32_GTIM_CR1_OFFSET      0x0000  /* Control register 1 (16-bit) */
#define STM32_GTIM_CR2_OFFSET      0x0004  /* Control register 2 (16-bit, TIM2-5 only) */
#define STM32_GTIM_SMCR_OFFSET    0x0008  /* Slave mode control register (16-bit, TIM2-5 only) */
#define STM32_GTIM_DIER_OFFSET    0x000c  /* DMA/Interrupt enable register (16-bit) */
#define STM32_GTIM_SR_OFFSET      0x0010  /* Status register (16-bit) */
#define STM32_GTIM_EGR_OFFSET     0x0014  /* Event generation register (16-bit) */
#define STM32_GTIM_CCMR1_OFFSET   0x0018  /* Capture/compare mode register 1 (16-bit) */
#define STM32_GTIM_CCMR2_OFFSET   0x001c  /* Capture/compare mode register 2 (16-bit, TIM2-5 only) */
#define STM32_GTIM_CCER_OFFSET    0x0020  /* Capture/compare enable register (16-bit) */
#define STM32_GTIM_CNT_OFFSET     0x0024  /* Counter (16-bit* or 32-bit TIM2/5) */
#define STM32_GTIM_PSC_OFFSET     0x0028  /* Prescaler (16-bit) */
#define STM32_GTIM_ARR_OFFSET     0x002c  /* Auto-reload register (16-bit) */
#define STM32_GTIM_CCR1_OFFSET    0x0034  /* Capture/compare register 1 (16-bit or 32-bit TIM2/5) */
#define STM32_GTIM_CCR2_OFFSET    0x0038  /* Capture/compare register 2 */
#define STM32_GTIM_CCR3_OFFSET    0x003c  /* Capture/compare register 3 */
#define STM32_GTIM_CCR4_OFFSET    0x0040  /* Capture/compare register 4 */
#define STM32_GTIM_DCR_OFFSET     0x0048  /* DMA control register (16-bit, TIM2-5 only) */
#define STM32_GTIM_DMAR_OFFSET    0x004c  /* DMA address for burst mode (16-bit, TIM2-5 only) */
#define STM32_GTIM_OR_OFFSET      0x0050  /* Timer 2/5/11/16 option register */
```

### 3.3 基本定时器寄存器偏移（TIM6, TIM7）

```c
/* Basic Timers - TIM6 and TIM7 */
#define STM32_BTIM_CR1_OFFSET     0x0000  /* Control register 1 (16-bit) */
#define STM32_BTIM_CR2_OFFSET     0x0004  /* Control register 2 (16-bit) */
#define STM32_BTIM_DIER_OFFSET    0x000c  /* DMA/Interrupt enable register (16-bit) */
#define STM32_BTIM_SR_OFFSET      0x0010  /* Status register (16-bit) */
#define STM32_BTIM_EGR_OFFSET     0x0014  /* Event generation register (16-bit) */
#define STM32_BTIM_CNT_OFFSET     0x0024  /* Counter (16-bit) */
#define STM32_BTIM_PSC_OFFSET     0x0028  /* Prescaler (16-bit) */
#define STM32_BTIM_ARR_OFFSET     0x002c  /* Auto-reload register (16-bit) */
```

---

## 定时器寄存器完整地址

### 4.1 TIM1寄存器地址（高级定时器）

```c
/* TIM1寄存器地址定义 */
#define STM32_TIM1_CR1          (STM32_TIM1_BASE+STM32_ATIM_CR1_OFFSET)    /* 0x40010000 */
#define STM32_TIM1_CR2          (STM32_TIM1_BASE+STM32_ATIM_CR2_OFFSET)    /* 0x40010004 */
#define STM32_TIM1_SMCR         (STM32_TIM1_BASE+STM32_ATIM_SMCR_OFFSET)  /* 0x40010008 */
#define STM32_TIM1_DIER         (STM32_TIM1_BASE+STM32_ATIM_DIER_OFFSET)   /* 0x4001000c */
#define STM32_TIM1_SR           (STM32_TIM1_BASE+STM32_ATIM_SR_OFFSET)    /* 0x40010010 */
#define STM32_TIM1_EGR          (STM32_TIM1_BASE+STM32_ATIM_EGR_OFFSET)   /* 0x40010014 */
#define STM32_TIM1_CCMR1        (STM32_TIM1_BASE+STM32_ATIM_CCMR1_OFFSET) /* 0x40010018 */
#define STM32_TIM1_CCMR2        (STM32_TIM1_BASE+STM32_ATIM_CCMR2_OFFSET)  /* 0x4001001c */
#define STM32_TIM1_CCER         (STM32_TIM1_BASE+STM32_ATIM_CCER_OFFSET)  /* 0x40010020 */
#define STM32_TIM1_CNT          (STM32_TIM1_BASE+STM32_ATIM_CNT_OFFSET)   /* 0x40010024 */
#define STM32_TIM1_PSC          (STM32_TIM1_BASE+STM32_ATIM_PSC_OFFSET)   /* 0x40010028 */
#define STM32_TIM1_ARR          (STM32_TIM1_BASE+STM32_ATIM_ARR_OFFSET)    /* 0x4001002c */
#define STM32_TIM1_RCR          (STM32_TIM1_BASE+STM32_ATIM_RCR_OFFSET)   /* 0x40010030 */
#define STM32_TIM1_CCR1         (STM32_TIM1_BASE+STM32_ATIM_CCR1_OFFSET)  /* 0x40010034 */
#define STM32_TIM1_CCR2         (STM32_TIM1_BASE+STM32_ATIM_CCR2_OFFSET)   /* 0x40010038 */
#define STM32_TIM1_CCR3         (STM32_TIM1_BASE+STM32_ATIM_CCR3_OFFSET)   /* 0x4001003c */
#define STM32_TIM1_CCR4         (STM32_TIM1_BASE+STM32_ATIM_CCR4_OFFSET)    /* 0x40010040 */
#define STM32_TIM1_BDTR         (STM32_TIM1_BASE+STM32_ATIM_BDTR_OFFSET)   /* 0x40010044 */
#define STM32_TIM1_DCR          (STM32_TIM1_BASE+STM32_ATIM_DCR_OFFSET)    /* 0x40010048 */
#define STM32_TIM1_DMAR         (STM32_TIM1_BASE+STM32_ATIM_DMAR_OFFSET)  /* 0x4001004c */
```

### 4.2 TIM2寄存器地址（通用定时器）

```c
/* TIM2寄存器地址定义 */
#define STM32_TIM2_CR1          (STM32_TIM2_BASE+STM32_GTIM_CR1_OFFSET)    /* 0x40000000 */
#define STM32_TIM2_CR2          (STM32_TIM2_BASE+STM32_GTIM_CR2_OFFSET)    /* 0x40000004 */
#define STM32_TIM2_SMCR         (STM32_TIM2_BASE+STM32_GTIM_SMCR_OFFSET)   /* 0x40000008 */
#define STM32_TIM2_DIER         (STM32_TIM2_BASE+STM32_GTIM_DIER_OFFSET)   /* 0x4000000c */
#define STM32_TIM2_SR           (STM32_TIM2_BASE+STM32_GTIM_SR_OFFSET)    /* 0x40000010 */
#define STM32_TIM2_EGR          (STM32_TIM2_BASE+STM32_GTIM_EGR_OFFSET)   /* 0x40000014 */
#define STM32_TIM2_CCMR1        (STM32_TIM2_BASE+STM32_GTIM_CCMR1_OFFSET) /* 0x40000018 */
#define STM32_TIM2_CCMR2        (STM32_TIM2_BASE+STM32_GTIM_CCMR2_OFFSET)  /* 0x4000001c */
#define STM32_TIM2_CCER         (STM32_TIM2_BASE+STM32_GTIM_CCER_OFFSET)  /* 0x40000020 */
#define STM32_TIM2_CNT          (STM32_TIM2_BASE+STM32_GTIM_CNT_OFFSET)   /* 0x40000024 (32-bit) */
#define STM32_TIM2_PSC          (STM32_TIM2_BASE+STM32_GTIM_PSC_OFFSET)   /* 0x40000028 */
#define STM32_TIM2_ARR          (STM32_TIM2_BASE+STM32_GTIM_ARR_OFFSET)   /* 0x4000002c (32-bit) */
#define STM32_TIM2_CCR1         (STM32_TIM2_BASE+STM32_GTIM_CCR1_OFFSET)  /* 0x40000034 (32-bit) */
#define STM32_TIM2_CCR2         (STM32_TIM2_BASE+STM32_GTIM_CCR2_OFFSET)  /* 0x40000038 (32-bit) */
#define STM32_TIM2_CCR3         (STM32_TIM2_BASE+STM32_GTIM_CCR3_OFFSET)  /* 0x4000003c (32-bit) */
#define STM32_TIM2_CCR4         (STM32_TIM2_BASE+STM32_GTIM_CCR4_OFFSET)  /* 0x40000040 (32-bit) */
#define STM32_TIM2_DCR          (STM32_TIM2_BASE+STM32_GTIM_DCR_OFFSET)    /* 0x40000048 */
#define STM32_TIM2_DMAR         (STM32_TIM2_BASE+STM32_GTIM_DMAR_OFFSET)  /* 0x4000004c */
#define STM32_TIM2_OR           (STM32_TIM2_BASE+STM32_GTIM_OR_OFFSET)    /* 0x40000050 */
```

### 4.3 TIM3寄存器地址（通用定时器）

```c
/* TIM3寄存器地址定义 */
#define STM32_TIM3_CR1          (STM32_TIM3_BASE+STM32_GTIM_CR1_OFFSET)    /* 0x40000400 */
#define STM32_TIM3_CR2          (STM32_TIM3_BASE+STM32_GTIM_CR2_OFFSET)    /* 0x40000404 */
#define STM32_TIM3_SMCR         (STM32_TIM3_BASE+STM32_GTIM_SMCR_OFFSET)  /* 0x40000408 */
#define STM32_TIM3_DIER         (STM32_TIM3_BASE+STM32_GTIM_DIER_OFFSET)  /* 0x4000040c */
#define STM32_TIM3_SR           (STM32_TIM3_BASE+STM32_GTIM_SR_OFFSET)    /* 0x40000410 */
#define STM32_TIM3_EGR          (STM32_TIM3_BASE+STM32_GTIM_EGR_OFFSET)   /* 0x40000414 */
#define STM32_TIM3_CCMR1        (STM32_TIM3_BASE+STM32_GTIM_CCMR1_OFFSET)/* 0x40000418 */
#define STM32_TIM3_CCMR2        (STM32_TIM3_BASE+STM32_GTIM_CCMR2_OFFSET)/* 0x4000041c */
#define STM32_TIM3_CCER         (STM32_TIM3_BASE+STM32_GTIM_CCER_OFFSET) /* 0x40000420 */
#define STM32_TIM3_CNT          (STM32_TIM3_BASE+STM32_GTIM_CNT_OFFSET)   /* 0x40000424 */
#define STM32_TIM3_PSC          (STM32_TIM3_BASE+STM32_GTIM_PSC_OFFSET)  /* 0x40000428 */
#define STM32_TIM3_ARR          (STM32_TIM3_BASE+STM32_GTIM_ARR_OFFSET)  /* 0x4000042c */
#define STM32_TIM3_CCR1         (STM32_TIM3_BASE+STM32_GTIM_CCR1_OFFSET) /* 0x40000434 */
#define STM32_TIM3_CCR2         (STM32_TIM3_BASE+STM32_GTIM_CCR2_OFFSET)  /* 0x40000438 */
#define STM32_TIM3_CCR3         (STM32_TIM3_BASE+STM32_GTIM_CCR3_OFFSET)  /* 0x4000043c */
#define STM32_TIM3_CCR4         (STM32_TIM3_BASE+STM32_GTIM_CCR4_OFFSET)  /* 0x40000440 */
#define STM32_TIM3_DCR          (STM32_TIM3_BASE+STM32_GTIM_DCR_OFFSET)   /* 0x40000448 */
#define STM32_TIM3_DMAR         (STM32_TIM3_BASE+STM32_GTIM_DMAR_OFFSET)  /* 0x4000044c */
```

### 4.4 TIM4寄存器地址（通用定时器）

```c
/* TIM4寄存器地址定义 */
#define STM32_TIM4_CR1          (STM32_TIM4_BASE+STM32_GTIM_CR1_OFFSET)    /* 0x40000800 */
#define STM32_TIM4_CR2          (STM32_TIM4_BASE+STM32_GTIM_CR2_OFFSET)    /* 0x40000804 */
#define STM32_TIM4_SMCR         (STM32_TIM4_BASE+STM32_GTIM_SMCR_OFFSET)  /* 0x40000808 */
#define STM32_TIM4_DIER         (STM32_TIM4_BASE+STM32_GTIM_DIER_OFFSET)  /* 0x4000080c */
#define STM32_TIM4_SR           (STM32_TIM4_BASE+STM32_GTIM_SR_OFFSET)    /* 0x40000810 */
#define STM32_TIM4_EGR          (STM32_TIM4_BASE+STM32_GTIM_EGR_OFFSET)  /* 0x40000814 */
#define STM32_TIM4_CCMR1        (STM32_TIM4_BASE+STM32_GTIM_CCMR1_OFFSET)/* 0x40000818 */
#define STM32_TIM4_CCMR2        (STM32_TIM4_BASE+STM32_GTIM_CCMR2_OFFSET)/* 0x4000081c */
#define STM32_TIM4_CCER         (STM32_TIM4_BASE+STM32_GTIM_CCER_OFFSET)  /* 0x40000820 */
#define STM32_TIM4_CNT          (STM32_TIM4_BASE+STM32_GTIM_CNT_OFFSET)   /* 0x40000824 */
#define STM32_TIM4_PSC          (STM32_TIM4_BASE+STM32_GTIM_PSC_OFFSET)   /* 0x40000828 */
#define STM32_TIM4_ARR          (STM32_TIM4_BASE+STM32_GTIM_ARR_OFFSET)   /* 0x4000082c */
#define STM32_TIM4_CCR1         (STM32_TIM4_BASE+STM32_GTIM_CCR1_OFFSET)  /* 0x40000834 */
#define STM32_TIM4_CCR2         (STM32_TIM4_BASE+STM32_GTIM_CCR2_OFFSET)  /* 0x40000838 */
#define STM32_TIM4_CCR3         (STM32_TIM4_BASE+STM32_GTIM_CCR3_OFFSET)  /* 0x4000083c */
#define STM32_TIM4_CCR4         (STM32_TIM4_BASE+STM32_GTIM_CCR4_OFFSET)  /* 0x40000840 */
#define STM32_TIM4_DCR          (STM32_TIM4_BASE+STM32_GTIM_DCR_OFFSET)   /* 0x40000848 */
#define STM32_TIM4_DMAR         (STM32_TIM4_BASE+STM32_GTIM_DMAR_OFFSET)  /* 0x4000084c */
```

### 4.5 TIM5寄存器地址（通用定时器）

```c
/* TIM5寄存器地址定义 */
#define STM32_TIM5_CR1          (STM32_TIM5_BASE+STM32_GTIM_CR1_OFFSET)    /* 0x40000c00 */
#define STM32_TIM5_CR2          (STM32_TIM5_BASE+STM32_GTIM_CR2_OFFSET)    /* 0x40000c04 */
#define STM32_TIM5_SMCR         (STM32_TIM5_BASE+STM32_GTIM_SMCR_OFFSET)  /* 0x40000c08 */
#define STM32_TIM5_DIER         (STM32_TIM5_BASE+STM32_GTIM_DIER_OFFSET)  /* 0x40000c0c */
#define STM32_TIM5_SR           (STM32_TIM5_BASE+STM32_GTIM_SR_OFFSET)    /* 0x40000c10 */
#define STM32_TIM5_EGR          (STM32_TIM5_BASE+STM32_GTIM_EGR_OFFSET)  /* 0x40000c14 */
#define STM32_TIM5_CCMR1        (STM32_TIM5_BASE+STM32_GTIM_CCMR1_OFFSET)/* 0x40000c18 */
#define STM32_TIM5_CCMR2        (STM32_TIM5_BASE+STM32_GTIM_CCMR2_OFFSET)/* 0x40000c1c */
#define STM32_TIM5_CCER         (STM32_TIM5_BASE+STM32_GTIM_CCER_OFFSET) /* 0x40000c20 */
#define STM32_TIM5_CNT          (STM32_TIM5_BASE+STM32_GTIM_CNT_OFFSET)  /* 0x40000c24 (32-bit) */
#define STM32_TIM5_PSC          (STM32_TIM5_BASE+STM32_GTIM_PSC_OFFSET)  /* 0x40000c28 */
#define STM32_TIM5_ARR          (STM32_TIM5_BASE+STM32_GTIM_ARR_OFFSET)   /* 0x40000c2c (32-bit) */
#define STM32_TIM5_CCR1         (STM32_TIM5_BASE+STM32_GTIM_CCR1_OFFSET) /* 0x40000c34 (32-bit) */
#define STM32_TIM5_CCR2         (STM32_TIM5_BASE+STM32_GTIM_CCR2_OFFSET) /* 0x40000c38 (32-bit) */
#define STM32_TIM5_CCR3         (STM32_TIM5_BASE+STM32_GTIM_CCR3_OFFSET) /* 0x40000c3c (32-bit) */
#define STM32_TIM5_CCR4         (STM32_TIM5_BASE+STM32_GTIM_CCR4_OFFSET) /* 0x40000c40 (32-bit) */
#define STM32_TIM5_DCR          (STM32_TIM5_BASE+STM32_GTIM_DCR_OFFSET)   /* 0x40000c48 */
#define STM32_TIM5_DMAR         (STM32_TIM5_BASE+STM32_GTIM_DMAR_OFFSET)  /* 0x40000c4c */
#define STM32_TIM5_OR           (STM32_TIM5_BASE+STM32_GTIM_OR_OFFSET)   /* 0x40000c50 */
```

### 4.6 TIM8寄存器地址（高级定时器）

```c
/* TIM8寄存器地址定义 */
#define STM32_TIM8_CR1          (STM32_TIM8_BASE+STM32_ATIM_CR1_OFFSET)    /* 0x40010400 */
#define STM32_TIM8_CR2          (STM32_TIM8_BASE+STM32_ATIM_CR2_OFFSET)    /* 0x40010404 */
#define STM32_TIM8_SMCR         (STM32_TIM8_BASE+STM32_ATIM_SMCR_OFFSET)  /* 0x40010408 */
#define STM32_TIM8_DIER         (STM32_TIM8_BASE+STM32_ATIM_DIER_OFFSET)  /* 0x4001040c */
#define STM32_TIM8_SR           (STM32_TIM8_BASE+STM32_ATIM_SR_OFFSET)    /* 0x40010410 */
#define STM32_TIM8_EGR          (STM32_TIM8_BASE+STM32_ATIM_EGR_OFFSET)   /* 0x40010414 */
#define STM32_TIM8_CCMR1        (STM32_TIM8_BASE+STM32_ATIM_CCMR1_OFFSET) /* 0x40010418 */
#define STM32_TIM8_CCMR2        (STM32_TIM8_BASE+STM32_ATIM_CCMR2_OFFSET)  /* 0x4001041c */
#define STM32_TIM8_CCER         (STM32_TIM8_BASE+STM32_ATIM_CCER_OFFSET)  /* 0x40010420 */
#define STM32_TIM8_CNT          (STM32_TIM8_BASE+STM32_ATIM_CNT_OFFSET)   /* 0x40010424 */
#define STM32_TIM8_PSC          (STM32_TIM8_BASE+STM32_ATIM_PSC_OFFSET)   /* 0x40010428 */
#define STM32_TIM8_ARR          (STM32_TIM8_BASE+STM32_ATIM_ARR_OFFSET)    /* 0x4001042c */
#define STM32_TIM8_RCR          (STM32_TIM8_BASE+STM32_ATIM_RCR_OFFSET)   /* 0x40010430 */
#define STM32_TIM8_CCR1         (STM32_TIM8_BASE+STM32_ATIM_CCR1_OFFSET)  /* 0x40010434 */
#define STM32_TIM8_CCR2         (STM32_TIM8_BASE+STM32_ATIM_CCR2_OFFSET)   /* 0x40010438 */
#define STM32_TIM8_CCR3         (STM32_TIM8_BASE+STM32_ATIM_CCR3_OFFSET)   /* 0x4001043c */
#define STM32_TIM8_CCR4         (STM32_TIM8_BASE+STM32_ATIM_CCR4_OFFSET)   /* 0x40010440 */
#define STM32_TIM8_BDTR         (STM32_TIM8_BASE+STM32_ATIM_BDTR_OFFSET)  /* 0x40010444 */
#define STM32_TIM8_DCR          (STM32_TIM8_BASE+STM32_ATIM_DCR_OFFSET)   /* 0x40010448 */
#define STM32_TIM8_DMAR         (STM32_TIM8_BASE+STM32_ATIM_DMAR_OFFSET)  /* 0x4001044c */
```

### 4.7 TIM6寄存器地址（基本定时器）

```c
/* TIM6寄存器地址定义 */
#define STM32_TIM6_CR1          (STM32_TIM6_BASE+STM32_BTIM_CR1_OFFSET)    /* 0x40001000 */
#define STM32_TIM6_CR2          (STM32_TIM6_BASE+STM32_BTIM_CR2_OFFSET)    /* 0x40001004 */
#define STM32_TIM6_DIER         (STM32_TIM6_BASE+STM32_BTIM_DIER_OFFSET)  /* 0x4000100c */
#define STM32_TIM6_SR           (STM32_TIM6_BASE+STM32_BTIM_SR_OFFSET)    /* 0x40001010 */
#define STM32_TIM6_EGR          (STM32_TIM6_BASE+STM32_BTIM_EGR_OFFSET)   /* 0x40001014 */
#define STM32_TIM6_CNT          (STM32_TIM6_BASE+STM32_BTIM_CNT_OFFSET)   /* 0x40001024 */
#define STM32_TIM6_PSC          (STM32_TIM6_BASE+STM32_BTIM_PSC_OFFSET)   /* 0x40001028 */
#define STM32_TIM6_ARR          (STM32_TIM6_BASE+STM32_BTIM_ARR_OFFSET)    /* 0x4000102c */
```

### 4.8 寄存器地址汇总表

| 定时器 | 基地址 | CR1 | CR2 | DIER | SR | CNT | PSC | ARR | CCR1 | CCR2 | CCR3 | CCR4 |
|--------|--------|-----|-----|------|----|----|----|----|------|------|------|------|
| TIM1   | 0x40010000 | 0x40010000 | 0x40010004 | 0x4001000c | 0x40010010 | 0x40010024 | 0x40010028 | 0x4001002c | 0x40010034 | 0x40010038 | 0x4001003c | 0x40010040 |
| TIM2   | 0x40000000 | 0x40000000 | 0x40000004 | 0x4000000c | 0x40000010 | 0x40000024 | 0x40000028 | 0x4000002c | 0x40000034 | 0x40000038 | 0x4000003c | 0x40000040 |
| TIM3   | 0x40000400 | 0x40000400 | 0x40000404 | 0x4000040c | 0x40000410 | 0x40000424 | 0x40000428 | 0x4000042c | 0x40000434 | 0x40000438 | 0x4000043c | 0x40000440 |
| TIM4   | 0x40000800 | 0x40000800 | 0x40000804 | 0x4000080c | 0x40000810 | 0x40000824 | 0x40000828 | 0x4000082c | 0x40000834 | 0x40000838 | 0x4000083c | 0x40000840 |
| TIM5   | 0x40000c00 | 0x40000c00 | 0x40000c04 | 0x40000c0c | 0x40000c10 | 0x40000c24 | 0x40000c28 | 0x40000c2c | 0x40000c34 | 0x40000c38 | 0x40000c3c | 0x40000c40 |
| TIM6   | 0x40001000 | 0x40001000 | 0x40001004 | 0x4000100c | 0x40001010 | 0x40001024 | 0x40001028 | 0x4000102c | - | - | - | - |
| TIM7   | 0x40001400 | 0x40001400 | 0x40001404 | 0x4000140c | 0x40001410 | 0x40001424 | 0x40001428 | 0x4000142c | - | - | - | - |
| TIM8   | 0x40010400 | 0x40010400 | 0x40010404 | 0x4001040c | 0x40010410 | 0x40010424 | 0x40010428 | 0x4001042c | 0x40010434 | 0x40010438 | 0x4001043c | 0x40010440 |

---

## 高级定时器寄存器

### 5.1 控制寄存器CR1

**地址**: `TIMx_BASE + 0x0000`

**功能**: 控制定时器基本功能

**主要位域**:
- Bit 0 (CEN): 计数器使能
- Bit 1 (UDIS): 更新禁用
- Bit 2 (URS): 更新请求源选择
- Bit 3 (OPM): 单脉冲模式
- Bit 4 (DIR): 计数方向（向上/向下）
- Bit 7 (ARPE): 自动重装载预装载使能
- Bit 8-9 (CKD): 时钟分频

### 5.2 控制寄存器CR2

**地址**: `TIMx_BASE + 0x0004`

**功能**: 控制定时器高级功能

**主要位域**:
- Bit 0 (CCPC): 捕获/比较预装载控制
- Bit 4-6 (MMS): 主模式选择
- Bit 7 (TI1S): TI1选择
- Bit 8-14 (OISx): 输出空闲状态

### 5.3 死区和制动寄存器BDTR

**地址**: `TIMx_BASE + 0x0044` (仅高级定时器)

**功能**: 配置死区时间和制动功能

**主要位域**:
- Bit 0-7 (DTG): 死区发生器设置
- Bit 8-9 (LOCK): 锁定配置
- Bit 10 (OSSI): 空闲模式下的关闭状态选择
- Bit 11 (OSSR): 运行模式下的关闭状态选择
- Bit 12 (BKE): 制动使能
- Bit 13 (BKP): 制动极性
- Bit 14 (AOE): 自动输出使能
- Bit 15 (MOE): 主输出使能

---

## 通用定时器寄存器

### 6.1 捕获/比较模式寄存器CCMR1/CCMR2

**地址**:
- CCMR1: `TIMx_BASE + 0x0018`
- CCMR2: `TIMx_BASE + 0x001c` (仅TIM2-5)

**功能**: 配置捕获/比较通道模式

**输出比较模式位域**:
- Bit 0-1 (CCxS): 通道方向（输出/输入）
- Bit 2 (OCxFE): 快速使能
- Bit 3 (OCxPE): 预装载使能
- Bit 4-6 (OCxM): 输出比较模式
- Bit 7 (OCxCE): 输出比较清零使能

**输入捕获模式位域**:
- Bit 0-1 (CCxS): 通道方向
- Bit 2-3 (ICxPSC): 输入捕获预分频器
- Bit 4-7 (ICxF): 输入捕获滤波器

### 6.2 捕获/比较使能寄存器CCER

**地址**: `TIMx_BASE + 0x0020`

**功能**: 使能/禁用捕获比较通道

**主要位域**:
- Bit 0 (CC1E): 通道1输出使能
- Bit 1 (CC1P): 通道1输出极性
- Bit 2 (CC1NE): 通道1互补输出使能（仅高级定时器）
- Bit 3 (CC1NP): 通道1互补输出极性
- Bit 4-7: 通道2配置
- Bit 8-11: 通道3配置
- Bit 12-15: 通道4配置

### 6.3 捕获/比较寄存器CCR1-CCR4

**地址**:
- CCR1: `TIMx_BASE + 0x0034`
- CCR2: `TIMx_BASE + 0x0038`
- CCR3: `TIMx_BASE + 0x003c`
- CCR4: `TIMx_BASE + 0x0040`

**功能**:
- 输出比较模式: 存储比较值
- 输入捕获模式: 存储捕获值

**数据宽度**:
- TIM2/TIM5: 32位
- 其他定时器: 16位

---

## 基本定时器寄存器

### 7.1 基本定时器特点

基本定时器（TIM6, TIM7）寄存器较少，主要功能：

1. **定时功能**: 通过CNT计数到ARR产生中断
2. **DAC触发**: 可以作为DAC转换的触发源
3. **主模式输出**: 可以触发其他定时器

### 7.2 寄存器说明

基本定时器寄存器与高级/通用定时器类似，但缺少：
- 捕获/比较相关寄存器（CCMR, CCER, CCR）
- 从模式控制寄存器（SMCR）
- 控制寄存器2（CR2）的部分功能

---

## SysTick系统定时器寄存器

### 8.1 SysTick概述

SysTick（System Tick Timer）是ARM Cortex-M内核提供的系统定时器，位于NVIC（Nested Vectored Interrupt Controller，嵌套向量中断控制器）中。与STM32外设定时器（TIM）不同，SysTick是内核级定时器，主要用于：

1. **系统滴答（System Tick）**: 提供操作系统的时钟基准
2. **任务调度**: 为实时操作系统提供周期性中断
3. **延时功能**: 提供精确的延时计数

### 8.2 SysTick基地址

SysTick位于ARM Cortex-M内核的NVIC中，基地址固定：

```c
/* NVIC基地址（ARM Cortex-M标准地址） */
#define ARMV7M_NVIC_BASE                0xe000e000

/* SysTick寄存器偏移地址 */
#define NVIC_SYSTICK_CTRL_OFFSET        0x0010  /* SysTick控制寄存器 */
#define NVIC_SYSTICK_RELOAD_OFFSET      0x0014  /* SysTick重装载寄存器 */
#define NVIC_SYSTICK_CURRENT_OFFSET     0x0018  /* SysTick当前值寄存器 */
#define NVIC_SYSTICK_CALIB_OFFSET       0x001c  /* SysTick校准值寄存器 */
```

**定义位置**: `platforms/nuttx/NuttX/nuttx/arch/arm/src/armv7-m/nvic.h`

### 8.3 SysTick寄存器完整地址

```c
/* SysTick寄存器地址定义 */
#define NVIC_SYSTICK_CTRL     (ARMV7M_NVIC_BASE + NVIC_SYSTICK_CTRL_OFFSET)      /* 0xE000E010 */
#define NVIC_SYSTICK_RELOAD   (ARMV7M_NVIC_BASE + NVIC_SYSTICK_RELOAD_OFFSET)    /* 0xE000E014 */
#define NVIC_SYSTICK_CURRENT  (ARMV7M_NVIC_BASE + NVIC_SYSTICK_CURRENT_OFFSET)   /* 0xE000E018 */
#define NVIC_SYSTICK_CALIB    (ARMV7M_NVIC_BASE + NVIC_SYSTICK_CALIB_OFFSET)    /* 0xE000E01C */
```

### 8.4 SysTick寄存器功能说明

#### 8.4.1 SysTick控制和状态寄存器（SYSTICK_CTRL）

**地址**: `0xE000E010`

**功能**: 控制SysTick的工作模式和状态

**主要位域**:
- **Bit 0 (ENABLE)**: 使能SysTick计数器
  - `0`: 禁用
  - `1`: 使能
- **Bit 1 (TICKINT)**: SysTick异常请求使能
  - `0`: 计数到0时不产生异常
  - `1`: 计数到0时产生SysTick异常
- **Bit 2 (CLKSOURCE)**: 时钟源选择
  - `0`: 使用外部参考时钟（HCLK/8，如果实现）
  - `1`: 使用处理器时钟（HCLK）
- **Bit 16 (COUNTFLAG)**: 计数标志（只读）
  - `0`: 未计数到0
  - `1`: 自上次读取后已计数到0

**位域定义**:
```c
#define NVIC_SYSTICK_CTRL_ENABLE        (1 << 0)  /* Bit 0:  Enable */
#define NVIC_SYSTICK_CTRL_TICKINT       (1 << 1)  /* Bit 1:  Tick interrupt */
#define NVIC_SYSTICK_CTRL_CLKSOURCE     (1 << 2)  /* Bit 2:  Clock source */
#define NVIC_SYSTICK_CTRL_COUNTFLAG     (1 << 16) /* Bit 16: Count Flag */
```

#### 8.4.2 SysTick重装载值寄存器（SYSTICK_RELOAD）

**地址**: `0xE000E014`

**功能**: 设置SysTick计数器的重装载值

**数据宽度**: 24位（Bits 0-23）

**说明**:
- 当计数器计数到0时，自动从RELOAD寄存器重新加载值
- 重装载值 = 期望的计数值 - 1
- 例如：要产生100Hz中断（10ms），如果HCLK=168MHz，则RELOAD = (168000000/100) - 1 = 1679999

**位域定义**:
```c
#define NVIC_SYSTICK_RELOAD_SHIFT       0         /* Bits 23-0: Timer reload value */
#define NVIC_SYSTICK_RELOAD_MASK        (0x00ffffff << NVIC_SYSTICK_RELOAD_SHIFT)
```

#### 8.4.3 SysTick当前值寄存器（SYSTICK_CURRENT）

**地址**: `0xE000E018`

**功能**: 读取SysTick计数器的当前值

**数据宽度**: 24位（Bits 0-23）

**说明**:
- 读取当前计数值
- 写入任何值会清除寄存器（包括COUNTFLAG）
- 计数器向下计数，从RELOAD值到0

**位域定义**:
```c
#define NVIC_SYSTICK_CURRENT_SHIFT      0         /* Bits 23-0: Timer current value */
#define NVIC_SYSTICK_CURRENT_MASK       (0x00ffffff << NVIC_SYSTICK_CURRENT_SHIFT)
```

#### 8.4.4 SysTick校准值寄存器（SYSTICK_CALIB）

**地址**: `0xE000E01C`

**功能**: 提供10ms定时基准的校准值（只读）

**主要位域**:
- **Bit 0-23 (TENMS)**: 10ms定时所需的计数值
- **Bit 30 (SKEW)**: 校准值精度指示
  - `0`: 校准值精确
  - `1`: 校准值不精确
- **Bit 31 (NOREF)**: 外部参考时钟指示
  - `0`: 存在外部参考时钟
  - `1`: 不存在外部参考时钟

**位域定义**:
```c
#define NVIC_SYSTICK_CALIB_TENMS_SHIFT  0         /* Bits 23-0: Calibration value */
#define NVIC_SYSTICK_CALIB_TENMS_MASK   (0x00ffffff << NVIC_SYSTICK_CALIB_TENMS_SHIFT)
#define NVIC_SYSTICK_CALIB_SKEW         (1 << 30) /* Bit 30: Calibration value inexact */
#define NVIC_SYSTICK_CALIB_NOREF        (1 << 31) /* Bit 31: No external reference clock */
```

### 8.5 SysTick寄存器地址汇总表

| 寄存器 | 地址 | 功能 | 宽度 |
|--------|------|------|------|
| SYSTICK_CTRL | 0xE000E010 | 控制和状态寄存器 | 32位 |
| SYSTICK_RELOAD | 0xE000E014 | 重装载值寄存器 | 24位 |
| SYSTICK_CURRENT | 0xE000E018 | 当前值寄存器 | 24位 |
| SYSTICK_CALIB | 0xE000E01C | 校准值寄存器 | 32位 |

### 8.6 SysTick初始化示例

在PX4中，SysTick的初始化代码位于：
- `platforms/nuttx/NuttX/nuttx/arch/arm/src/stm32/stm32_timerisr.c`

```c
void up_timer_initialize(void)
{
    uint32_t regval;

    /* 计算重装载值 */
    /* SYSTICK_RELOAD = (HCLK_FREQUENCY / CLK_TCK) - 1 */
    /* 例如：168MHz / 100Hz = 1680000，重装载值 = 1680000 - 1 */
    #define SYSTICK_RELOAD ((STM32_HCLK_FREQUENCY / CLK_TCK) - 1)

    /* 配置SysTick中断优先级 */
    regval = getreg32(ARMV7M_SYSCON_SHPR3);
    regval &= ~SYSCON_SHPR3_PRI_15_MASK;
    regval |= (NVIC_SYSH_PRIORITY_DEFAULT << SYSCON_SHPR3_PRI_15_SHIFT);
    putreg32(regval, ARMV7M_SYSCON_SHPR3);

    /* 配置重装载值 */
    putreg32(SYSTICK_RELOAD, NVIC_SYSTICK_RELOAD);

    /* 清除当前值 */
    putreg32(0, NVIC_SYSTICK_CURRENT);

    /* 使能SysTick中断
     * - CLKSOURCE: 使用处理器时钟（HCLK）
     * - TICKINT: 使能中断
     * - ENABLE: 使能计数器
     */
    regval = (NVIC_SYSTICK_CTRL_TICKINT |
              NVIC_SYSTICK_CTRL_ENABLE |
              NVIC_SYSTICK_CTRL_CLKSOURCE);
    putreg32(regval, NVIC_SYSTICK_CTRL);

    /* 使能SysTick中断 */
    up_enable_irq(STM32_IRQ_SYSTICK);
}
```

### 8.7 SysTick中断处理

```c
/* SysTick中断处理函数 */
void stm32_timerisr(int irq, void *context, void *arg)
{
    /* 处理系统滴答 */
    nxsched_process_timer();

    /* COUNTFLAG标志会在读取SYSTICK_CTRL时自动清除 */
    /* 或者写入SYSTICK_CURRENT也会清除标志 */
}
```

---

## 寄存器访问示例

### 9.1 使用NuttX寄存器访问函数

```c
#include <nuttx/arch.h>
#include <arch/board/board.h>

/* 读取TIM1控制寄存器1 */
uint32_t cr1 = getreg32(STM32_TIM1_CR1);

/* 写入TIM2预分频器 */
putreg32(1000, STM32_TIM2_PSC);

/* 写入TIM3自动重装载寄存器 */
putreg32(50000, STM32_TIM3_ARR);

/* 写入TIM4捕获比较寄存器1 */
putreg32(25000, STM32_TIM4_CCR1);

/* 修改TIM5控制寄存器1的使能位 */
modifyreg32(STM32_TIM5_CR1, 0, GTIM_CR1_CEN);
```

### 9.2 配置PWM输出示例

```c
/* 配置TIM3通道1为PWM输出 */

/* 1. 使能定时器时钟 */
modifyreg32(STM32_RCC_APB1ENR, 0, RCC_APB1ENR_TIM3EN);

/* 2. 配置预分频器和自动重装载值 */
putreg32(84 - 1, STM32_TIM3_PSC);      /* 84MHz / 84 = 1MHz */
putreg32(1000 - 1, STM32_TIM3_ARR);    /* 1MHz / 1000 = 1kHz PWM频率 */

/* 3. 配置通道1为PWM模式 */
uint32_t ccmr1 = getreg32(STM32_TIM3_CCMR1);
ccmr1 &= ~GTIM_CCMR1_CC1S_MASK;
ccmr1 |= (GTIM_CCMR_CCS_CCOUT << GTIM_CCMR1_CC1S_SHIFT);
ccmr1 |= (GTIM_CCMR_MODE_PWM1 << GTIM_CCMR1_OC1M_SHIFT);
ccmr1 |= GTIM_CCMR1_OC1PE;  /* 预装载使能 */
putreg32(ccmr1, STM32_TIM3_CCMR1);

/* 4. 设置PWM占空比（50%） */
putreg32(500, STM32_TIM3_CCR1);

/* 5. 使能通道1输出 */
modifyreg32(STM32_TIM3_CCER, 0, GTIM_CCER_CC1E);

/* 6. 使能定时器 */
modifyreg32(STM32_TIM3_CR1, 0, GTIM_CR1_CEN);
```

### 9.3 配置输入捕获示例

```c
/* 配置TIM2通道1为输入捕获 */

/* 1. 使能定时器时钟 */
modifyreg32(STM32_RCC_APB1ENR, 0, RCC_APB1ENR_TIM2EN);

/* 2. 配置预分频器 */
putreg32(84 - 1, STM32_TIM2_PSC);

/* 3. 配置通道1为输入捕获模式 */
uint32_t ccmr1 = getreg32(STM32_TIM2_CCMR1);
ccmr1 &= ~GTIM_CCMR1_CC1S_MASK;
ccmr1 |= (GTIM_CCMR_CCS_CCIN1 << GTIM_CCMR1_CC1S_SHIFT);
ccmr1 |= (GTIM_CCMR_ICPSC_NOPSC << GTIM_CCMR1_IC1PSC_SHIFT);
ccmr1 |= (GTIM_CCMR_ICF_NOFILT << GTIM_CCMR1_IC1F_SHIFT);
putreg32(ccmr1, STM32_TIM2_CCMR1);

/* 4. 配置捕获边沿（上升沿） */
modifyreg32(STM32_TIM2_CCER, GTIM_CCER_CC1P, 0);

/* 5. 使能捕获 */
modifyreg32(STM32_TIM2_CCER, 0, GTIM_CCER_CC1E);

/* 6. 使能捕获中断 */
modifyreg32(STM32_TIM2_DIER, 0, GTIM_DIER_CC1IE);

/* 7. 使能定时器 */
modifyreg32(STM32_TIM2_CR1, 0, GTIM_CR1_CEN);
```

---

## PX4中的定时器使用

### 10.1 PX4定时器应用场景

1. **PWM输出**: 电机控制、舵机控制
   - 使用TIM1, TIM2, TIM3, TIM4等
   - 通过io_timer模块管理

2. **输入捕获**: PWM输入、频率测量
   - 使用TIM2, TIM3, TIM4, TIM5等
   - 通过pwm_input驱动使用

3. **系统定时**: 系统滴答、任务调度
   - 使用SysTick（内核定时器）
   - 位于NVIC中，地址0xE000E000+

### 10.2 PX4定时器寄存器访问

PX4通过`timer_registers.h`头文件提供定时器寄存器定义：

```c
/* 使用示例 */
#define INPUT_TIMER 3
#include "timer_registers.h"

/* 此时定义了：
 * TIMER_BASE: STM32_TIM3_BASE
 * TIMER_CLOCK_POWER_REG: STM32_RCC_APB1ENR
 * TIMER_CLOCK_POWER_BIT: RCC_APB1ENR_TIM3EN
 * TIMER_IRQ_REG: STM32_IRQ_TIM3
 * TIMER_CLOCK: STM32_APB1_TIM3_CLKIN
 */
```

### 10.3 定时器时钟配置

#### APB1定时器（TIM2-TIM7, TIM12-TIM14）

```c
/* 使能TIM2时钟 */
modifyreg32(STM32_RCC_APB1ENR, 0, RCC_APB1ENR_TIM2EN);

/* 使能TIM3时钟 */
modifyreg32(STM32_RCC_APB1ENR, 0, RCC_APB1ENR_TIM3EN);
```

#### APB2定时器（TIM1, TIM8, TIM9-TIM11）

```c
/* 使能TIM1时钟 */
modifyreg32(STM32_RCC_APB2ENR, 0, RCC_APB2ENR_TIM1EN);

/* 使能TIM8时钟 */
modifyreg32(STM32_RCC_APB2ENR, 0, RCC_APB2ENR_TIM8EN);
```

### 10.4 定时器中断配置

```c
/* 配置TIM3中断 */
irq_attach(STM32_IRQ_TIM3, tim3_handler, NULL);
up_enable_irq(STM32_IRQ_TIM3);

/* 在中断处理函数中清除标志 */
void tim3_handler(int irq, void *context, void *arg)
{
    uint32_t sr = getreg32(STM32_TIM3_SR);

    if (sr & GTIM_SR_UIF) {
        /* 处理更新中断 */
        modifyreg32(STM32_TIM3_SR, GTIM_SR_UIF, 0);
    }

    if (sr & GTIM_SR_CC1IF) {
        /* 处理捕获比较1中断 */
        uint32_t ccr1 = getreg32(STM32_TIM3_CCR1);
        modifyreg32(STM32_TIM3_SR, GTIM_SR_CC1IF, 0);
    }
}
```

---

## SysTick与TIM定时器的区别

### 11.1 位置和架构

| 特性 | SysTick | TIM定时器 |
|------|---------|-----------|
| **位置** | ARM Cortex-M内核（NVIC） | STM32外设 |
| **基地址** | 0xE000E000 | 0x40000000+ |
| **类型** | 内核定时器 | 外设定时器 |
| **时钟源** | 处理器时钟（HCLK）或HCLK/8 | APB总线时钟 |
| **寄存器数量** | 4个 | 10-20个 |

### 11.2 功能对比

| 功能 | SysTick | TIM定时器 |
|------|---------|-----------|
| **系统滴答** | ✅ 主要用途 | ❌ 不适用 |
| **PWM输出** | ❌ 不支持 | ✅ 支持 |
| **输入捕获** | ❌ 不支持 | ✅ 支持 |
| **输出比较** | ❌ 不支持 | ✅ 支持 |
| **编码器模式** | ❌ 不支持 | ✅ 支持 |
| **死区控制** | ❌ 不支持 | ✅ 高级定时器支持 |

### 11.3 使用场景

**SysTick适用于**:
- 操作系统时钟基准
- 任务调度定时
- 系统延时
- 时间戳生成

**TIM定时器适用于**:
- PWM信号生成（电机、舵机）
- 输入捕获（频率测量、PWM输入）
- 编码器接口
- DAC触发
- 外部事件计数

### 11.4 寄存器访问对比

```c
/* SysTick寄存器访问 */
uint32_t ctrl = getreg32(NVIC_SYSTICK_CTRL);        /* 0xE000E010 */
uint32_t reload = getreg32(NVIC_SYSTICK_RELOAD);   /* 0xE000E014 */
uint32_t current = getreg32(NVIC_SYSTICK_CURRENT); /* 0xE000E018 */

/* TIM定时器寄存器访问 */
uint32_t cr1 = getreg32(STM32_TIM1_CR1);           /* 0x40010000 */
uint32_t cnt = getreg32(STM32_TIM1_CNT);           /* 0x40010024 */
uint32_t arr = getreg32(STM32_TIM1_ARR);           /* 0x4001002c */
```

### 11.5 中断向量

- **SysTick**: 使用系统异常向量（Exception #15），中断号由内核定义
- **TIM定时器**: 使用外设中断向量，如`STM32_IRQ_TIM1`, `STM32_IRQ_TIM2`等

---

## 总结

### 关键要点

1. **基地址规律**:
   - APB1定时器从0x40000000开始，间隔0x400
   - APB2定时器从0x40010000开始

2. **寄存器偏移**:
   - 相同功能的寄存器在不同定时器中使用相同的偏移地址
   - 基地址 + 偏移 = 完整寄存器地址

3. **寄存器访问**:
   - 使用NuttX提供的`getreg32()`、`putreg32()`、`modifyreg32()`函数
   - 注意寄存器宽度（16位/32位）

4. **定时器选择**:
   - PWM输出：使用通用或高级定时器（TIM）
   - 输入捕获：使用通用定时器（TIM）
   - 简单定时：使用基本定时器（TIM6/TIM7）
   - 系统滴答：使用SysTick（内核定时器）

5. **SysTick特点**:
   - 位于NVIC（0xE000E000），是ARM Cortex-M内核定时器
   - 主要用于操作系统时钟基准和任务调度
   - 寄存器数量少（4个），功能简单但重要
   - 与TIM定时器互补，各司其职

### 参考资料

- STM32参考手册：定时器章节
- PX4源码：`platforms/nuttx/NuttX/nuttx/arch/arm/src/stm32/hardware/`
- NuttX文档：寄存器访问接口

---

**文档结束**

