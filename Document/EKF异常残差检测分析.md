# EKF异常残差检测分析

## 1. 概述

EKF（扩展卡尔曼滤波器）在PX4中用于融合多种传感器数据，估计飞行器的状态（位置、速度、姿态等）。异常残差检测（Innovation Consistency Check）是EKF的核心机制之一，用于识别和拒绝异常测量值，确保滤波器稳定性和估计精度。

## 2. 基本概念

### 2.1 创新值（Innovation）

创新值是测量值与预测值之间的差值：

```
innovation = z_measured - z_predicted
```

其中：
- `z_measured`: 传感器测量值
- `z_predicted`: 基于EKF状态估计的预测值

### 2.2 创新协方差（Innovation Variance）

创新协方差表示创新值的不确定性，计算公式为：

```
S = H * P * H^T + R
```

其中：
- `H`: 观测矩阵（雅可比矩阵）
- `P`: 状态协方差矩阵
- `R`: 测量噪声协方差矩阵
- `S`: 创新协方差（innovation variance）

### 2.3 测试比率（Test Ratio）

测试比率用于判断创新值是否在可接受的范围内：

```
test_ratio = innovation² / (gate² × innov_var)
```

其中：
- `gate`: 门限值（gate size），通常为3-5倍标准差
- `innov_var`: 创新协方差

**判断标准**：
- `test_ratio ≤ 1.0`: 通过检测，可以融合该测量值
- `test_ratio > 1.0`: 未通过检测，拒绝该测量值

## 3. 异常残差检测算法原理

### 3.1 卡方检验原理

异常残差检测基于卡方检验（Chi-square test）。在理想情况下，归一化的创新值应该服从标准正态分布：

```
normalized_innovation = innovation / sqrt(innov_var) ~ N(0, 1)
```

因此，归一化创新值的平方应该服从卡方分布：

```
normalized_innovation² = innovation² / innov_var ~ χ²(1)
```

### 3.2 门限值选择

门限值（gate size）通常选择为3-5倍标准差，对应的概率为：
- 3σ: 约99.7%的置信区间
- 5σ: 约99.99994%的置信区间

### 3.3 检测流程

```
1. 计算创新值: innovation = measurement - prediction
2. 计算创新协方差: S = H*P*H^T + R
3. 计算测试比率: test_ratio = innovation² / (gate² × S)
4. 判断:
   - if test_ratio ≤ 1.0: 融合测量值
   - else: 拒绝测量值，更新故障状态标志
```

## 4. 各传感器异常残差检测实现

### 4.1 GPS位置和速度检测

**文件**: `src/modules/ekf2/EKF/gps_fusion.cpp`

**实现流程**:

```cpp
void Ekf::fuseGpsVelPos()
{
    // 1. 计算GPS位置和速度的创新值
    _gps_vel_innov = _state.vel - _gps_sample_delayed.vel;
    _gps_pos_innov.xy() = Vector2f(_state.pos) - _gps_sample_delayed.pos;

    // 2. 设置门限值
    const float pos_innov_gate = fmaxf(_params.gps_pos_innov_gate, 1.f);
    const float vel_innov_gate = fmaxf(_params.gps_vel_innov_gate, 1.f);

    // 3. 融合检测
    fuseHorizontalVelocity(...);  // 水平速度检测
    fuseVerticalVelocity(...);     // 垂直速度检测
    fuseHorizontalPosition(...);   // 水平位置检测
}
```

**水平速度检测** (`vel_pos_fusion.cpp`):

```cpp
bool Ekf::fuseHorizontalVelocity(const Vector3f &innov, const float innov_gate,
                                 const Vector3f &obs_var, Vector3f &innov_var,
                                 Vector2f &test_ratio)
{
    // 计算创新协方差
    innov_var(0) = P(4, 4) + obs_var(0);  // vx
    innov_var(1) = P(5, 5) + obs_var(1);  // vy

    // 计算测试比率（取x和y方向的最大值）
    test_ratio(0) = fmaxf(sq(innov(0)) / (sq(innov_gate) * innov_var(0)),
                          sq(innov(1)) / (sq(innov_gate) * innov_var(1)));

    // 判断是否通过检测
    const bool innov_check_pass = (test_ratio(0) <= 1.0f);

    if (innov_check_pass) {
        _innov_check_fail_status.flags.reject_hor_vel = false;
        // 执行融合
        return fuseVelPosHeight(innov(0), innov_var(0), 0) &&
               fuseVelPosHeight(innov(1), innov_var(1), 1);
    } else {
        _innov_check_fail_status.flags.reject_hor_vel = true;
        return false;
    }
}
```

**水平位置检测**:

```cpp
bool Ekf::fuseHorizontalPosition(const Vector3f &innov, const float innov_gate,
                                 const Vector3f &obs_var, Vector3f &innov_var,
                                 Vector2f &test_ratio, bool inhibit_gate)
{
    // 计算创新协方差
    innov_var(0) = P(7, 7) + obs_var(0);  // x
    innov_var(1) = P(8, 8) + obs_var(1);  // y

    // 计算测试比率
    test_ratio(0) = fmaxf(sq(innov(0)) / (sq(innov_gate) * innov_var(0)),
                         sq(innov(1)) / (sq(innov_gate) * innov_var(1)));

    const bool innov_check_pass = test_ratio(0) <= 1.0f;

    // 特殊处理：如果inhibit_gate为true，即使未通过检测也可能融合
    if (innov_check_pass || inhibit_gate) {
        // 极端值保护：防止NaN
        if (inhibit_gate && test_ratio(0) > sq(100.0f / innov_gate)) {
            return false;
        }

        _innov_check_fail_status.flags.reject_hor_pos = false;
        // 执行融合
        return fuseVelPosHeight(innov(0), innov_var(0), 3) &&
               fuseVelPosHeight(innov(1), innov_var(1), 4);
    } else {
        _innov_check_fail_status.flags.reject_hor_pos = true;
        return false;
    }
}
```

**垂直速度检测**（特殊处理）:

```cpp
bool Ekf::fuseVerticalVelocity(const Vector3f &innov, const float innov_gate,
                               const Vector3f &obs_var, Vector3f &innov_var,
                               Vector2f &test_ratio)
{
    innov_var(2) = P(6, 6) + obs_var(2);
    test_ratio(1) = sq(innov(2)) / (sq(innov_gate) * innov_var(2));
    bool innov_check_pass = (test_ratio(1) <= 1.0f);

    // 特殊处理：如果加速度计数据异常，限制创新值但不拒绝
    float innovation;
    if (_fault_status.flags.bad_acc_vertical && !innov_check_pass) {
        const float innov_limit = innov_gate * sqrtf(innov_var(2));
        innovation = math::constrain(innov(2), -innov_limit, innov_limit);
        innov_check_pass = true;
    } else {
        innovation = innov(2);
    }

    if (innov_check_pass) {
        _innov_check_fail_status.flags.reject_ver_vel = false;
        return fuseVelPosHeight(innovation, innov_var(2), 2);
    } else {
        _innov_check_fail_status.flags.reject_ver_vel = true;
        return false;
    }
}
```

### 4.2 磁力计检测

**文件**: `src/modules/ekf2/EKF/mag_fusion.cpp`

**实现**:

```cpp
// 对磁力计的X、Y、Z三个轴分别进行检测
for (uint8_t index = 0; index <= 2; index++) {
    // 计算每个轴的测试比率
    _mag_test_ratio(index) = sq(_mag_innov(index)) /
                             (sq(math::max(_params.mag_innov_gate, 1.0f)) *
                              _mag_innov_var(index));

    const bool innov_check_fail = (_mag_test_ratio(index) > 1.0f);

    // 更新故障状态标志
    if (index == 0) {
        _innov_check_fail_status.flags.reject_mag_x = innov_check_fail;
    } else if (index == 1) {
        _innov_check_fail_status.flags.reject_mag_y = innov_check_fail;
    } else {
        _innov_check_fail_status.flags.reject_mag_z = innov_check_fail;
    }
}

// 如果任何一个轴失败，则拒绝整个磁力计融合
if (!all_innovation_checks_passed) {
    return;
}
```

**特点**:
- 三轴独立检测
- 任一轴失败则拒绝整个融合
- 确保磁力计数据的完整性

### 4.3 空速计检测

**文件**: `src/modules/ekf2/EKF/airspeed_fusion.cpp`

**实现**:

```cpp
// 计算空速创新值
_airspeed_innov = v_tas_pred - _airspeed_sample_delayed.true_airspeed;

// 计算测试比率
_tas_test_ratio = sq(_airspeed_innov) /
                  (sq(fmaxf(_params.tas_innov_gate, 1.0f)) * _airspeed_innov_var);

// 检测判断
if (_tas_test_ratio > 1.0f) {
    _innov_check_fail_status.flags.reject_airspeed = true;
    return;  // 拒绝融合
} else {
    _innov_check_fail_status.flags.reject_airspeed = false;
    // 执行融合
    const bool is_fused = measurementUpdate(Kfusion, Hfusion, _airspeed_innov);
    _fault_status.flags.bad_airspeed = !is_fused;
}
```

### 4.4 光流检测

**文件**: `src/modules/ekf2/EKF/optflow_fusion.cpp`

**实现**:

```cpp
// 对X和Y两个方向分别进行检测
float test_ratio[2];
test_ratio[0] = sq(_flow_innov(0)) /
               (sq(math::max(_params.flow_innov_gate, 1.0f)) * _flow_innov_var(0));
test_ratio[1] = sq(_flow_innov(1)) /
               (sq(math::max(_params.flow_innov_gate, 1.0f)) * _flow_innov_var(1));

// 取最大值作为光流测试比率
_optflow_test_ratio = math::max(test_ratio[0], test_ratio[1]);

// 对每个方向进行检测
for (uint8_t obs_index = 0; obs_index <= 1; obs_index++) {
    const bool innov_check_fail = (test_ratio[obs_index] > 1.0f);

    if (obs_index == 0) {
        _innov_check_fail_status.flags.reject_optflow_X = innov_check_fail;
    } else {
        _innov_check_fail_status.flags.reject_optflow_Y = innov_check_fail;
    }

    // 如果检测失败，跳过该方向的融合
    if (innov_check_fail) {
        all_innovation_checks_passed = false;
        continue;
    }

    // 执行融合
    measurementUpdate(Kfusion, Hfusion, _flow_innov(obs_index));
}
```

### 4.5 拖拽融合检测

**文件**: `src/modules/ekf2/EKF/drag_fusion.cpp`

**实现**:

```cpp
// 使用5-sigma阈值进行检测
_drag_innov(axis_index) = pred_acc - mea_acc;
_drag_test_ratio(axis_index) = sq(_drag_innov(axis_index)) /
                               (sq(5.0f) * _drag_innov_var(axis_index));

// 检测判断
if (_drag_test_ratio(axis_index) <= 1.0f) {
    measurementUpdate(Kfusion, Hfusion, _drag_innov(axis_index));
}
```

**特点**:
- 使用5-sigma阈值（更严格）
- 用于检测大气阻力相关的异常

### 4.6 侧滑角检测

**文件**: `src/modules/ekf2/EKF/sideslip_fusion.cpp`

**实现**:

```cpp
// 计算侧滑角测试比率
_beta_test_ratio = sq(_beta_innov) /
                  (sq(fmaxf(_params.beta_innov_gate, 1.0f)) * _beta_innov_var);

// 检测判断
if (_beta_test_ratio > 1.0f) {
    _innov_check_fail_status.flags.reject_sideslip = true;
    return;
}
```

### 4.7 高度检测

高度检测包括多种高度源：
- 气压计高度（baro_hgt）
- GPS高度（gps_hgt）
- 测距仪高度（rng_hgt）
- 视觉高度（ev_hgt）

**实现** (`vel_pos_fusion.cpp`):

```cpp
bool Ekf::fuseVerticalPosition(const float innov, const float innov_gate,
                               const float obs_var, float &innov_var,
                               float &test_ratio)
{
    innov_var = P(9, 9) + obs_var;  // 高度状态协方差
    test_ratio = sq(innov) / (sq(innov_gate) * innov_var);

    const bool innov_check_pass = test_ratio <= 1.0f;

    if (innov_check_pass) {
        _innov_check_fail_status.flags.reject_ver_pos = false;
        return fuseVelPosHeight(innov, innov_var, 2);
    } else {
        _innov_check_fail_status.flags.reject_ver_pos = true;
        return false;
    }
}
```

### 4.8 测距仪一致性检测

**文件**: `src/modules/ekf2/EKF/range_finder_consistency_check.cpp`

**特点**: 使用运动学一致性检测，不仅检测创新值，还检测运动学一致性

**实现**:

```cpp
void RangeFinderConsistencyCheck::update(float dist_bottom, float dist_bottom_var,
                                         float vz, float vz_var, uint64_t time_us)
{
    // 计算底部速度（从距离变化计算）
    const float vel_bottom = (dist_bottom - _dist_bottom_prev) / dt;

    // 创新值：底部速度与垂直速度的差值
    _innov = -vel_bottom - vz;  // vel_bottom是+up，vz是+down

    // 创新协方差
    const float var = 2.f * dist_bottom_var / (dt * dt);
    _innov_var = var + vz_var;

    // 测试比率
    const float normalized_innov_sq = (_innov * _innov) / _innov_var;
    _test_ratio = normalized_innov_sq / (_gate * _gate);

    // 带符号的测试比率（用于检测偏差）
    const float signed_test_ratio = matrix::sign(_innov) * _test_ratio;
    _signed_test_ratio_lpf.update(signed_test_ratio);

    // 运动学一致性检测
    updateConsistency(vz, time_us);
}

void RangeFinderConsistencyCheck::updateConsistency(float vz, uint64_t time_us)
{
    // 如果带符号的测试比率超过阈值，认为不一致
    if (fabsf(_signed_test_ratio_lpf.getState()) >= 1.f) {
        _is_kinematically_consistent = false;
        _time_last_inconsistent_us = time_us;
    } else {
        // 需要满足条件才能恢复一致性
        if (fabsf(vz) > _min_vz_for_valid_consistency &&
            _test_ratio < 1.f &&
            ((time_us - _time_last_inconsistent_us) > _consistency_hyst_time_us)) {
            _is_kinematically_consistent = true;
        }
    }
}
```

## 5. 故障状态标志

### 5.1 创新检测失败状态

**定义** (`common.h`):

```cpp
union innovation_fault_status_u {
    struct {
        bool reject_hor_vel: 1;      // 拒绝水平速度观测
        bool reject_ver_vel: 1;      // 拒绝垂直速度观测
        bool reject_hor_pos: 1;      // 拒绝水平位置观测
        bool reject_ver_pos: 1;      // 拒绝垂直位置观测
        bool reject_mag_x: 1;        // 拒绝X轴磁力计观测
        bool reject_mag_y: 1;        // 拒绝Y轴磁力计观测
        bool reject_mag_z: 1;        // 拒绝Z轴磁力计观测
        bool reject_yaw: 1;          // 拒绝偏航角观测
        bool reject_airspeed: 1;     // 拒绝空速观测
        bool reject_sideslip: 1;     // 拒绝侧滑角观测
        bool reject_hagl: 1;         // 拒绝高度观测
        bool reject_optflow_X: 1;    // 拒绝X方向光流观测
        bool reject_optflow_Y: 1;    // 拒绝Y方向光流观测
    } flags;
    uint16_t value;
};
```

**使用**:
- 每个传感器融合时，如果检测失败，设置对应的标志位
- 通过`get_innovation_test_status()`函数获取状态
- 用于日志记录和状态报告

### 5.2 获取测试状态

**函数**: `Ekf::get_innovation_test_status()`

**实现** (`ekf_helper.cpp`):

```cpp
void Ekf::get_innovation_test_status(uint16_t &status, float &mag, float &vel,
                                     float &pos, float &hgt, float &tas,
                                     float &hagl, float &beta) const
{
    // 返回故障状态位掩码
    status = _innov_check_fail_status.value;

    // 返回最大磁力计测试比率
    mag = sqrtf(math::max(_yaw_test_ratio, _mag_test_ratio.max()));

    // 返回最大速度和位置测试比率
    if (_control_status.flags.gps) {
        float gps_vel = sqrtf(math::max(_gps_vel_test_ratio(0),
                                       _gps_vel_test_ratio(1)));
        vel = math::max(gps_vel, FLT_MIN);

        float gps_pos = sqrtf(_gps_pos_test_ratio(0));
        pos = math::max(gps_pos, FLT_MIN);
    }

    // ... 其他传感器的测试比率

    // 返回高度测试比率
    if (_control_status.flags.baro_hgt) {
        hgt = math::max(sqrtf(_baro_hgt_test_ratio), FLT_MIN);
    } else if (_control_status.flags.gps_hgt) {
        hgt = math::max(sqrtf(_gps_pos_test_ratio(1)), FLT_MIN);
    }
    // ...
}
```

## 6. GPS异常检测特殊处理

### 6.1 GPS异常检测

**文件**: `ekf_helper.cpp`

**实现**:

```cpp
// 检测GPS速度和位置异常
const bool gps_vel_innov_bad = (_gps_vel_test_ratio(0) > 1.0f) ||
                               (_gps_vel_test_ratio(1) > 1.0f);
const bool gps_pos_innov_bad = (_gps_pos_test_ratio(0) > 1.0f);

// 如果磁力计正常但GPS异常，可能是GPS干扰
const bool mag_innov_good = (_mag_test_ratio.max() < 1.0f) &&
                           (_yaw_test_ratio < 1.0f);

// 设置GPS异常标志
soln_status.flags.gps_glitch = (gps_vel_innov_bad || gps_pos_innov_bad) &&
                               mag_innov_good;
```

**逻辑**:
- 如果GPS速度和/或位置测试比率超过阈值
- 且磁力计测试比率正常
- 则判定为GPS异常（可能是多径干扰、信号遮挡等）

## 7. 参数配置

### 7.1 门限值参数

EKF2提供了多个参数用于配置各传感器的门限值：

| 参数名 | 说明 | 默认值 | 单位 |
|--------|------|--------|------|
| `EKF2_GPS_P_NOISE` | GPS位置噪声 | 0.5 | m |
| `EKF2_GPS_V_NOISE` | GPS速度噪声 | 0.5 | m/s |
| `EKF2_GPS_P_GATE` | GPS位置门限 | 5.0 | - |
| `EKF2_GPS_V_GATE` | GPS速度门限 | 5.0 | - |
| `EKF2_MAG_E_NOISE` | 磁力计噪声 | 2.5e-2 | Gauss |
| `EKF2_MAG_GATE` | 磁力计门限 | 3.0 | - |
| `EKF2_TAS_GATE` | 空速门限 | 3.0 | - |
| `EKF2_FLOW_GATE` | 光流门限 | 3.0 | - |
| `EKF2_BETA_GATE` | 侧滑角门限 | 1.0 | - |

### 7.2 参数调整建议

1. **增加门限值**:
   - 如果传感器噪声较大，可以适当增加门限值
   - 但会增加异常值通过检测的概率

2. **减小门限值**:
   - 如果传感器精度高，可以减小门限值
   - 但可能导致正常值被误判为异常

3. **平衡考虑**:
   - 门限值应该在误检率和漏检率之间平衡
   - 通常3-5倍标准差是合理的范围

## 8. 数据流分析

### 8.1 完整检测流程

```
传感器数据输入
    ↓
计算预测值（基于EKF状态）
    ↓
计算创新值: innovation = measurement - prediction
    ↓
计算创新协方差: S = H*P*H^T + R
    ↓
计算测试比率: test_ratio = innovation² / (gate² × S)
    ↓
判断: test_ratio ≤ 1.0?
    ├─ 是 → 执行卡尔曼滤波更新
    │       更新状态和协方差矩阵
    │       清除故障标志
    │
    └─ 否 → 拒绝该测量值
           设置故障标志
           不更新状态（保持预测值）
```

### 8.2 状态更新

如果通过检测，执行卡尔曼滤波更新：

```cpp
// 计算卡尔曼增益
K = P * H^T * S^(-1)

// 更新状态
x = x + K * innovation

// 更新协方差矩阵
P = (I - K * H) * P
```

## 9. 特殊情况处理

### 9.1 垂直速度异常处理

当加速度计数据异常时，即使垂直速度测试比率超过阈值，也会限制创新值后融合：

```cpp
if (_fault_status.flags.bad_acc_vertical && !innov_check_pass) {
    const float innov_limit = innov_gate * sqrtf(innov_var(2));
    innovation = math::constrain(innov(2), -innov_limit, innov_limit);
    innov_check_pass = true;
}
```

**原因**: 垂直速度对飞行器控制至关重要，即使有异常也不能完全拒绝。

### 9.2 位置融合的特殊模式

水平位置融合有一个`inhibit_gate`模式，即使未通过检测也可能融合：

```cpp
if (innov_check_pass || inhibit_gate) {
    // 极端值保护
    if (inhibit_gate && test_ratio(0) > sq(100.0f / innov_gate)) {
        return false;
    }
    // 执行融合
}
```

**应用场景**: 在某些特殊情况下（如着陆阶段），可能需要更宽松的检测标准。

### 9.3 测距仪运动学一致性

测距仪不仅检测创新值，还检测运动学一致性：

- 使用低通滤波的带符号测试比率检测偏差
- 需要满足垂直速度条件才能恢复一致性
- 有滞回时间防止频繁切换

## 10. 调试和监控

### 10.1 日志输出

EKF2会输出以下信息用于调试：

1. **测试比率**: 通过`get_innovation_test_status()`获取
2. **故障状态**: 通过`innovation_fault_status`获取
3. **创新值**: 存储在`estimator_innovations`消息中

### 10.2 关键变量

- `_gps_vel_test_ratio`: GPS速度测试比率
- `_gps_pos_test_ratio`: GPS位置测试比率
- `_mag_test_ratio`: 磁力计测试比率
- `_tas_test_ratio`: 空速测试比率
- `_optflow_test_ratio`: 光流测试比率
- `_beta_test_ratio`: 侧滑角测试比率
- `_innov_check_fail_status`: 故障状态标志

### 10.3 监控建议

1. **实时监控测试比率**:
   - 正常情况下应小于1.0
   - 如果频繁超过1.0，可能需要调整参数

2. **监控故障标志**:
   - 如果某个传感器频繁被拒绝，检查传感器质量
   - 检查传感器安装位置和环境

3. **分析创新值**:
   - 创新值应该接近零均值
   - 如果持续有偏差，可能是传感器校准问题

## 11. 总结

EKF的异常残差检测是确保滤波器稳定性和精度的关键机制：

1. **基本原理**: 基于卡方检验，通过测试比率判断测量值是否异常
2. **多传感器支持**: 为每种传感器提供独立的检测机制
3. **灵活配置**: 通过参数可以调整各传感器的门限值
4. **故障处理**: 通过状态标志记录检测结果，便于监控和调试
5. **特殊情况**: 针对不同传感器和应用场景提供特殊处理

正确理解和使用异常残差检测机制，对于提高EKF的鲁棒性和可靠性至关重要。

