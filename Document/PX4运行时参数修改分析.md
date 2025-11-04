# PX4运行时参数修改分析

## 文档信息

- **文档版本**: v1.0
- **创建日期**: 2024
- **适用场景**: 分析PX4项目中哪些参数可以在运行时修改，以及修改机制和限制
- **适用范围**: PX4固件所有模块和驱动

---

## 目录

1. [概述](#概述)
2. [参数系统架构](#参数系统架构)
3. [运行时参数修改机制](#运行时参数修改机制)
4. [可在运行时修改的参数](#可在运行时修改的参数)
5. [不能运行时修改的参数](#不能运行时修改的参数)
6. [参数更新实现方式](#参数更新实现方式)
7. [参数修改方法](#参数修改方法)
8. [参数分类与特性](#参数分类与特性)
9. [实际案例分析](#实际案例分析)
10. [常见问题](#常见问题)

---

## 概述

PX4参数系统是一个全局参数管理框架，允许系统中所有模块访问和修改配置参数。参数可以在运行时通过多种方式修改，但并非所有参数都支持运行时修改。本文档详细分析PX4项目中哪些参数可以在运行时修改，以及相关的机制和限制。

### 参数系统特点

- **全局访问**：参数在PX4系统中全局可见，可通过命令行或MAVLink访问
- **实时修改**：大多数参数支持运行时修改，无需重启驱动或飞控
- **持久化存储**：参数值保存在飞控板Flash中，重启后仍然有效
- **类型支持**：支持整数（INT32）、浮点数（FLOAT）等类型
- **MAVLink集成**：自动支持MAVLink参数协议，可通过QGC或Mission Planner修改
- **通知机制**：参数修改后通过uORB topic通知所有订阅者

---

## 参数系统架构

### 参数系统核心组件

1. **参数存储层** (`src/lib/parameters/parameters.cpp`)
   - Flash/文件系统存储
   - 参数值的内存缓存
   - 参数变更通知机制

2. **参数接口层** (`src/lib/parameters/param.h`)
   - `param_find()` - 查找参数
   - `param_get()` - 读取参数值
   - `param_set()` - 设置参数值
   - `param_update()` - 通知参数变更

3. **参数定义层** (`parameters.xml`)
   - 所有参数的XML定义
   - 参数类型、默认值、范围等元数据

4. **参数更新通知** (`parameter_update` uORB topic)
   - 参数修改后自动发布通知
   - 模块订阅此topic来响应参数变化

### 参数更新流程

```
用户修改参数（MAVLink/QGC/NSH）
    │
    ▼
PX4参数系统 (param_set)
    │
    ├─ 更新内存中的参数值
    ├─ 标记参数为已修改（未保存）
    ├─ 发布 parameter_update uORB消息
    └─ 触发自动保存（可选）
    │
    ▼
模块订阅 parameter_update topic
    │
    ├─ 检测到参数更新
    ├─ 调用 updateParams() / update_params()
    ├─ 读取最新参数值
    └─ 应用到模块逻辑
```

---

## 运行时参数修改机制

### 参数更新通知机制

PX4使用uORB消息系统来通知参数变更：

1. **参数修改触发**：
   - 通过MAVLink (`PARAM_SET`消息)
   - 通过命令行 (`param set`命令)
   - 通过代码 (`param_set()`函数)

2. **通知发布**：
   - 参数系统自动发布`parameter_update`消息
   - 所有参数修改都会触发通知

3. **模块响应**：
   - 模块订阅`parameter_update` topic
   - 检测到更新后调用`updateParams()`或`update_params()`
   - 读取最新参数值并应用

### ModuleParams基类

PX4提供了`ModuleParams`基类来简化参数管理：

```cpp
class ModuleParams {
protected:
    virtual void updateParams() {
        // 自动调用所有子模块的updateParams()
        // 然后调用updateParamsImpl()
    }

    virtual void updateParamsImpl() {
        // 由DEFINE_PARAMETERS宏自动生成
    }
};
```

使用示例：
```cpp
class MyModule : public ModuleParams {
    DEFINE_PARAMETERS(
        (ParamFloat<px4::params::MY_PARAM>) _my_param
    )

    void run() {
        // 订阅参数更新
        if (_parameter_update_sub.updated()) {
            parameter_update_s update;
            _parameter_update_sub.copy(&update);
            updateParams();  // 自动更新所有参数
        }
    }
};
```

---

## 可在运行时修改的参数

### 1. 驱动参数

大多数驱动参数支持运行时修改，前提是驱动实现了参数更新机制。

#### ✅ 支持运行时修改的驱动参数

**传感器驱动参数**：
- `MPU6000_ATTACK` - MPU6000攻击模式（示例）
- `SENS_*` - 传感器校准参数
- `CAL_*` - 传感器校准参数

**GPS驱动参数**：
- `GPS_*` - GPS配置参数（波特率、协议等）

**IMU驱动参数**：
- 各种IMU特定的配置参数

**示例代码**（MPU6000驱动）：
```cpp
// MPU6000.cpp
void MPU6000::Run() {
    // 在主循环中更新参数
    update_params();

    // 使用参数
    if (MPU6000_ATTACK) {
        // 应用攻击逻辑
    }
}
```

### 2. 控制参数

所有控制模块的参数都支持运行时修改。

**姿态控制参数**：
- `MC_*` - 多旋翼控制参数（PID增益、限幅等）
- `FW_*` - 固定翼控制参数
- `VTOL_*` - 垂直起降参数

**位置控制参数**：
- `MPC_*` - 多旋翼位置控制参数
- `LNDMC_*` - 着陆控制参数

**导航参数**：
- `NAV_*` - 导航相关参数

**示例代码**（控制模块）：
```cpp
// 控制模块通常在主循环中检查参数更新
if (_parameter_update_sub.updated()) {
    parameter_update_s pupdate;
    _parameter_update_sub.copy(&pupdate);
    updateParams();  // 更新所有参数
}
```

### 3. 安全参数

大多数安全参数支持运行时修改。

**安全开关参数**：
- `CBRK_*` - 断路器参数
- `COM_*` - 通信参数
- `MAV_*` - MAVLink参数

### 4. 传感器校准参数

所有传感器校准参数都支持运行时修改：
- `CAL_ACC_*` - 加速度计校准
- `CAL_GYRO_*` - 陀螺仪校准
- `CAL_MAG_*` - 磁力计校准
- `CAL_BARO_*` - 气压计校准

### 5. 输出参数

执行器输出参数支持运行时修改：
- `PWM_*` - PWM输出参数
- `MOT_*` - 电机参数
- `SERVO_*` - 舵机参数

---

## 不能运行时修改的参数

### 1. 编译时常量

**硬件配置常量**：
- SPI速度、I2C地址等编译时确定的常量
- 这些在代码中定义为`static constexpr`，无法在运行时修改

**示例**：
```cpp
// MPU6000.hpp
static constexpr uint32_t SPI_SPEED = 1000000;  // 1MHz，编译时常量
static constexpr uint32_t FIFO_SIZE = 1024;      // 硬件固定值
```

### 2. 初始化时配置的参数

**驱动初始化配置**：
- 寄存器配置（在`init()`或`Configure()`中设置）
- 硬件初始化序列
- 这些配置只在驱动启动时执行一次

**示例**（MPU6000寄存器配置）：
```cpp
// MPU6000.cpp
int MPU6000::init() {
    // 配置寄存器（仅在初始化时执行）
    Configure();
    // ...
}

// 这些寄存器配置无法在运行时修改
// 虽然硬件支持修改，但驱动没有提供运行时修改机制
```

### 3. 启动参数

**命令行启动参数**：
- 驱动启动时通过`-R`、`-S`等选项传入的参数
- 启动后无法修改，需要重启驱动

**示例**：
```bash
# 启动MPU6000驱动时指定旋转配置
mpu6000 -R 0 start
# 启动后无法修改-R参数，需要重启驱动
```

### 4. 需要重启的参数

虽然参数系统支持修改，但某些参数需要重启才能生效：

**系统级参数**：
- 某些硬件配置参数
- 内核级参数
- 启动脚本参数

**注意**：PX4参数系统没有内置的`reboot_required`标志，但某些参数在文档中会注明需要重启。

### 5. Volatile参数

**易失性参数**：
- 标记为`volatile="true"`的参数
- 这些参数由系统自动更新，不应手动修改
- 通常用于实时状态信息

**示例**（在parameters.xml中）：
```xml
<parameter name="SYS_STATUS" volatile="true">
    <short_desc>System status (read-only)</short_desc>
</parameter>
```

---

## 参数更新实现方式

### 方式1：使用ModuleParams基类（推荐）

这是PX4推荐的标准方式，适用于所有模块。

**步骤**：
1. 继承`ModuleParams`基类
2. 使用`DEFINE_PARAMETERS`宏定义参数
3. 订阅`parameter_update` topic
4. 在主循环中检查更新并调用`updateParams()`

**示例**：
```cpp
#include <px4_platform_common/module_params.h>
#include <uORB/Subscription.hpp>
#include <uORB/topics/parameter_update.h>

class MyModule : public ModuleParams {
public:
    MyModule() : ModuleParams(nullptr) {}

private:
    DEFINE_PARAMETERS(
        (ParamFloat<px4::params::MY_FLOAT_PARAM>) _my_float_param,
        (ParamInt<px4::params::MY_INT_PARAM>) _my_int_param
    )

    uORB::Subscription _parameter_update_sub{ORB_ID(parameter_update)};

    void run() {
        while (!should_exit()) {
            // 检查参数更新
            if (_parameter_update_sub.updated()) {
                parameter_update_s update;
                _parameter_update_sub.copy(&update);
                updateParams();  // 自动更新所有参数
            }

            // 使用参数
            float value = _my_float_param.get();
        }
    }
};
```

### 方式2：手动参数更新（传统方式）

适用于需要更细粒度控制的场景。

**步骤**：
1. 使用`param_find()`获取参数句柄
2. 订阅`parameter_update` topic
3. 在主循环中检查更新并调用`param_get()`读取最新值

**示例**：
```cpp
#include <parameters/param.h>
#include <uORB/topics/parameter_update.h>

class MyModule {
private:
    param_t _my_param_handle;
    float _my_param_value;

    uORB::Subscription _parameter_update_sub{ORB_ID(parameter_update)};

    void update_params() {
        // 读取参数值
        float value;
        if (param_get(_my_param_handle, &value) == 0) {
            if (_my_param_value != value) {
                _my_param_value = value;
                PX4_INFO("Parameter updated: %f", value);
            }
        }
    }

    void run() {
        // 初始化参数句柄
        _my_param_handle = param_find("MY_PARAM");
        update_params();

        while (!should_exit()) {
            // 检查参数更新
            if (_parameter_update_sub.updated()) {
                parameter_update_s update;
                _parameter_update_sub.copy(&update);
                update_params();
            }
        }
    }
};
```

### 方式3：周期性检查（不推荐）

某些旧代码可能使用这种方式，但效率较低。

**示例**：
```cpp
void run() {
    while (!should_exit()) {
        // 每次循环都检查参数（效率低）
        update_params();

        // 其他逻辑...
        px4_usleep(10000);  // 10ms
    }
}
```

---

## 参数修改方法

### 方法1：通过QGroundControl（QGC）

1. **连接飞控**：通过USB或无线连接
2. **打开参数界面**：在QGC主界面点击"参数"（Parameters）
3. **搜索参数**：在搜索框中输入参数名
4. **修改值**：双击参数值进行修改
5. **保存**：点击"写入参数"（Write Parameters）按钮
6. **验证**：参数值会立即生效

### 方法2：通过MAVLink命令行工具

```bash
# 使用mavlink-router连接
mavlink-router -e /dev/ttyUSB0

# 使用mavproxy连接
mavproxy.py --master=/dev/ttyUSB0

# 设置参数
param set PARAM_NAME VALUE

# 查看参数
param show PARAM_NAME

# 保存参数（永久保存到Flash）
param save
```

### 方法3：通过PX4 NSH Shell

通过串口连接到飞控的NSH Shell：

```bash
# 设置参数
param set PARAM_NAME VALUE

# 查看参数
param show PARAM_NAME
param show PARAM_NAME -c  # 显示所有参数

# 保存参数
param save

# 重置参数到默认值
param reset PARAM_NAME

# 重置所有参数
param reset_all
```

### 方法4：通过Python MAVLink脚本

```python
from pymavlink import mavutil

# 连接飞控
master = mavutil.mavlink_connection('/dev/ttyUSB0', baud=57600)

# 等待心跳
master.wait_heartbeat()

# 设置参数
master.param_set_send('PARAM_NAME', value)

# 读取参数
master.param_fetch_one('PARAM_NAME')
```

### 方法5：通过Mission Planner

1. 连接飞控
2. 打开"配置/调整"（Config/Tuning）页面
3. 选择"标准参数"（Standard Params）
4. 搜索并修改参数值
5. 点击"写入参数"保存

---

## 参数分类与特性

### 参数类型

1. **INT32**：32位整数
   - 用于计数器、索引、枚举值等
   - 示例：`MPU6000_ATTACK` (0或1)

2. **FLOAT**：浮点数
   - 用于增益、阈值、时间等
   - 示例：`MPC_XY_P` (PID增益)

### 参数属性

1. **默认值**：参数未修改时的初始值
2. **最小值/最大值**：参数的有效范围
3. **单位**：参数的物理单位（Hz, m, rad/s等）
4. **描述**：参数的用途说明
5. **Volatile**：标记为易失性，不应手动修改
6. **Group**：参数分组，便于管理

### 参数状态

1. **默认值**：未修改，使用系统默认值
2. **已修改**：已从默认值修改
3. **未保存**：已修改但未保存到Flash
4. **已保存**：已修改并保存到Flash

---

## 实际案例分析

### 案例1：MPU6000驱动参数更新

**参数**：`MPU6000_ATTACK`

**实现方式**：
```cpp
// MPU6000.hpp
class MPU6000 : public ModuleParams {
    DEFINE_PARAMETERS(
        (ParamBool<px4::params::MPU6000_ATTACK>) MPU6000_ATTACK
    )
};

// MPU6000.cpp
void MPU6000::Run() {
    // 在主循环中更新参数
    update_params();

    // 使用参数
    if (MPU6000_ATTACK) {
        fifo_count = 0;  // 模拟攻击
    }
}
```

**特点**：
- ✅ 支持运行时修改
- ✅ 立即生效（下次循环时应用）
- ✅ 无需重启驱动

### 案例2：控制模块参数更新

**模块**：多旋翼位置控制（MC_POS_CONTROL）

**实现方式**：
```cpp
// 控制模块通常在主循环中检查参数更新
if (_parameter_update_sub.updated()) {
    parameter_update_s pupdate;
    _parameter_update_sub.copy(&pupdate);
    updateParams();  // 更新所有控制参数
}
```

**特点**：
- ✅ 所有控制参数都支持运行时修改
- ✅ 修改后立即影响控制行为
- ✅ 可用于飞行中调参

### 案例3：寄存器配置（不能运行时修改）

**配置**：MPU6000寄存器配置（GYRO_CONFIG, ACCEL_CONFIG等）

**原因**：
- 寄存器配置在`Configure()`函数中设置
- `Configure()`只在初始化时调用一次
- 驱动没有提供运行时修改机制

**如需修改**：
- 需要修改源代码并重新编译
- 或添加新的参数配置项和更新逻辑

---

## 常见问题

### Q1: 如何判断参数是否支持运行时修改？

**A**: 检查以下几点：
1. 参数是否在`parameters.xml`中定义为`volatile="true"`（易失性参数不应手动修改）
2. 使用该参数的模块是否实现了参数更新机制（订阅`parameter_update`并调用`updateParams()`）
3. 参数是否用于初始化配置（初始化时配置的参数通常不支持运行时修改）

### Q2: 参数修改后多久生效？

**A**: 取决于模块的参数更新频率：
- **立即生效**：模块在每个主循环中检查参数更新（大多数情况）
- **延迟生效**：模块周期性检查参数更新（如每100ms）
- **需要重启**：某些系统级参数需要重启才能生效

### Q3: 参数修改后需要保存吗？

**A**:
- **临时修改**：不保存，重启后恢复默认值
- **永久修改**：使用`param save`保存到Flash，重启后仍然有效

### Q4: 如何查看参数是否被修改？

**A**:
```bash
# NSH Shell中
param show PARAM_NAME

# 输出中：
# + 表示已修改并保存
# * 表示已修改但未保存
# 空格表示使用默认值
```

### Q5: 参数修改失败怎么办？

**A**: 检查以下几点：
1. 参数名是否正确（大小写敏感）
2. 参数值是否在有效范围内
3. 参数类型是否匹配（INT32 vs FLOAT）
4. 是否有权限修改该参数

### Q6: 如何批量修改参数？

**A**:
```bash
# 方法1：使用参数文件
param load /path/to/params.txt
param save

# 方法2：使用脚本
# 编写脚本循环修改多个参数
```

### Q7: 参数修改会影响飞行安全吗？

**A**:
- **控制参数**：修改PID增益等参数可能影响飞行稳定性，建议在地面测试
- **安全参数**：某些参数（如断路器参数）修改可能影响安全功能，需要谨慎
- **传感器参数**：修改校准参数可能影响传感器精度，建议重新校准

---

## 总结

### 支持运行时修改的参数

1. ✅ **所有使用ModuleParams的模块参数**（大多数模块）
2. ✅ **控制参数**（PID增益、限幅等）
3. ✅ **传感器校准参数**
4. ✅ **输出参数**（PWM、电机等）
5. ✅ **导航参数**
6. ✅ **安全参数**（大多数）

### 不支持运行时修改的参数

1. ❌ **编译时常量**（SPI速度、硬件固定值等）
2. ❌ **初始化时配置**（寄存器配置、硬件初始化序列）
3. ❌ **启动参数**（命令行启动参数）
4. ❌ **Volatile参数**（系统自动更新的状态参数）

### 最佳实践

1. **使用ModuleParams基类**：这是PX4推荐的标准方式
2. **在主循环中检查更新**：定期检查`parameter_update` topic
3. **参数验证**：在应用参数前验证其有效性
4. **日志记录**：记录参数变化便于调试
5. **文档说明**：在代码中注释参数的作用和限制

---

## 参考资料

- [PX4参数系统文档](https://dev.px4.io/v1.12/en/advanced/parameters.html)
- [PX4驱动参数添加与MAVLink修改指南](./PX4驱动参数添加与MAVLink修改指南.md)
- [MPU6000驱动配置项分析](./MPU6000驱动配置项分析.md)
- PX4源代码：
  - `src/lib/parameters/` - 参数系统实现
  - `parameters.xml` - 参数定义
  - `platforms/common/include/px4_platform_common/module_params.h` - ModuleParams基类

---

**文档维护**: 本文档基于PX4代码库分析，如有更新请及时同步。

