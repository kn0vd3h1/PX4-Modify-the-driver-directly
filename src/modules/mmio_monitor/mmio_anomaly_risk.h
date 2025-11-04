#ifndef __MMIO_ANOMALY_RISK_H
#define __MMIO_ANOMALY_RISK_H

#include <stdint.h>
#include <stdbool.h>
#include "mmio_log.h"

#define MMIO_FEATURE_DIM 4
#define MMIO_ANOMALY_ALPHA 0.01f
#define MMIO_HIGH_RISK_THRESHOLD 3.0f
#define MMIO_LOW_RISK_THRESHOLD 6.0f
#define MMIO_MAX_REGS 256
#define MMIO_LOW_RISK_SKIP 4  // 低风险寄存器每4次访问更新一次

// 高风险寄存器表（示例，可根据应用修改）
#define NUM_HIGH_RISK 3
extern const uint32_t high_risk_regs[NUM_HIGH_RISK];

typedef enum {REG_LOW_RISK=0, REG_HIGH_RISK} reg_risk_t;

typedef struct {
    uint32_t addr;
    float mean[MMIO_FEATURE_DIM];
    float var[MMIO_FEATURE_DIM];
    bool initialized;
    reg_risk_t risk;
    uint32_t access_count; // 用于稀疏更新
} mmio_reg_state_risk_t;

typedef struct {
    uint32_t last_timestamp_us;
    mmio_reg_state_risk_t regs[MMIO_MAX_REGS];
    int reg_count;
} mmio_anomaly_risk_state_t;

typedef struct {
    uint32_t addr;
    uint8_t type;
    uint8_t size;
    uint32_t interval_us;
} mmio_feature_risk_t;

void mmio_anomaly_risk_init(mmio_anomaly_risk_state_t *state);

// 特征提取
void mmio_anomaly_risk_extract_feature(mmio_anomaly_risk_state_t *state,
                                      const mmio_log_entry_t *entry,
                                      mmio_feature_risk_t *feat);

// 获取寄存器状态
mmio_reg_state_risk_t *mmio_anomaly_risk_get_reg(mmio_anomaly_risk_state_t *state, uint32_t addr, reg_risk_t risk);

// Mahalanobis 距离
float mmio_anomaly_risk_mahalanobis(mmio_reg_state_risk_t *reg, const mmio_feature_risk_t *feat);

// EMA 更新
void mmio_anomaly_risk_update(mmio_reg_state_risk_t *reg, const mmio_feature_risk_t *feat);

#endif
