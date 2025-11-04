# PX4电机输出流程分析

## 文档信息

- **分析对象**: PX4电机输出（PWM/ESC控制）
- **涉及模块**: 控制器、混合器、PWM驱动
- **文档版本**: v1.0
- **创建日期**: 2024

---

## 目录

1. [概述](#概述)
2. [电机输出整体流程](#电机输出整体流程)
3. [控制命令生成](#控制命令生成)
4. [混合器（Mixer）处理](#混合器mixer处理)
5. [输出限制与转换](#输出限制与转换)
6. [硬件输出](#硬件输出)
7. [关键代码解析](#关键代码解析)
8. [数据流图](#数据流图)

---

## 概述

PX4电机输出系统负责将飞行控制器的姿态控制指令转换为实际的电机PWM信号。整个流程从控制算法生成控制命令开始，经过混合器将控制量分配到各个电机，最后通过硬件驱动输出PWM信号到电调（ESC）。

### 电机输出流程特点

- **分层架构**：控制层 → 混合层 → 驱动层
- **多机型支持**：四旋翼、六旋翼、八旋翼等多种配置
- **安全机制**：输出限制、失效保护、锁定状态处理
- **动态混合**：支持静态混合器和动态混合器两种模式

---

## 电机输出整体流程

### 流程图

```
姿态控制器 (MulticopterRateControl)
    ↓ 发布 actuator_controls_0
    ├── INDEX_ROLL   (滚转控制量)
    ├── INDEX_PITCH  (俯仰控制量)
    ├── INDEX_YAW    (偏航控制量)
    └── INDEX_THROTTLE (推力控制量)
    ↓
混合器模块 (MixingOutput)
    ↓ 订阅 actuator_controls_0
    ├── 调用 MultirotorMixer::mix()
    ├── 根据机型配置混合矩阵
    └── 生成各电机输出值 (float [-1, 1])
    ↓
输出限制模块 (output_limit_calc)
    ↓
    ├── 检查无效值/NaN
    ├── 应用反转掩码
    ├── 处理锁定/失效保护状态
    ├── 电机启动斜坡
    └── 转换为PWM值 (uint16_t)
    ↓
硬件驱动 (PWMOut/TAP_ESC/UAVCAN)
    ↓
    ├── 设置PWM寄存器
    ├── 更新定时器
    └── 输出到硬件
```

### 关键数据结构

- **actuator_controls_s**: 控制命令（roll, pitch, yaw, throttle）
- **actuator_outputs_s**: 电机输出值（PWM值）
- **MultirotorMixer::Rotor**: 电机配置（roll_scale, pitch_scale, yaw_scale, thrust_scale）

---

## 控制命令生成

### 1. 姿态控制器模块

**文件**: `src/modules/mc_rate_control/MulticopterRateControl.cpp`

姿态控制器接收姿态角速度设定值和实际值，通过PID控制器计算控制输出。

```cpp
// 运行速率控制器
const Vector3f att_control = _rate_control.update(rates, _rates_sp, angular_accel, dt, _maybe_landed || _landed);

// 发布执行器控制命令
actuator_controls_s actuators{};
actuators.control[actuator_controls_s::INDEX_ROLL] = att_control(0);      // 滚转控制量
actuators.control[actuator_controls_s::INDEX_PITCH] = att_control(1);      // 俯仰控制量
actuators.control[actuator_controls_s::INDEX_YAW] = att_control(2);        // 偏航控制量
actuators.control[actuator_controls_s::INDEX_THROTTLE] = _thrust_sp;       // 推力设定值
actuators.timestamp = hrt_absolute_time();

_actuators_0_pub.publish(actuators);  // 发布到 actuator_controls_0 主题
```

### 2. 控制量范围

- **Roll/Pitch/Yaw**: 范围 [-1.0, 1.0]，表示归一化的力矩需求
- **Throttle**: 范围 [0.0, 1.0]，表示归一化的推力需求

### 3. 电池补偿（可选）

如果启用了电池补偿（`MC_BAT_SCALE_EN`），控制量会根据电池状态进行缩放：

```cpp
if (_param_mc_bat_scale_en.get()) {
    if (_battery_status_scale > 0.0f) {
        for (int i = 0; i < 4; i++) {
            actuators.control[i] *= _battery_status_scale;
        }
    }
}
```

---

## 混合器（Mixer）处理

### 1. MixingOutput模块

**文件**: `src/lib/mixer_module/mixer_module.cpp`

MixingOutput模块负责订阅控制命令，调用混合器进行混合计算。

#### 订阅控制命令

```cpp
bool MixingOutput::updateStaticMixer()
{
    // 获取控制命令
    for (unsigned i = 0; i < actuator_controls_s::NUM_ACTUATOR_CONTROL_GROUPS; i++) {
        if (_groups_subscribed & (1 << i)) {
            if (_control_subs[i].copy(&_controls[i])) {
                n_updates++;
            }
        }
    }

    // 执行混合
    float outputs[MAX_ACTUATORS] {};
    const unsigned mixed_num_outputs = _mixers->mix(outputs, _max_num_outputs);

    // 输出限制和转换
    output_limit_calc(_throttle_armed, mixed_num_outputs, outputs);

    // 更新硬件输出
    _interface.updateOutputs(stop_motors, _current_output_value, mixed_num_outputs, n_updates);
}
```

### 2. MultirotorMixer混合算法

**文件**: `src/lib/mixer/MultirotorMixer/MultirotorMixer.cpp`

MultirotorMixer将roll/pitch/yaw/thrust四个控制量混合成各电机的输出值。

#### 混合矩阵计算

```cpp
unsigned MultirotorMixer::mix(float *outputs, unsigned space)
{
    // 获取控制量（归一化到[-1, 1]）
    float roll    = math::constrain(get_control(0, 0), -1.0f, 1.0f);
    float pitch   = math::constrain(get_control(0, 1), -1.0f, 1.0f);
    float yaw     = math::constrain(get_control(0, 2), -1.0f, 1.0f);
    float thrust  = math::constrain(get_control(0, 3), 0.0f, 1.0f);

    // 根据Airmode配置选择混合策略
    switch (_airmode) {
    case Airmode::roll_pitch:
        mix_airmode_rp(roll, pitch, yaw, thrust, outputs);
        break;
    case Airmode::roll_pitch_yaw:
        mix_airmode_rpy(roll, pitch, yaw, thrust, outputs);
        break;
    case Airmode::disabled:
    default:
        mix_airmode_disabled(roll, pitch, yaw, thrust, outputs);
        break;
    }
}
```

#### 基本混合公式

对于每个电机i，其输出计算为：

```
output[i] = roll * roll_scale[i] +
            pitch * pitch_scale[i] +
            yaw * yaw_scale[i] +
            thrust * thrust_scale[i]
```

其中：
- `roll_scale[i]`: 电机i对滚转的响应系数
- `pitch_scale[i]`: 电机i对俯仰的响应系数
- `yaw_scale[i]`: 电机i对偏航的响应系数（考虑旋转方向）
- `thrust_scale[i]`: 电机i对推力的响应系数

#### 四旋翼X型配置示例

```cpp
// 四旋翼X型配置（来自mixer_multirotor_normalized.generated.h）
const MultirotorMixer::Rotor _config_quad_x[] = {
    { -0.707107,  0.707107,  1.000000,  1.000000 },  // 电机1: 左前
    {  0.707107, -0.707107,  1.000000,  1.000000 },  // 电机2: 右后
    {  0.707107,  0.707107, -1.000000,  1.000000 },  // 电机3: 右前
    { -0.707107, -0.707107, -1.000000,  1.000000 },  // 电机4: 左后
};
// 格式: {roll_scale, pitch_scale, yaw_scale, thrust_scale}
```

#### Airmode模式

**Airmode::roll_pitch**: 滚转和俯仰允许在低推力时增加推力来解饱和
```cpp
void MultirotorMixer::mix_airmode_rp(float roll, float pitch, float yaw, float thrust, float *outputs)
{
    // 先混合roll/pitch/thrust
    for (unsigned i = 0; i < _rotor_count; i++) {
        outputs[i] = roll * _rotors[i].roll_scale +
                     pitch * _rotors[i].pitch_scale +
                     thrust * _rotors[i].thrust_scale;
    }

    // 解饱和处理
    minimize_saturation(_tmp_array, outputs, _saturation_status);

    // 独立混合yaw
    mix_yaw(yaw, outputs);
}
```

**Airmode::roll_pitch_yaw**: 允许所有轴在低推力时增加推力
```cpp
void MultirotorMixer::mix_airmode_rpy(float roll, float pitch, float yaw, float thrust, float *outputs)
{
    // 完整混合所有轴
    for (unsigned i = 0; i < _rotor_count; i++) {
        outputs[i] = roll * _rotors[i].roll_scale +
                     pitch * _rotors[i].pitch_scale +
                     yaw * _rotors[i].yaw_scale +
                     thrust * _rotors[i].thrust_scale;
    }

    // 解饱和处理（优先roll/pitch）
    minimize_saturation(_tmp_array, outputs, _saturation_status);
}
```

**Airmode::disabled**: 不允许增加推力来解饱和
```cpp
void MultirotorMixer::mix_airmode_disabled(float roll, float pitch, float yaw, float thrust, float *outputs)
{
    // 混合但不允许增加推力
    // 只允许减少推力来解饱和
    minimize_saturation(_tmp_array, outputs, _saturation_status, 0.f, 1.f, true);
}
```

### 3. 推力模型应用

混合后，应用推力模型来补偿电机PWM到推力的非线性关系：

```cpp
// 推力模型: thrust = (1 - _thrust_factor) * PWM + _thrust_factor * PWM^2
if (_thrust_factor > 0.0f) {
    outputs[i] = -(1.0f - _thrust_factor) / (2.0f * _thrust_factor) +
                  sqrtf((1.0f - _thrust_factor) * (1.0f - _thrust_factor) /
                       (4.0f * _thrust_factor * _thrust_factor) +
                       (outputs[i] < 0.0f ? 0.0f : outputs[i] / _thrust_factor));
}

// 转换到[-1, 1]范围
outputs[i] = math::constrain((2.f * outputs[i] - 1.f), -1.f, 1.f);
```

---

## 输出限制与转换

### 1. output_limit_calc函数

**文件**: `src/lib/mixer_module/mixer_module.cpp`

该函数负责将混合器输出的浮点值转换为PWM值，并处理各种安全状态。

#### 状态机

```cpp
enum class OutputLimitState {
    INIT,   // 初始化状态
    OFF,    // 关闭状态（未上锁）
    RAMP,   // 斜坡状态（电机启动）
    ON      // 正常工作状态
};
```

#### 输出转换

```cpp
uint16_t MixingOutput::output_limit_calc_single(int i, float value) const
{
    // 检查无效值
    if (!PX4_ISFINITE(value)) {
        return _disarmed_value[i];
    }

    // 应用反转掩码
    if (_reverse_output_mask & (1 << i)) {
        value = -1.f * value;
    }

    // 转换为PWM值: value [-1, 1] -> PWM [min, max]
    uint16_t effective_output = value * (_max_value[i] - _min_value[i]) / 2 +
                                 (_max_value[i] + _min_value[i]) / 2;

    // 限制在有效范围内
    return math::constrain(effective_output, _min_value[i], _max_value[i]);
}
```

#### 电机启动斜坡

为了安全启动电机，系统实现了启动斜坡：

```cpp
case OutputLimitState::RAMP: {
    hrt_abstime diff = hrt_elapsed_time(&_output_time_armed);
    float progress = (float)diff / (float)RAMP_TIME_US;  // RAMP_TIME_US = 500ms

    for (int i = 0; i < num_channels; i++) {
        float ramp_value = output[i] * progress;
        _current_output_value[i] = output_limit_calc_single(i, ramp_value);
    }
    break;
}
```

#### 失效保护处理

```cpp
// 强制失效保护
if (_armed.force_failsafe) {
    for (size_t i = 0; i < mixed_num_outputs; i++) {
        _current_output_value[i] = _failsafe_value[i];
    }
}

// 锁定状态
if (_armed.lockdown || _armed.manual_lockdown) {
    for (size_t i = 0; i < mixed_num_outputs; i++) {
        _current_output_value[i] = _disarmed_value[i];
    }
    stop_motors = true;
}
```

### 2. PWM值范围

- **默认最小值**: `PWM_DEFAULT_MIN = 1000` (微秒)
- **默认最大值**: `PWM_DEFAULT_MAX = 2000` (微秒)
- **中间值**: `1500` (微秒)
- **未上锁值**: `PWM_DEFAULT_DISARMED` (通常为最小值)

---

## 硬件输出

### 1. PWMOut驱动

**文件**: `src/drivers/pwm_out/PWMOut.cpp`

PWMOut驱动负责将PWM值输出到硬件定时器。

#### 更新输出

```cpp
bool PWMOut::updateOutputs(bool stop_motors, uint16_t outputs[MAX_ACTUATORS],
                           unsigned num_outputs, unsigned num_control_groups_updated)
{
    if (_pwm_initialized) {
        for (size_t i = 0; i < num_outputs; i++) {
            if (!_mixing_output.isFunctionSet(i)) {
                outputs[i] = 0;  // 禁用通道输出0
            }

            if (_pwm_mask & (1 << (i + _output_base))) {
                up_pwm_servo_set(_output_base + i, outputs[i]);  // 设置PWM值
            }
        }
    }

    // 触发定时器更新（Oneshot模式）
    if (num_control_groups_updated > 0) {
        up_pwm_update(_pwm_mask);
    }

    return true;
}
```

#### 主循环

```cpp
void PWMOut::Run()
{
    // 更新混合器输出
    _mixing_output.update();

    // 更新PWM状态
    bool pwm_on = _mixing_output.armed().armed ||
                  (_num_disarmed_set > 0) ||
                  _mixing_output.useDynamicMixing() ||
                  _mixing_output.armed().in_esc_calibration_mode;

    if (_pwm_on != pwm_on || _require_arming[_instance].load()) {
        if (update_pwm_out_state(pwm_on)) {
            _pwm_on = pwm_on;
        }
    }
}
```

### 2. 其他输出接口

#### TAP_ESC驱动

**文件**: `src/drivers/tap_esc/TAP_ESC.cpp`

通过UART发送ESC控制命令：

```cpp
void TAP_ESC::send_esc_outputs(const uint16_t *pwm, const uint8_t motor_cnt)
{
    uint16_t rpm[TAP_ESC_MAX_MOTOR_NUM] {};

    for (uint8_t i = 0; i < motor_cnt; i++) {
        rpm[i] = pwm[i];
        // 限制在有效范围
        if ((rpm[i] & RUN_CHANNEL_VALUE_MASK) > RPMMAX) {
            rpm[i] = (rpm[i] & ~RUN_CHANNEL_VALUE_MASK) | RPMMAX;
        } else if ((rpm[i] & RUN_CHANNEL_VALUE_MASK) < RPMSTOPPED) {
            rpm[i] = (rpm[i] & ~RUN_CHANNEL_VALUE_MASK) | RPMSTOPPED;
        }
    }

    // 发送ESC控制包
    EscPacket packet{PACKET_HEAD, _channels_count, ESCBUS_MSG_ID_RUN};
    tap_esc_common::send_packet(_uart_fd, packet, _responding_esc);
}
```

#### UAVCAN ESC驱动

**文件**: `src/drivers/uavcan/actuators/esc.cpp`

通过UAVCAN协议发送ESC控制命令：

```cpp
void UavcanEscController::update_outputs(bool stop_motors, uint16_t outputs[MAX_ACTUATORS], unsigned num_outputs)
{
    uavcan::equipment::esc::RawCommand msg;

    for (unsigned i = 0; i < num_outputs; i++) {
        if (stop_motors || outputs[i] == DISARMED_OUTPUT_VALUE) {
            msg.cmd.push_back(static_cast<unsigned>(0));
        } else {
            msg.cmd.push_back(static_cast<int>(outputs[i]));
        }
    }

    // 发布到UAVCAN总线
    _uavcan_pub_raw_cmd.broadcast(msg);
}
```

---

## 关键代码解析

### 1. 控制命令到电机输出的完整流程

```cpp
// 1. 控制器生成控制命令
// MulticopterRateControl.cpp
actuator_controls_s actuators{};
actuators.control[INDEX_ROLL] = att_control(0);
actuators.control[INDEX_PITCH] = att_control(1);
actuators.control[INDEX_YAW] = att_control(2);
actuators.control[INDEX_THROTTLE] = _thrust_sp;
_actuators_0_pub.publish(actuators);

// 2. MixingOutput订阅并混合
// mixer_module.cpp
_control_subs[0].copy(&_controls[0]);  // 订阅actuator_controls_0
_mixers->mix(outputs, _max_num_outputs);  // 混合计算

// 3. 输出限制和转换
output_limit_calc(_throttle_armed, mixed_num_outputs, outputs);
// outputs[i] (float [-1, 1]) -> _current_output_value[i] (uint16_t [1000, 2000])

// 4. 更新硬件输出
_interface.updateOutputs(stop_motors, _current_output_value, mixed_num_outputs, n_updates);
```

### 2. 混合矩阵计算示例（四旋翼X型）

假设控制量为：
- roll = 0.1 (向右滚转)
- pitch = 0.2 (向前俯仰)
- yaw = 0.0 (无偏航)
- thrust = 0.5 (50%推力)

对于电机1（左前，配置：{-0.707, 0.707, 1.0, 1.0}）：

```
output[0] = 0.1 * (-0.707) + 0.2 * 0.707 + 0.0 * 1.0 + 0.5 * 1.0
          = -0.0707 + 0.1414 + 0.0 + 0.5
          = 0.5707
```

对于电机2（右后，配置：{0.707, -0.707, 1.0, 1.0}）：

```
output[1] = 0.1 * 0.707 + 0.2 * (-0.707) + 0.0 * 1.0 + 0.5 * 1.0
          = 0.0707 - 0.1414 + 0.0 + 0.5
          = 0.4293
```

### 3. PWM值转换

假设输出值为0.5（归一化）：

```cpp
// 默认PWM范围: 1000-2000微秒
float value = 0.5;  // 归一化值[-1, 1]
uint16_t pwm = value * (2000 - 1000) / 2 + (2000 + 1000) / 2
             = 0.5 * 500 + 1500
             = 1750  // 微秒
```

### 4. 电机启动斜坡

```cpp
// 启动时，500ms内从0%线性增加到100%
// 假设混合器输出为0.8
float output = 0.8;
float progress = elapsed_time / 500_ms;  // 例如：250ms时progress=0.5
float ramp_value = output * progress;    // 0.8 * 0.5 = 0.4
// 实际PWM值会按比例输出
```

---

## 数据流图

### 完整数据流

```
┌─────────────────────────────────────────────────────────────┐
│                 姿态控制器 (MulticopterRateControl)          │
│  ┌─────────────┐  ┌─────────────┐  ┌─────────────┐        │
│  │ 角速度误差  │  │  PID控制    │  │  控制输出    │        │
│  │  rates_sp   │→ │   算法      │→ │   att_control│        │
│  │  - rates    │  └─────────────┘  └─────────────┘        │
│  └─────────────┘                                           │
│                          ↓ publish                           │
│              actuator_controls_0 (uORB)                     │
│              ├─ INDEX_ROLL: [-1.0, 1.0]                     │
│              ├─ INDEX_PITCH: [-1.0, 1.0]                    │
│              ├─ INDEX_YAW: [-1.0, 1.0]                      │
│              └─ INDEX_THROTTLE: [0.0, 1.0]                 │
└─────────────────────────────────────────────────────────────┘
                            ↓ subscribe
┌─────────────────────────────────────────────────────────────┐
│             混合器模块 (MixingOutput)                        │
│  ┌──────────────────────────────────────────────────┐      │
│  │  MultirotorMixer::mix()                          │      │
│  │  ┌────────────────────────────────────────────┐  │      │
│  │  │  for each motor i:                        │  │      │
│  │  │    output[i] = roll * roll_scale[i] +     │  │      │
│  │  │              pitch * pitch_scale[i] +      │  │      │
│  │  │              yaw * yaw_scale[i] +          │  │      │
│  │  │              thrust * thrust_scale[i]     │  │      │
│  │  └────────────────────────────────────────────┘  │      │
│  │  ├─ 解饱和处理 (minimize_saturation)           │      │
│  │  ├─ 推力模型应用                               │      │
│  │  └─ 输出: float outputs[N] [-1.0, 1.0]          │      │
│  └──────────────────────────────────────────────────┘      │
│                          ↓                                  │
│  ┌──────────────────────────────────────────────────┐     │
│  │  output_limit_calc()                              │     │
│  │  ├─ 检查NaN/无效值                                │     │
│  │  ├─ 应用反转掩码                                  │     │
│  │  ├─ 电机启动斜坡 (RAMP状态)                       │     │
│  │  ├─ 失效保护/锁定处理                             │     │
│  │  └─ 转换为PWM值: uint16_t [1000, 2000]           │     │
│  └──────────────────────────────────────────────────┘     │
└─────────────────────────────────────────────────────────────┘
                            ↓ updateOutputs()
┌─────────────────────────────────────────────────────────────┐
│             硬件驱动层                                       │
│  ┌──────────────┐  ┌──────────────┐  ┌──────────────┐      │
│  │   PWMOut     │  │   TAP_ESC    │  │   UAVCAN     │      │
│  │  (PWM硬件)   │  │  (UART ESC)  │  │  (CAN总线)   │      │
│  └──────────────┘  └──────────────┘  └──────────────┘      │
│         ↓                ↓                ↓                │
│    up_pwm_servo_set()  send_esc_outputs()  broadcast()     │
│         ↓                ↓                ↓                │
│    ┌────────────────────────────────────────────┐         │
│    │         硬件输出 (PWM信号)                  │         │
│    │         └─→ 电调 (ESC) └─→ 电机            │         │
│    └────────────────────────────────────────────┘         │
└─────────────────────────────────────────────────────────────┘
```

### 时序图

```
时间轴 →
控制器:   [计算] ──→ [发布] actuator_controls_0 ──→ ...
              ↓
混合器:          [订阅] ──→ [混合] ──→ [限制] ──→ [转换] ──→ ...
                                      ↓
硬件驱动:                             [更新PWM] ──→ [输出] ──→ ...
```

---

## 总结

PX4电机输出系统通过分层架构实现了从控制命令到硬件输出的完整流程：

1. **控制层**：姿态控制器生成归一化的控制命令（roll/pitch/yaw/thrust）
2. **混合层**：混合器根据机型配置将控制量分配到各个电机
3. **限制层**：输出限制模块处理安全状态、启动斜坡、失效保护等
4. **驱动层**：硬件驱动将PWM值输出到实际的硬件接口

整个系统通过uORB消息传递数据，实现了模块间的解耦，同时通过多层次的保护机制确保了飞行安全。

---

## 参考文件

- `src/modules/mc_rate_control/MulticopterRateControl.cpp` - 姿态控制器
- `src/lib/mixer_module/mixer_module.cpp` - 混合器模块
- `src/lib/mixer/MultirotorMixer/MultirotorMixer.cpp` - 多旋翼混合器
- `src/drivers/pwm_out/PWMOut.cpp` - PWM硬件驱动
- `src/drivers/tap_esc/TAP_ESC.cpp` - TAP ESC驱动
- `src/drivers/uavcan/actuators/esc.cpp` - UAVCAN ESC驱动

