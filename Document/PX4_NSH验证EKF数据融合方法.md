# PX4 NSH中验证EKF数据融合的方法

## 文档信息

- **文档版本**: v1.0
- **创建日期**: 2024
- **主题**: 在NSH（NuttX Shell）中验证EKF2在飞行任务中进行数据融合的实用方法
- **适用范围**: PX4-Autopilot飞控系统

---

## 目录

1. [概述](#概述)
2. [方法一：使用ekf2 status命令](#方法一使用ekf2-status命令)
3. [方法二：查看estimator_status主题](#方法二查看estimator_status主题)
4. [方法三：查看estimator_status_flags主题](#方法三查看estimator_status_flags主题)
5. [方法四：查看estimator_innovations主题](#方法四查看estimator_innovations主题)
6. [方法五：查看ekf2_timestamps主题](#方法五查看ekf2_timestamps主题)
6. [综合验证脚本](#综合验证脚本)
7. [关键标志位解读](#关键标志位解读)

---

## 概述

在PX4飞控系统中，EKF2（扩展卡尔曼滤波器）负责融合多个传感器数据以估计飞行器状态。在NSH中，有多种方法可以验证EKF是否正在执行数据融合。本文档提供实用的命令和验证方法。

### 验证目标

1. **确认EKF正在运行**
2. **确认传感器数据正在被接收**
3. **确认传感器融合标志位被设置**
4. **确认融合数据的新息（innovation）正常**
5. **确认各传感器数据的时间戳更新**

---

## 方法一：使用ekf2 status命令

### 命令格式

```bash
ekf2 status
```

### 输出说明

该命令会显示EKF2模块的详细状态信息，包括：

```
ekf2:0 EKF dt: 0.0040s, IMU dt: 0.0040s, attitude: 1, local position: 1, global position: 1

Performance Counters:
  EKF update (full):     25000 events, 850 us avg, 2500 us max
  EKF update:            25000 events, 350 us avg, 850 us max
  Missed IMU messages:   0 events
  Missed air data:       0 events
  Missed airspeed:       0 events
  Missed distance sensor: 0 events
  Missed GPS:            0 events
  Missed landing target: 0 events
  Missed magnetometer:   0 events
  Missed odometry:       0 events
  Missed optical flow:   0 events
```

### 关键指标解读

- **attitude: 1** - 姿态估计有效（正在融合IMU和磁力计数据）
- **local position: 1** - 局部位置估计有效（正在融合GPS/视觉里程计数据）
- **global position: 1** - 全球位置估计有效（正在融合GPS数据）
- **Missed XXX: 0** - 没有丢失传感器数据，说明数据正常接收和融合

### 实际使用示例

```bash
nsh> ekf2 status

ekf2:0 EKF dt: 0.0040s, IMU dt: 0.0040s, attitude: 1, local position: 1, global position: 1

Performance Counters:
  EKF update (full):     125000 events, 820 us avg, 2100 us max
  EKF update:            125000 events, 320 us avg, 780 us max
  Missed IMU messages:   0 events
  Missed air data:       0 events
  Missed airspeed:       0 events
  Missed distance sensor: 0 events
  Missed GPS:            2 events
  Missed landing target: 0 events
  Missed magnetometer:   0 events
  Missed odometry:       0 events
  Missed optical flow:   0 events
```

**解读**：
- ✅ EKF正常运行（更新125000次）
- ✅ 姿态和位置估计有效
- ⚠️ GPS丢失2个消息（可能只是短暂信号问题）

---

## 方法二：查看estimator_status主题

### 命令格式

```bash
listener estimator_status -n 1
```

或者持续监听：

```bash
listener estimator_status -r 1
```

### 关键字段说明

`estimator_status`主题包含EKF融合状态的详细信息，重点关注：

| 字段 | 说明 | 验证融合的关键 |
|------|------|---------------|
| `control_mode_flags` | 控制模式标志位（位掩码） | 显示哪些传感器正在融合 |
| `filter_fault_flags` | 滤波器故障标志位 | 检查是否有融合错误 |
| `solution_status_flags` | 解算状态标志位 | 检查估计状态是否有效 |

### 实际输出示例

```bash
nsh> listener estimator_status -n 1

TOPIC: estimator_status
timestamp: 1234567890 (1234567890.000000)
timestamp_sample: 1234567885 (1234567885.000000)
output_tracking_error: [0.001, 0.001, 0.001]
gps_check_fail_flags: 0
control_mode_flags: 134217735  # 关键字段：传感器融合标志位
filter_fault_flags: 0
innovation_check_flags: 0
pos_horiz_accuracy: 0.5
pos_vert_accuracy: 0.3
solution_status_flags: 234047  # 关键字段：解算状态
reset_count_vel_ne: 0
reset_count_vel_d: 0
reset_count_pos_ne: 0
reset_count_pod_d: 0
reset_count_quat: 0
time_slip: 0.000000
```

### control_mode_flags解读

`control_mode_flags`是一个32位整数，每一位代表不同的融合模式。可以通过位运算检查：

**关键标志位位置**（从右到左，从0开始）：

- **位0**: `tilt_align` - 倾斜对齐完成（始终融合）
- **位1**: `yaw_align` - 航向对齐完成（融合磁力计数据）
- **位2**: `gps` - GPS融合启用
- **位3**: `opt_flow` - 光流融合启用
- **位4**: `mag_hdg` - 磁力计航向融合启用
- **位5**: `mag_3d` - 3D磁力计融合启用
- **位6**: `mag_dec` - 磁偏角融合启用
- **位10**: `in_air` - 在空中（融合状态）
- **位12**: `wind` - 风速估计启用
- **位19**: `ev_pos` - 视觉位置融合启用
- **位20**: `ev_yaw` - 视觉航向融合启用
- **位24**: `ev_vel` - 视觉速度融合启用

### 验证脚本

```bash
# 检查GPS是否融合
nsh> listener estimator_status -n 1 | grep control_mode_flags
# 然后手动计算或使用下面的一行命令：
```

**简单验证方法**：
```bash
# 如果control_mode_flags包含GPS融合位（位2），值应该包含4
# 134217735的二进制检查：
# 134217735 & 0x4 == 0x4  → GPS融合启用
```

---

## 方法三：查看estimator_status_flags主题

### 命令格式

```bash
listener estimator_status_flags -n 1
```

### 关键字段说明

这个主题提供了更详细的标志位，直接显示每个传感器的融合状态：

| 字段 | 说明 |
|------|------|
| `cs_gps` | GPS测量融合是否启用 |
| `cs_opt_flow` | 光流测量融合是否启用 |
| `cs_mag_hdg` | 磁力计航向融合是否启用 |
| `cs_mag_3d` | 3轴磁力计融合是否启用 |
| `cs_ev_pos` | 视觉位置融合是否启用 |
| `cs_ev_vel` | 视觉速度融合是否启用 |
| `cs_ev_yaw` | 视觉航向融合是否启用 |
| `cs_airspeed` | 空速融合是否启用 |

### 实际输出示例

```bash
nsh> listener estimator_status_flags -n 1

TOPIC: estimator_status_flags
timestamp: 1234567890 (1234567890.000000)
timestamp_sample: 1234567885 (1234567885.000000)
control_status:
  cs_tilt_align: true        # ✅ 倾斜对齐完成
  cs_yaw_align: true         # ✅ 航向对齐完成
  cs_gps: true               # ✅ GPS融合启用
  cs_opt_flow: false         # ❌ 光流未启用（可能没有光流传感器）
  cs_mag_hdg: true           # ✅ 磁力计航向融合启用
  cs_mag_3d: true            # ✅ 3D磁力计融合启用
  cs_mag_dec: false          # 磁偏角融合未启用
  cs_in_air: true            # ✅ 在空中
  cs_wind: false             # 风速估计未启用
  cs_baro_hgt: true          # ✅ 气压计高度融合启用
  cs_rng_hlt: false          # 距离传感器高度融合未启用
  cs_gps_yaw: false          # GPS航向融合未启用
  cs_ev_pos: false           # 视觉位置融合未启用
  cs_ev_yaw: false           # 视觉航向融合未启用
  cs_ev_vel: false           # 视觉速度融合未启用
  cs_fuse_beta: false        # 侧滑角融合未启用
  cs_mag_field_disturbed: false  # 磁场未受干扰
  cs_fixed_wing: false       # 非固定翼模式
  cs_mag_fault: false        # 磁力计无故障
  cs_gnd_effect: false       # 地面效应未启用
  cs_rng_stuck: false        # 距离传感器未卡住
  cs_gps_yaw_fault: false    # GPS航向无故障
  cs_rej_yaw_fault: false    # 航向拒绝无故障
  cs_mag_aligned_in_flight: false
  cs_ev_yaw_fault: false     # 视觉航向无故障
  cs_synthetic_mag_z: false
  cs_vehicle_at_rest: false   # 飞行器不在静止状态
```

### 快速验证融合状态

```bash
# 检查GPS融合
nsh> listener estimator_status_flags -n 1 | grep cs_gps
  cs_gps: true              # ✅ GPS正在融合

# 检查磁力计融合
nsh> listener estimator_status_flags -n 1 | grep cs_mag
  cs_mag_hdg: true          # ✅ 磁力计航向融合
  cs_mag_3d: true           # ✅ 3D磁力计融合

# 检查气压计融合
nsh> listener estimator_status_flags -n 1 | grep cs_baro
  cs_baro_hgt: true         # ✅ 气压计高度融合
```

---

## 方法四：查看estimator_innovations主题

### 命令格式

```bash
listener estimator_innovations -r 5
```

### 关键字段说明

**新息（Innovation）**是传感器测量值与EKF预测值之间的差异。正常的新息值说明传感器数据正在被融合。

| 字段 | 说明 | 正常范围 |
|------|------|---------|
| `gps_hvel` | GPS水平速度新息 [m/s] | 通常 < 1.0 |
| `gps_vvel` | GPS垂直速度新息 [m/s] | 通常 < 0.5 |
| `gps_hpos` | GPS水平位置新息 [m] | 通常 < 5.0 |
| `gps_vpos` | GPS垂直位置新息 [m] | 通常 < 2.0 |
| `mag_field` | 磁力计新息 [Gauss] | 通常 < 0.1 |
| `heading` | 航向新息 [rad] | 通常 < 0.2 |
| `baro_vpos` | 气压计高度新息 [m] | 通常 < 1.0 |

### 实际输出示例

```bash
nsh> listener estimator_innovations -r 5

TOPIC: estimator_innovations instance 0
timestamp: 1234567890
timestamp_sample: 1234567885
gps_hvel: [0.05, -0.03]          # ✅ GPS速度新息正常
gps_vvel: 0.02                   # ✅ GPS垂直速度新息正常
gps_hpos: [0.5, -0.3]            # ✅ GPS位置新息正常
gps_vpos: 0.2                    # ✅ GPS垂直位置新息正常
ev_hvel: [nan, nan]              # 视觉速度未启用
ev_vvel: nan                      # 视觉垂直速度未启用
ev_hpos: [nan, nan]              # 视觉位置未启用
ev_vpos: nan                      # 视觉垂直位置未启用
baro_vpos: 0.15                   # ✅ 气压计高度新息正常
rng_vpos: nan                     # 距离传感器未启用
aux_hvel: [nan, nan]              # 辅助速度未启用
flow: [nan, nan]                  # 光流未启用
heading: 0.05                     # ✅ 航向新息正常
mag_field: [0.02, -0.01, 0.03]    # ✅ 磁力计新息正常
drag: [nan, nan]                  # 阻力融合未启用
airspeed: nan                     # 空速融合未启用
beta: nan                         # 侧滑角融合未启用
hagl: nan                         # 地面高度融合未启用
hagl_rate: nan                    # 地面高度变化率融合未启用
```

### 验证融合的关键指标

1. **非NaN值**：如果某个传感器的新息不是NaN，说明该传感器正在被融合
2. **新息值更新**：如果新息值在变化，说明数据在持续融合
3. **新息值范围**：新息值在合理范围内说明融合正常

**示例验证脚本**：
```bash
# 检查GPS新息是否在更新
nsh> listener estimator_innovations -r 5 | grep gps_hvel
gps_hvel: [0.05, -0.03]    # 第一个值
gps_hvel: [0.06, -0.02]    # 第二个值（更新了）✅
gps_hvel: [0.04, -0.04]    # 第三个值（更新了）✅
```

---

## 方法五：查看ekf2_timestamps主题

### 命令格式

```bash
listener ekf2_timestamps -r 10
```

### 关键字段说明

这个主题显示各传感器数据的接收时间戳（相对于IMU时间戳）。如果某个传感器的时间戳在更新，说明该传感器数据正在被接收和融合。

| 字段 | 说明 | 验证方法 |
|------|------|---------|
| `airspeed_timestamp_rel` | 空速数据相对时间戳 | 如果更新，说明空速数据被接收 |
| `distance_sensor_timestamp_rel` | 距离传感器相对时间戳 | 如果更新，说明距离传感器数据被接收 |
| `optical_flow_timestamp_rel` | 光流相对时间戳 | 如果更新，说明光流数据被接收 |
| `vehicle_air_data_timestamp_rel` | 大气数据相对时间戳 | 如果更新，说明气压计数据被接收 |
| `vehicle_magnetometer_timestamp_rel` | 磁力计相对时间戳 | 如果更新，说明磁力计数据被接收 |
| `visual_odometry_timestamp_rel` | 视觉里程计相对时间戳 | 如果更新，说明视觉里程计数据被接收 |

### 实际输出示例

```bash
nsh> listener ekf2_timestamps -r 10

TOPIC: ekf2_timestamps instance 0
timestamp: 1234567890
airspeed_timestamp_rel: 65535          # 65535 = 无效值（空速未使用）
distance_sensor_timestamp_rel: 65535 # 65535 = 无效值（距离传感器未使用）
optical_flow_timestamp_rel: 65535     # 65535 = 无效值（光流未使用）
vehicle_air_data_timestamp_rel: 2340  # ✅ 气压计数据在更新（时间戳变化）
vehicle_magnetometer_timestamp_rel: 2450  # ✅ 磁力计数据在更新
visual_odometry_timestamp_rel: 65535 # 65535 = 无效值（视觉里程计未使用）

# 几秒后再次查看
TOPIC: ekf2_timestamps instance 0
timestamp: 1234567895
airspeed_timestamp_rel: 65535
distance_sensor_timestamp_rel: 65535
optical_flow_timestamp_rel: 65535
vehicle_air_data_timestamp_rel: 2450  # ✅ 时间戳更新了（从2340到2450）
vehicle_magnetometer_timestamp_rel: 2550  # ✅ 时间戳更新了（从2450到2550）
visual_odometry_timestamp_rel: 65535
```

### 验证传感器数据接收

**有效值判断**：
- 如果时间戳不是65535（0xFFFF），说明数据正在被接收
- 如果时间戳在持续更新，说明数据在持续融合

**快速验证**：
```bash
# 检查气压计数据是否在接收
nsh> listener ekf2_timestamps -r 5 | grep vehicle_air_data
vehicle_air_data_timestamp_rel: 2340    # ✅ 非65535，数据在接收
vehicle_air_data_timestamp_rel: 2450    # ✅ 时间戳更新，数据在融合
```

---

## 综合验证脚本

### 一键验证脚本

在NSH中执行以下命令序列，全面验证EKF数据融合：

```bash
# 1. 检查EKF状态
nsh> ekf2 status

# 2. 检查融合标志位
nsh> listener estimator_status_flags -n 1

# 3. 检查GPS融合（如果使用GPS）
nsh> listener estimator_status_flags -n 1 | grep cs_gps

# 4. 检查磁力计融合
nsh> listener estimator_status_flags -n 1 | grep cs_mag

# 5. 检查气压计融合
nsh> listener estimator_status_flags -n 1 | grep cs_baro

# 6. 检查新息（持续5秒）
nsh> listener estimator_innovations -r 5

# 7. 检查传感器时间戳（持续10秒）
nsh> listener ekf2_timestamps -r 10
```

### 验证检查清单

**基本验证**（必须全部通过）：
- [ ] `ekf2 status` 显示 attitude: 1
- [ ] `ekf2 status` 显示 local position: 1 或 global position: 1
- [ ] `control_mode_flags` 不是 0
- [ ] `cs_tilt_align: true` 在 `estimator_status_flags` 中
- [ ] `cs_yaw_align: true` 在 `estimator_status_flags` 中

**传感器融合验证**（根据实际使用的传感器）：
- [ ] **GPS**: `cs_gps: true` 且 `gps_hvel` 新息不是NaN且合理
- [ ] **磁力计**: `cs_mag_3d: true` 或 `cs_mag_hdg: true` 且 `mag_field` 新息不是NaN
- [ ] **气压计**: `cs_baro_hgt: true` 且 `baro_vpos` 新息不是NaN
- [ ] **光流**: `cs_opt_flow: true` 且 `flow` 新息不是NaN（如果使用）
- [ ] **视觉里程计**: `cs_ev_pos: true` 或 `cs_ev_vel: true`（如果使用）

**数据接收验证**：
- [ ] `vehicle_air_data_timestamp_rel` 在持续更新（非65535）
- [ ] `vehicle_magnetometer_timestamp_rel` 在持续更新（非65535）
- [ ] GPS相关时间戳在更新（如果使用GPS）

**融合质量验证**：
- [ ] 新息值在合理范围内（参考上面的范围）
- [ ] `filter_fault_flags: 0`（没有融合故障）
- [ ] `solution_status_flags` 显示状态有效

---

## 关键标志位解读

### control_mode_flags 位掩码详解

`control_mode_flags`是32位整数，各位的含义：

| 位位置 | 标志名 | 说明 | 验证命令 |
|--------|--------|------|----------|
| 0 | `tilt_align` | 倾斜对齐完成 | 总是融合 |
| 1 | `yaw_align` | 航向对齐完成 | 融合磁力计 |
| 2 | `gps` | GPS融合 | `(flags & 0x4) != 0` |
| 3 | `opt_flow` | 光流融合 | `(flags & 0x8) != 0` |
| 4 | `mag_hdg` | 磁力计航向融合 | `(flags & 0x10) != 0` |
| 5 | `mag_3d` | 3D磁力计融合 | `(flags & 0x20) != 0` |
| 6 | `mag_dec` | 磁偏角融合 | `(flags & 0x40) != 0` |
| 10 | `in_air` | 在空中 | `(flags & 0x400) != 0` |
| 12 | `wind` | 风速估计 | `(flags & 0x1000) != 0` |
| 19 | `ev_pos` | 视觉位置融合 | `(flags & 0x80000) != 0` |
| 20 | `ev_yaw` | 视觉航向融合 | `(flags & 0x100000) != 0` |
| 24 | `ev_vel` | 视觉速度融合 | `(flags & 0x1000000) != 0` |

### 快速位检查方法

在NSH中可以使用Python或直接计算：

```bash
# 例如 control_mode_flags = 134217735
# 检查GPS融合（位2）
# 134217735 & 4 == 4  → GPS融合启用

# 检查磁力计融合（位5）
# 134217735 & 32 == 32  → 3D磁力计融合启用
```

或者直接查看 `estimator_status_flags` 主题，它提供了更友好的布尔值。

---

## 实际飞行验证示例

### 场景1：多旋翼正常飞行

```bash
# 1. 启动飞行前检查
nsh> ekf2 status
ekf2:0 EKF dt: 0.0040s, IMU dt: 0.0040s, attitude: 1, local position: 1, global position: 1

# 2. 检查融合标志
nsh> listener estimator_status_flags -n 1 | grep -E "cs_tilt_align|cs_yaw_align|cs_gps|cs_mag|cs_baro"
  cs_tilt_align: true      ✅
  cs_yaw_align: true       ✅
  cs_gps: true             ✅ GPS融合
  cs_mag_3d: true          ✅ 磁力计融合
  cs_baro_hgt: true       ✅ 气压计融合

# 3. 起飞后检查新息
nsh> listener estimator_innovations -r 10 | grep -E "gps_hvel|mag_field|baro_vpos"
gps_hvel: [0.05, -0.03]    ✅ GPS新息正常
mag_field: [0.02, -0.01, 0.03]  ✅ 磁力计新息正常
baro_vpos: 0.15            ✅ 气压计新息正常

# ✅ 验证通过：EKF正在融合GPS、磁力计和气压计数据
```

### 场景2：GPS失效时的降级融合

```bash
# GPS信号丢失后检查
nsh> listener estimator_status_flags -n 1 | grep cs_gps
  cs_gps: false            # ❌ GPS融合已停止

# 但其他传感器仍在融合
nsh> listener estimator_status_flags -n 1 | grep -E "cs_mag|cs_baro"
  cs_mag_3d: true          ✅ 磁力计仍在融合
  cs_baro_hgt: true       ✅ 气压计仍在融合

# ✅ 验证通过：EKF在GPS失效时降级到仅使用IMU+磁力计+气压计
```

---

## 常见问题排查

### Q1: control_mode_flags 为 0 或很小

**可能原因**：
- EKF还未初始化完成
- 传感器数据未就绪

**解决方法**：
```bash
# 检查传感器数据是否在接收
nsh> uorb top sensor_accel
nsh> uorb top sensor_gps

# 等待几秒后再次检查
nsh> listener estimator_status_flags -n 1
```

### Q2: 新息值异常大

**可能原因**：
- 传感器故障
- 传感器校准不当
- 传感器数据时间戳不同步

**解决方法**：
```bash
# 检查传感器故障标志
nsh> listener estimator_status_flags -n 1 | grep fault

# 检查传感器时间戳
nsh> listener ekf2_timestamps -r 10

# 检查传感器数据质量
nsh> listener sensor_gps -n 1
```

### Q3: 某个传感器标志为false但数据存在

**可能原因**：
- 传感器数据质量不够好，EKF拒绝融合
- 传感器数据频率太低
- 传感器数据时序问题

**解决方法**：
```bash
# 检查数据更新频率
nsh> listener sensor_mag -r 10

# 检查EKF状态标志
nsh> listener estimator_status_flags -n 1
```

---

## 总结

在NSH中验证EKF数据融合的核心步骤：

1. **快速检查**：使用 `ekf2 status` 确认EKF运行和基本状态
2. **融合标志**：使用 `listener estimator_status_flags` 查看哪些传感器在融合
3. **新息验证**：使用 `listener estimator_innovations` 确认数据质量
4. **时间戳验证**：使用 `listener ekf2_timestamps` 确认数据接收

**关键指标**：
- ✅ `cs_gps: true` → GPS正在融合
- ✅ `cs_mag_3d: true` → 磁力计正在融合
- ✅ `cs_baro_hgt: true` → 气压计正在融合
- ✅ 新息值非NaN且在合理范围 → 融合质量良好

通过这些方法，可以全面验证EKF在飞行任务中是否正常进行数据融合。

---

*文档结束*
