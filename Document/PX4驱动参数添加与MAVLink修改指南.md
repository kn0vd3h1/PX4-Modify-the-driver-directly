# PX4驱动参数添加与MAVLink修改指南

## 文档信息

- **文档版本**: v1.0
- **创建日期**: 2024
- **适用场景**: PX4驱动开发中需要添加可通过MAVLink修改的全局参数
- **示例驱动**: MPU6000 IMU驱动

---

## 目录

1. [概述](#概述)
2. [参数命名规范](#参数命名规范)
3. [实现步骤](#实现步骤)
4. [代码示例](#代码示例)
5. [编译与测试](#编译与测试)
6. [MAVLink参数修改方法](#mavlink参数修改方法)
7. [常见问题](#常见问题)

---

## 概述

PX4参数系统允许驱动定义全局参数，这些参数可以通过地面站（QGroundControl）或MAVLink消息实时修改，无需重启驱动或飞控。本指南以MPU6000驱动中的`MPU6000_ATTACK`参数为例，详细说明整个实现流程。

### 参数系统特点

- **全局访问**：参数在PX4系统中全局可见，可通过命令行或MAVLink访问
- **实时修改**：支持运行时修改，无需重启驱动
- **持久化存储**：参数值保存在飞控板Flash中，重启后仍然有效
- **类型支持**：支持整数（INT32）、浮点数（FLOAT）等类型
- **MAVLink集成**：自动支持MAVLink参数协议，可通过QGC或Mission Planner修改

---

## 参数命名规范

### 重要限制

⚠️ **参数名称长度限制：最多16个字符**

PX4参数系统对参数名称有严格的长度限制，超过16个字符的参数将导致编译失败。

### 命名建议

1. **使用驱动前缀**：以驱动名称开头，如 `MPU6000_`、`MS5611_`
2. **使用下划线分隔**：单词之间用下划线连接
3. **保持简洁**：在16字符限制内尽可能清晰表达参数含义
4. **避免重复**：确保参数名在系统中唯一

### 命名示例

| ✅ 正确示例 | ❌ 错误示例 | 原因 |
|-----------|-----------|------|
| `MPU6000_ATTACK` (14字符) | `MPU6000_ATTACK_ENABLE` (20字符) | 超过16字符限制 |
| `MS5611_HIRATE` (13字符) | `MS5611_HIGH_RATE_MODE` (19字符) | 超过16字符限制 |
| `IMU_CALIB` (10字符) | `IMU_CALIBRATION` (16字符) | 虽然符合但可更简洁 |

---

## 实现步骤

### 步骤总览

```
1. 创建参数定义文件（xxx_params.c）
   ↓
2. 在头文件中声明成员变量和更新函数
   ↓
3. 在实现文件中实现参数更新函数
   ↓
4. 在适当位置调用参数更新函数
   ↓
5. 更新CMakeLists.txt添加参数文件
   ↓
6. 编译测试
```

---

### 步骤1：创建参数定义文件

#### 文件位置

在驱动目录下创建 `xxx_params.c` 文件，例如：
- `src/drivers/imu/invensense/mpu6000/mpu6000_params.c`
- `src/drivers/barometer/ms5611/ms5611_params.c`

#### 文件模板

```c
/****************************************************************************
 *
 *   Copyright (C) 2024 PX4 Development Team. All rights reserved.
 *
 * [版权声明]
 *
 ****************************************************************************/

/**
 * @file xxx_params.c
 * Parameters for XXX driver
 */

#include <parameters/param.h>

#ifndef PARAM_DEFINE_INT32
#define PARAM_DEFINE_INT32(name, def)	// parameter definition macro (empty during compilation)
#endif

/**
 * 参数名称（简短描述）
 *
 * 参数的详细描述说明。
 * 可以多行描述参数的功能、使用场景等。
 * This parameter can be modified via MAVLink parameter messages.
 *
 * @boolean  (如果是布尔类型)
 * @group Sensors  (参数分组)
 */
PARAM_DEFINE_INT32(PARAM_NAME, 0);  // 参数名，默认值
```

#### 参数类型定义宏

- **整数类型**：`PARAM_DEFINE_INT32(name, default_value)`
- **浮点类型**：`PARAM_DEFINE_FLOAT(name, default_value)`

#### 参数文档注释

参数注释支持以下元数据：

- `@boolean`：标记为布尔类型参数（虽然在系统中存储为INT32，但0/1表示false/true）
- `@group`：参数分组，如 `@group Sensors`、`@group System` 等
- `@min` / `@max`：参数值的范围限制（可选）
- `@unit`：参数的单位（可选）

#### MPU6000示例

```55:55:src/drivers/imu/invensense/mpu6000/mpu6000_params.c
PARAM_DEFINE_INT32(MPU6000_ATTACK, 0);
```

---

### 步骤2：在头文件中声明

#### 添加成员变量

在驱动类的 `private` 或 `protected` 区域添加参数变量：

```cpp
class MPU6000 : public device::SPI, public I2CSPIDriver<MPU6000>
{
    // ... 其他成员 ...

private:
    // ... 其他私有成员 ...

    // 参数变量
    bool MPU6000_ATTACK{false};  // 初始化为默认值
};
```

#### 添加参数更新函数声明

在 `private` 区域添加参数更新函数：

```cpp
private:
    /**
     * Update parameters from parameter system.
     */
    void update_params();
```

#### MPU6000完整示例

```123:164:src/drivers/imu/invensense/mpu6000/MPU6000.hpp
	/**
	 * Update parameters from parameter system.
	 */
	void update_params();

	const spi_drdy_gpio_t _drdy_gpio;

	PX4Accelerometer _px4_accel;
	PX4Gyroscope _px4_gyro;

	perf_counter_t _bad_register_perf{perf_alloc(PC_COUNT, MODULE_NAME": bad register")};
	perf_counter_t _bad_transfer_perf{perf_alloc(PC_COUNT, MODULE_NAME": bad transfer")};
	perf_counter_t _fifo_empty_perf{perf_alloc(PC_COUNT, MODULE_NAME": FIFO empty")};
	perf_counter_t _fifo_overflow_perf{perf_alloc(PC_COUNT, MODULE_NAME": FIFO overflow")};
	perf_counter_t _fifo_reset_perf{perf_alloc(PC_COUNT, MODULE_NAME": FIFO reset")};
	perf_counter_t _drdy_missed_perf{nullptr};

	hrt_abstime _reset_timestamp{0};
	hrt_abstime _last_config_check_timestamp{0};
	hrt_abstime _temperature_update_timestamp{0};
	int _failure_count{0};

	FIFO::DATA _fifo_sample_last_new_accel{};
	uint32_t _fifo_accel_samples_count{0};

	px4::atomic<hrt_abstime> _drdy_timestamp_sample{0};
	int32_t _drdy_count{0};
	bool _data_ready_interrupt_enabled{false};

	enum class STATE : uint8_t {
		RESET,
		WAIT_FOR_RESET,
		CONFIGURE,
		FIFO_READ,
	} _state{STATE::RESET};

	uint16_t _fifo_empty_interval_us{1250}; // default 1250 us / 800 Hz transfer interval
	int32_t _fifo_gyro_samples{static_cast<int32_t>(_fifo_empty_interval_us / (1000000 / GYRO_RATE))};

	uint8_t _checked_register{0};

	bool MPU6000_ATTACK{false};
```

---

### 步骤3：在实现文件中实现参数更新函数

#### 添加必要的头文件

在 `.cpp` 文件开头添加参数系统头文件：

```cpp
#include "MPU6000.hpp"
#include <parameters/param.h>  // 添加参数系统头文件

using namespace time_literals;
```

#### 实现update_params()函数

```cpp
void DriverClass::update_params()
{
	param_t param_handle;

	// Update PARAM_NAME
	param_handle = param_find("PARAM_NAME");
	if (param_handle != PARAM_INVALID) {
		int32_t value;
		if (param_get(param_handle, &value) == PX4_OK) {
			// 保存旧值用于比较
			bool old_value = PARAM_VARIABLE;

			// 更新参数值（如果是布尔类型，将非0值转为true）
			PARAM_VARIABLE = (value != 0);

			// 如果值发生变化，输出日志
			if (old_value != PARAM_VARIABLE) {
				PX4_INFO("DriverName: PARAM_NAME changed to %d", PARAM_VARIABLE ? 1 : 0);
			}
		}
	}
}
```

#### MPU6000完整实现示例

```710:726:src/drivers/imu/invensense/mpu6000/MPU6000.cpp
void MPU6000::update_params()
{
	param_t param_handle;

	// Update MPU6000_ATTACK
	param_handle = param_find("MPU6000_ATTACK");
	if (param_handle != PARAM_INVALID) {
		int32_t value;
		if (param_get(param_handle, &value) == PX4_OK) {
			bool old_value = MPU6000_ATTACK;
			MPU6000_ATTACK = (value != 0);
			if (old_value != MPU6000_ATTACK) {
				PX4_INFO("MPU6000: MPU6000_ATTACK changed to %d", MPU6000_ATTACK ? 1 : 0);
			}
		}
	}
}
```

#### 函数说明

- **`param_find()`**：根据参数名称查找参数句柄，返回 `param_t` 类型
- **`PARAM_INVALID`**：无效参数句柄，用于检查参数是否存在
- **`param_get()`**：从参数系统读取参数值，返回 `PX4_OK` 表示成功
- **值转换**：布尔类型参数虽然定义为 `INT32`，但使用 `(value != 0)` 转换为布尔值

---

### 步骤4：调用参数更新函数

#### 调用位置选择

参数更新函数应该在以下位置调用：

1. **驱动初始化时**：在 `init()` 或 `RunImpl()` 的初始化阶段调用一次
2. **主循环中**：在 `RunImpl()` 的主循环中定期调用，确保能及时获取参数变化

#### MPU6000调用示例

在 `FIFO_READ` 状态的主循环中调用：

```255:269:src/drivers/imu/invensense/mpu6000/MPU6000.cpp
			// 更新参数（从参数系统读取MPU6000_ATTACK的值）
			update_params();

			// always check current FIFO count
			// 总是检查当前FIFO中的数据计数
			// 初始化成功标志为false，只有成功读取数据后才设为true
			bool success = false;
			// 读取FIFO中数据的字节数（0-1024字节）
			uint16_t fifo_count = FIFOReadCount();
			// 新增攻击逻辑
			// 如果MPU6000_ATTACK为真，将fifo_count设置为0（模拟攻击场景）
			if (MPU6000_ATTACK) {
				fifo_count = 0;
			}
			// >>>>>>>>>> 结束新增 <<<<<<<<<<
```

#### MS5611调用示例

在 `RunImpl()` 的测量阶段调用：

```214:215:src/drivers/barometer/ms5611/ms5611.cpp
	// Update parameters
	update_params();
```

---

### 步骤5：更新CMakeLists.txt

#### 添加参数文件到构建系统

在驱动目录的 `CMakeLists.txt` 文件中，将参数文件添加到 `SRCS` 列表：

```cmake
px4_add_module(
	MODULE drivers__xxx__xxx
	MAIN xxx
	COMPILE_FLAGS
	SRCS
		Driver.cpp
		Driver.hpp
		xxx_main.cpp
		xxx_params.c    # 添加参数文件
	DEPENDS
		...
	)
```

#### MPU6000示例

```34:48:src/drivers/imu/invensense/mpu6000/CMakeLists.txt
px4_add_module(
	MODULE drivers__imu__invensense__mpu6000
	MAIN mpu6000
	COMPILE_FLAGS
	SRCS
		MPU6000.cpp
		MPU6000.hpp
		mpu6000_main.cpp
		InvenSense_MPU6000_registers.hpp
		mpu6000_params.c
	DEPENDS
		drivers_accelerometer
		drivers_gyroscope
		px4_work_queue
	)
```

#### MS5611示例

```34:49:src/drivers/barometer/ms5611/CMakeLists.txt
px4_add_module(
	MODULE drivers__barometer__ms5611
	MAIN ms5611
	COMPILE_FLAGS
	SRCS
		ms5611_spi.cpp
		ms5611_i2c.cpp
		ms5611.cpp
		ms5611_main.cpp
		ms5611_params.c
		MS5611.hpp
	DEPENDS
		cdev
		drivers__device
		px4_work_queue
	)
```

---

## 代码示例

### 完整实现示例：MPU6000_ATTACK参数

#### 1. 参数定义文件（mpu6000_params.c）

```45:55:src/drivers/imu/invensense/mpu6000/mpu6000_params.c
/**
 * MPU6000 Attack Enable
 *
 * Enable attack mode for MPU6000 IMU.
 * When enabled, the driver will set FIFO count to 0 to simulate attack scenario.
 * This parameter can be modified via MAVLink parameter messages.
 *
 * @boolean
 * @group Sensors
 */
PARAM_DEFINE_INT32(MPU6000_ATTACK, 0);
```

#### 2. 头文件声明（MPU6000.hpp）

```123:164:src/drivers/imu/invensense/mpu6000/MPU6000.hpp
	/**
	 * Update parameters from parameter system.
	 */
	void update_params();

	const spi_drdy_gpio_t _drdy_gpio;

	PX4Accelerometer _px4_accel;
	PX4Gyroscope _px4_gyro;

	perf_counter_t _bad_register_perf{perf_alloc(PC_COUNT, MODULE_NAME": bad register")};
	perf_counter_t _bad_transfer_perf{perf_alloc(PC_COUNT, MODULE_NAME": bad transfer")};
	perf_counter_t _fifo_empty_perf{perf_alloc(PC_COUNT, MODULE_NAME": FIFO empty")};
	perf_counter_t _fifo_overflow_perf{perf_alloc(PC_COUNT, MODULE_NAME": FIFO overflow")};
	perf_counter_t _fifo_reset_perf{perf_alloc(PC_COUNT, MODULE_NAME": FIFO reset")};
	perf_counter_t _drdy_missed_perf{nullptr};

	hrt_abstime _reset_timestamp{0};
	hrt_abstime _last_config_check_timestamp{0};
	hrt_abstime _temperature_update_timestamp{0};
	int _failure_count{0};

	FIFO::DATA _fifo_sample_last_new_accel{};
	uint32_t _fifo_accel_samples_count{0};

	px4::atomic<hrt_abstime> _drdy_timestamp_sample{0};
	int32_t _drdy_count{0};
	bool _data_ready_interrupt_enabled{false};

	enum class STATE : uint8_t {
		RESET,
		WAIT_FOR_RESET,
		CONFIGURE,
		FIFO_READ,
	} _state{STATE::RESET};

	uint16_t _fifo_empty_interval_us{1250}; // default 1250 us / 800 Hz transfer interval
	int32_t _fifo_gyro_samples{static_cast<int32_t>(_fifo_empty_interval_us / (1000000 / GYRO_RATE))};

	uint8_t _checked_register{0};

	bool MPU6000_ATTACK{false};
```

#### 3. 实现文件（MPU6000.cpp）

**添加头文件**：
```34:37:src/drivers/imu/invensense/mpu6000/MPU6000.cpp
#include "MPU6000.hpp"
#include <parameters/param.h>

using namespace time_literals;
```

**实现update_params()函数**：
```710:726:src/drivers/imu/invensense/mpu6000/MPU6000.cpp
void MPU6000::update_params()
{
	param_t param_handle;

	// Update MPU6000_ATTACK
	param_handle = param_find("MPU6000_ATTACK");
	if (param_handle != PARAM_INVALID) {
		int32_t value;
		if (param_get(param_handle, &value) == PX4_OK) {
			bool old_value = MPU6000_ATTACK;
			MPU6000_ATTACK = (value != 0);
			if (old_value != MPU6000_ATTACK) {
				PX4_INFO("MPU6000: MPU6000_ATTACK changed to %d", MPU6000_ATTACK ? 1 : 0);
			}
		}
	}
}
```

**在主循环中调用**：
```255:269:src/drivers/imu/invensense/mpu6000/MPU6000.cpp
			// 更新参数（从参数系统读取MPU6000_ATTACK的值）
			update_params();

			// always check current FIFO count
			// 总是检查当前FIFO中的数据计数
			// 初始化成功标志为false，只有成功读取数据后才设为true
			bool success = false;
			// 读取FIFO中数据的字节数（0-1024字节）
			uint16_t fifo_count = FIFOReadCount();
			// 新增攻击逻辑
			// 如果MPU6000_ATTACK为真，将fifo_count设置为0（模拟攻击场景）
			if (MPU6000_ATTACK) {
				fifo_count = 0;
			}
			// >>>>>>>>>> 结束新增 <<<<<<<<<<
```

#### 4. CMakeLists.txt

```34:48:src/drivers/imu/invensense/mpu6000/CMakeLists.txt
px4_add_module(
	MODULE drivers__imu__invensense__mpu6000
	MAIN mpu6000
	COMPILE_FLAGS
	SRCS
		MPU6000.cpp
		MPU6000.hpp
		mpu6000_main.cpp
		InvenSense_MPU6000_registers.hpp
		mpu6000_params.c
	DEPENDS
		drivers_accelerometer
		drivers_gyroscope
		px4_work_queue
	)
```

---

## 编译与测试

### 编译步骤

1. **清理旧的构建文件**（可选）：
   ```bash
   make clean
   ```

2. **编译固件**：
   ```bash
   make px4_fmu-v3_default
   # 或其他目标平台
   ```

3. **检查编译错误**：
   - 如果参数名超过16字符，会报错：`Parameter Name XXX is too long (Limit is 16)`
   - 如果参数定义语法错误，会在编译时发现

### 编译成功标志

编译成功后，参数会自动注册到参数系统中。可以查看生成的参数文件：
- `build/px4_fmu-v3_default/parameters.xml` - 参数XML定义
- `build/px4_fmu-v3_default/parameters.json` - 参数JSON定义

---

## MAVLink参数修改方法

### 方法1：通过QGroundControl（QGC）

1. **连接飞控**：通过USB或无线连接
2. **打开参数界面**：在QGC主界面点击"参数"（Parameters）
3. **搜索参数**：在搜索框中输入参数名，如 `MPU6000_ATTACK`
4. **修改值**：双击参数值，修改为0或1
5. **保存**：点击"写入参数"（Write Parameters）按钮
6. **验证**：参数值会立即生效，可以通过日志查看

### 方法2：通过MAVLink命令行工具

#### 使用mavlink-router或mavproxy

```bash
# 连接飞控
mavlink-router -e /dev/ttyUSB0

# 设置参数（需要MAVLink工具）
param set MPU6000_ATTACK 1
```

#### 使用PX4 NSH Shell

通过串口连接到飞控的NSH Shell：

```bash
# 设置参数
param set MPU6000_ATTACK 1

# 查看参数
param show MPU6000_ATTACK

# 保存参数（永久保存到Flash）
param save
```

### 方法3：通过Python MAVLink脚本

```python
from pymavlink import mavutil

# 连接飞控
master = mavutil.mavlink_connection('/dev/ttyUSB0', baud=57600)

# 等待心跳
master.wait_heartbeat()

# 设置参数
master.param_set_send('MPU6000_ATTACK', 1.0)

# 读取参数
master.param_fetch_one('MPU6000_ATTACK')
```

### 方法4：通过Mission Planner

1. 连接飞控
2. 打开"配置/调整"（Config/Tuning）页面
3. 选择"标准参数"（Standard Params）
4. 搜索并修改参数值
5. 点击"写入参数"保存

---

## 参数更新机制

### 参数读取流程

```
MAVLink消息/命令行
    │
    ▼
PX4参数系统（param系统）
    │
    │ 参数值更新到Flash/内存
    │
    ▼
驱动调用 update_params()
    │
    ├─ param_find("PARAM_NAME")  - 查找参数句柄
    │
    ├─ param_get(handle, &value) - 读取参数值
    │
    ├─ 更新驱动内部变量
    │
    └─ 输出日志（如果值变化）
```

### 参数更新时机

1. **初始化时**：驱动启动时读取一次初始值
2. **主循环中**：定期调用 `update_params()` 检查参数变化
3. **实时响应**：参数值修改后，下次调用 `update_params()` 时立即生效

### 参数同步机制

- **PX4参数系统**：负责参数存储、持久化和MAVLink协议
- **驱动参数更新函数**：负责从参数系统读取最新值并应用到驱动逻辑
- **无需手动同步**：参数系统会自动处理MAVLink消息，驱动只需定期读取即可

---

## 常见问题

### Q1: 编译时提示参数名太长

**错误信息**：
```
Parameter Name MPU6000_ATTACK_ENABLE is too long (Limit is 16)
```

**解决方案**：
- 缩短参数名称，确保不超过16个字符
- 例如：`MPU6000_ATTACK_ENABLE` (20字符) → `MPU6000_ATTACK` (14字符)

### Q2: 参数修改后不生效

**可能原因**：
1. 驱动没有定期调用 `update_params()`
2. 参数值检查逻辑有问题
3. 参数名拼写错误

**解决方案**：
1. 确保在主循环中调用 `update_params()`
2. 检查参数读取代码是否正确
3. 使用 `param show PARAM_NAME` 验证参数是否存在

### Q3: 参数值在重启后丢失

**原因**：参数值未保存到Flash

**解决方案**：
```bash
# 在NSH Shell中执行
param save
```

或通过MAVLink发送参数保存命令。

### Q4: 如何添加多个参数？

在 `update_params()` 函数中添加多个参数更新逻辑：

```cpp
void DriverClass::update_params()
{
	param_t param_handle;
	int32_t value;

	// 参数1
	param_handle = param_find("PARAM1");
	if (param_handle != PARAM_INVALID) {
		if (param_get(param_handle, &value) == PX4_OK) {
			param1_variable = (value != 0);
		}
	}

	// 参数2
	param_handle = param_find("PARAM2");
	if (param_handle != PARAM_INVALID) {
		if (param_get(param_handle, &value) == PX4_OK) {
			param2_variable = value;  // 整数类型
		}
	}
}
```

### Q5: 如何添加浮点数参数？

在参数定义文件中使用 `PARAM_DEFINE_FLOAT`：

```c
/**
 * 浮点数参数描述
 *
 * @min 0.0
 * @max 100.0
 * @unit m/s
 * @group Sensors
 */
PARAM_DEFINE_FLOAT(DRIVER_PARAM_FLOAT, 10.0);
```

在 `update_params()` 中使用 `float` 类型：

```cpp
float value;
if (param_get(param_handle, &value) == PX4_OK) {
	float_param_variable = value;
}
```

### Q6: 参数修改后如何验证？

1. **查看驱动日志**：
   ```bash
   # 参数修改时会输出日志
   MPU6000: MPU6000_ATTACK changed to 1
   ```

2. **查看参数值**：
   ```bash
   param show MPU6000_ATTACK
   ```

3. **观察驱动行为**：根据参数逻辑验证驱动是否按预期工作

---

## 完整实现 checklist

在实现参数功能时，请检查以下项目：

- [ ] ✅ 参数名称不超过16个字符
- [ ] ✅ 创建了 `xxx_params.c` 参数定义文件
- [ ] ✅ 在头文件中添加了参数变量声明
- [ ] ✅ 在头文件中添加了 `update_params()` 函数声明
- [ ] ✅ 在实现文件中包含了 `<parameters/param.h>` 头文件
- [ ] ✅ 实现了 `update_params()` 函数
- [ ] ✅ 在适当位置调用了 `update_params()` 函数
- [ ] ✅ 在 `CMakeLists.txt` 中添加了参数文件
- [ ] ✅ 编译成功，无错误
- [ ] ✅ 参数可以通过MAVLink/QGC修改
- [ ] ✅ 参数修改后驱动行为按预期变化

---

## 参考实现

### MS5611驱动示例

参考 `src/drivers/barometer/ms5611/` 目录：

- `ms5611_params.c` - 参数定义文件
- `MS5611.hpp` - 参数变量和函数声明
- `ms5611.cpp` - `update_params()` 实现和调用

### MPU6000驱动示例

参考 `src/drivers/imu/invensense/mpu6000/` 目录：

- `mpu6000_params.c` - 参数定义文件
- `MPU6000.hpp` - 参数变量和函数声明
- `MPU6000.cpp` - `update_params()` 实现和调用

---

## 总结

实现PX4驱动参数支持需要以下步骤：

1. **创建参数定义文件**：定义参数名称、类型、默认值和文档
2. **添加成员变量**：在驱动类中声明参数变量
3. **实现更新函数**：从参数系统读取并更新变量值
4. **调用更新函数**：在适当位置定期调用以获取参数变化
5. **更新构建配置**：在CMakeLists.txt中添加参数文件
6. **编译测试**：确保参数正确注册和生效

参数一旦注册，就可以通过MAVLink协议、QGroundControl、Mission Planner或命令行工具实时修改，为驱动提供灵活的配置能力。

---

## 附录：参数API参考

### 主要API函数

| 函数 | 说明 | 返回值 |
|------|------|--------|
| `param_find(name)` | 查找参数句柄 | `param_t`，无效时返回`PARAM_INVALID` |
| `param_get(handle, &value)` | 读取参数值 | `PX4_OK`表示成功 |
| `param_set(handle, value)` | 设置参数值 | `PX4_OK`表示成功 |
| `param_save()` | 保存参数到Flash | `PX4_OK`表示成功 |

### 参数类型

- `PARAM_DEFINE_INT32`：32位整数类型
- `PARAM_DEFINE_FLOAT`：浮点数类型
- 布尔类型使用 `INT32` 存储，0表示false，非0表示true

---

**文档版本**: v1.0
**最后更新**: 2024

