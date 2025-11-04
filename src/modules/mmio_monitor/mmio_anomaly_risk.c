#include "mmio_anomaly_risk.h"
#include <math.h>
#include <string.h>
#include <stdio.h>

// 示例高风险寄存器表，可根据应用修改
const uint32_t high_risk_regs[NUM_HIGH_RISK] = {
    0x40000000, 0x40001000, 0x40002000
};

void mmio_anomaly_risk_init(mmio_anomaly_risk_state_t *state)
{
    state->last_timestamp_us = 0;
    state->reg_count = 0;
    for (int i=0;i<MMIO_MAX_REGS;i++){
        state->regs[i].addr = 0;
        state->regs[i].initialized = false;
        state->regs[i].risk = REG_LOW_RISK;
        state->regs[i].access_count = 0;
        memset(state->regs[i].mean,0,sizeof(state->regs[i].mean));
        for(int j=0;j<MMIO_FEATURE_DIM;j++)
            state->regs[i].var[j]=1.0f;
    }
}

// 提取特征
void mmio_anomaly_risk_extract_feature(mmio_anomaly_risk_state_t *state,
                                      const mmio_log_entry_t *entry,
                                      mmio_feature_risk_t *feat)
{
    feat->addr = entry->addr;
    feat->type = (entry->type == MMIO_READ)?0:1;
    feat->size = entry->size;
    if(state->last_timestamp_us==0)
        feat->interval_us = 0;
    else
        feat->interval_us = (uint32_t)(entry->timestamp - state->last_timestamp_us);

    state->last_timestamp_us = entry->timestamp;
}

// 获取寄存器状态
mmio_reg_state_risk_t *mmio_anomaly_risk_get_reg(mmio_anomaly_risk_state_t *state, uint32_t addr, reg_risk_t risk)
{
    for(int i=0;i<state->reg_count;i++){
        if(state->regs[i].addr==addr) return &state->regs[i];
    }
    if(state->reg_count<MMIO_MAX_REGS){
        mmio_reg_state_risk_t *reg = &state->regs[state->reg_count++];
        reg->addr = addr;
        reg->risk = risk;
        reg->initialized = false;
        reg->access_count = 0;
        memset(reg->mean,0,sizeof(reg->mean));
        for(int j=0;j<MMIO_FEATURE_DIM;j++) reg->var[j]=1.0f;
        return reg;
    }
    return NULL;
}

// Mahalanobis 距离
float mmio_anomaly_risk_mahalanobis(mmio_reg_state_risk_t *reg, const mmio_feature_risk_t *feat)
{
    float dist=0.0f;
    for(int i=0;i<MMIO_FEATURE_DIM;i++){
        float x;
        switch(i){
            case 0: x=(float)feat->addr;break;
            case 1: x=(float)feat->type;break;
            case 2: x=(float)feat->size;break;
            case 3: x=(float)feat->interval_us;break;
            default: x=0.0f;break;
        }
        float diff = x - reg->mean[i];
        dist += diff*diff/reg->var[i];
    }
    return sqrtf(dist);
}

// EMA 更新
void mmio_anomaly_risk_update(mmio_reg_state_risk_t *reg, const mmio_feature_risk_t *feat)
{
    // 稀疏更新低风险寄存器
    if(reg->risk==REG_LOW_RISK){
        reg->access_count++;
        if(reg->access_count<MMIO_LOW_RISK_SKIP) return;
        reg->access_count=0;
    }

    float alpha = MMIO_ANOMALY_ALPHA;
    for(int i=0;i<MMIO_FEATURE_DIM;i++){
        float x;
        switch(i){
            case 0:x=(float)feat->addr;break;
            case 1:x=(float)feat->type;break;
            case 2:x=(float)feat->size;break;
            case 3:x=(float)feat->interval_us;break;
            default:x=0.0f;break;
        }
        if(!reg->initialized){
            reg->mean[i]=x;
            reg->var[i]=1.0f;
        }else{
            float diff=x - reg->mean[i];
            reg->mean[i]+=alpha*diff;
            reg->var[i]=(1-alpha)*reg->var[i]+alpha*diff*diff;
        }
    }
    reg->initialized=true;
}
