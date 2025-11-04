# GPS手动设置定位起点分析

## 文档信息

- **文档版本**: v1.0
- **创建日期**: 2024
- **目的**: 分析如何在PX4中手动设置GPS定位信息作为起点（Home Position）

---

## 目录

1. [概述](#概述)
2. [GPS定位起点的作用](#gps定位起点的作用)
3. [方法一：通过MAVLink命令设置Home Position](#方法一通过mavlink命令设置home-position)
4. [方法二：通过直接修改GPS驱动数据](#方法二通过直接修改gps驱动数据)
5. [方法三：通过设置EKF的NED原点](#方法三通过设置ekf的ned原点)
6. [方法四：通过uORB主题直接发布](#方法四通过uorb主题直接发布)
7. [代码实现示例](#代码实现示例)
8. [注意事项](#注意事项)

---

## 概述

在PX4中，GPS定位起点（Home Position）是飞行器导航系统的关键参考点。通常情况下，Home Position会在首次获得有效GPS定位时自动设置，但在某些场景下（如室内测试、仿真、GPS信号差等），需要手动设置一个固定的起点位置。

### 相关概念

- **Home Position**：飞行器的起始位置（返航点），包含经纬度和高度
- **NED原点**：EKF（扩展卡尔曼滤波器）使用的本地坐标系原点
- **GPS定位数据**：GPS硬件模块提供的经纬度信息

---

## GPS定位起点的作用

### 1. **Home Position的作用**

- **返航点设置**：RTL（Return to Launch）模式使用Home Position作为返航目标
- **任务规划**：航点任务相对于Home Position计算
- **安全围栏**：地理围栏（Geofence）以Home Position为参考
- **高度参考**：相对高度的计算基准

### 2. **NED原点的作用**

- **本地坐标系**：EKF使用NED（北-东-地）坐标系，原点位置决定本地坐标
- **位置估计**：飞行器位置估计相对于NED原点
- **磁偏角计算**：根据GPS位置计算地磁偏角

---

## 方法一：通过MAVLink命令设置Home Position

### 实现位置

**文件**: `src/modules/commander/Commander.cpp`

### 命令处理代码

```1072:1130:src/modules/commander/Commander.cpp
	case vehicle_command_s::VEHICLE_CMD_DO_SET_HOME: {
			if (_param_com_home_en.get()) {
				bool use_current = cmd.param1 > 0.5f;

				if (use_current) {
					/* use current position */
					if (set_home_position()) {
						cmd_result = vehicle_command_s::VEHICLE_CMD_RESULT_ACCEPTED;

					} else {
						cmd_result = vehicle_command_s::VEHICLE_CMD_RESULT_TEMPORARILY_REJECTED;
					}

				} else {
					float yaw = matrix::wrap_2pi(math::radians(cmd.param4));
					yaw = PX4_ISFINITE(yaw) ? yaw : (float)NAN;
					const double lat = cmd.param5;
					const double lon = cmd.param6;
					const float alt = cmd.param7;

					if (PX4_ISFINITE(lat) && PX4_ISFINITE(lon) && PX4_ISFINITE(alt)) {
						const vehicle_local_position_s &local_pos = _local_position_sub.get();

						if (local_pos.xy_global && local_pos.z_global) {
							/* use specified position */
							home_position_s home{};
							home.timestamp = hrt_absolute_time();

							fillGlobalHomePos(home, lat, lon, alt);

							home.manual_home = true;

							// update local projection reference including altitude
							MapProjection ref_pos{local_pos.ref_lat, local_pos.ref_lon};
							float home_x;
							float home_y;
							ref_pos.project(lat, lon, home_x, home_y);
							const float home_z = -(alt - local_pos.ref_alt);
							fillLocalHomePos(home, home_x, home_y, home_z, yaw);

							/* mark home position as set */
							_status_flags.home_position_valid = _home_pub.update(home);

							cmd_result = vehicle_command_s::VEHICLE_CMD_RESULT_ACCEPTED;

						} else {
							cmd_result = vehicle_command_s::VEHICLE_CMD_RESULT_TEMPORARILY_REJECTED;
						}

					} else {
						cmd_result = vehicle_command_s::VEHICLE_CMD_RESULT_DENIED;
					}
				}

			} else {
				// COM_HOME_EN disabled
				cmd_result = vehicle_command_s::VEHICLE_CMD_RESULT_DENIED;
			}
		}
		break;
```

### 使用方法

#### 1. **通过QGroundControl设置**

在QGroundControl中：
- 右键点击地图上的任意位置
- 选择"Set Home Position Here"
- 系统会自动发送MAVLink命令

#### 2. **通过MAVLink命令**

```python
# 使用pymavlink发送命令
from pymavlink import mavutil

connection = mavutil.mavlink_connection('udp:127.0.0.1:14550')

# VEHICLE_CMD_DO_SET_HOME
# param1: 0=使用指定位置, >0.5=使用当前位置
# param4: yaw角度（度）
# param5: 纬度（度）
# param6: 经度（度）
# param7: 高度（米，AMSL）

connection.mav.command_long_send(
    connection.target_system,
    connection.target_component,
    mavutil.mavlink.MAV_CMD_DO_SET_HOME,
    0,  # confirmation
    0,  # param1: 使用指定位置
    0,  # param2: 未使用
    0,  # param3: 未使用
    0,  # param4: yaw角度（度）
    47.397742,  # param5: 纬度（度）
    8.545594,   # param6: 经度（度）
    488.0       # param7: 高度（米）
)
```

#### 3. **通过NSH命令**

```bash
# 在PX4 NSH shell中（需要先实现相应的命令）
# 目前PX4没有直接的命令行接口，需要通过MAVLink
```

### 参数要求

- **COM_HOME_EN**: 必须启用（默认启用）
- **需要有效的本地位置参考**：`local_pos.xy_global && local_pos.z_global` 必须为真

### 数据结构

```1:19:msg/home_position.msg
# GPS home position in WGS84 coordinates.

uint64 timestamp			# time since system start (microseconds)

float64 lat				# Latitude in degrees
float64 lon				# Longitude in degrees
float32 alt				# Altitude in meters (AMSL)

float32 x				# X coordinate in meters
float32 y				# Y coordinate in meters
float32 z				# Z coordinate in meters

float32 yaw				# Yaw angle in radians

bool valid_alt		# true when the altitude has been set
bool valid_hpos		# true when the latitude and longitude have been set
bool valid_lpos		# true when the local position (xyz) has been set

bool manual_home	# true when home position was set manually
```

---

## 方法二：通过直接修改GPS驱动数据

### 实现位置

**文件**: `src/drivers/gps/gps.cpp`

### 修改GPS驱动发布的数据

在GPS驱动的`publish()`函数中，可以手动设置`_report_gps_pos`的经纬度值：

```cpp
void GPS::publish()
{
    if (_instance == Instance::Main || _is_gps_main_advertised.load()) {
        _report_gps_pos.device_id = get_device_id();

        // 手动设置GPS定位信息（示例）
        // 纬度：47.397742度 = 473977420 (1e-7度单位)
        // 经度：8.545594度 = 85455940 (1e-7度单位)
        // 高度：488米 = 488000毫米

        // 取消注释以下行来手动设置
        // _report_gps_pos.lat = 473977420;  // 47.397742度
        // _report_gps_pos.lon = 85455940;   // 8.545594度
        // _report_gps_pos.alt = 488000;     // 488米
        // _report_gps_pos.fix_type = 3;     // 3D fix
        // _report_gps_pos.eph = 0.5f;       // 水平精度0.5米
        // _report_gps_pos.epv = 0.8f;       // 垂直精度0.8米
        // _report_gps_pos.satellites_used = 16;

        _report_gps_pos_pub.publish(_report_gps_pos);
        _report_gps_pos.heading = NAN;
        _is_gps_main_advertised.store(true);
    }
}
```

### 数据单位说明

- **纬度/经度**: `int32_t`类型，单位为**1e-7度**
  - 例如：47.397742度 = 473977420
  - 转换公式：`degrees * 1e7`
- **高度**: `int32_t`类型，单位为**毫米**
  - 例如：488米 = 488000毫米
  - 转换公式：`meters * 1000`

### 优点和缺点

**优点**：
- 直接控制GPS数据源
- 可以完全模拟GPS硬件输出

**缺点**：
- 需要修改驱动代码并重新编译
- 影响所有使用GPS数据的模块
- 可能与其他系统产生冲突

---

## 方法三：通过设置EKF的NED原点

### 实现位置

**文件**: `src/modules/ekf2/EKF/ekf_helper.cpp`

### EKF NED原点设置函数

```686:716:src/modules/ekf2/EKF/ekf_helper.cpp
void Ekf::setEkfGlobalOrigin(const double latitude, const double longitude, const float altitude)
{
	bool current_pos_available = false;
	double current_lat = static_cast<double>(NAN);
	double current_lon = static_cast<double>(NAN);
	float current_alt  = 0.f;

	// if we are already doing aiding, correct for the change in position since the EKF started navigating
	if (_pos_ref.isInitialized() && isHorizontalAidingActive()) {
		_pos_ref.reproject(_state.pos(0), _state.pos(1), current_lat, current_lon);
		current_alt = -_state.pos(2) + _gps_alt_ref;
		current_pos_available = true;
	}

	// reinitialize map projection to latitude, longitude, altitude, and reset position
	_pos_ref.initReference(latitude, longitude, _time_last_imu);

	if (current_pos_available) {
		// reset horizontal position
		Vector2f position = _pos_ref.project(current_lat, current_lon);
		resetHorizontalPositionTo(position);

		// reset altitude
		_gps_alt_ref = altitude;
		resetVerticalPositionTo(_gps_alt_ref - current_alt);

	} else {
		// reset altitude
		_gps_alt_ref = altitude;
	}
}
```

### 调用方式

EKF的`setEkfGlobalOrigin()`函数可以通过以下方式调用：

1. **通过MAVLink命令**: `VEHICLE_CMD_SET_GPS_GLOBAL_ORIGIN`
2. **通过uORB主题**: 直接调用EKF模块接口
3. **在代码中直接调用**: 需要访问EKF实例

### MAVLink命令方式

```python
# VEHICLE_CMD_SET_GPS_GLOBAL_ORIGIN
connection.mav.command_long_send(
    connection.target_system,
    connection.target_component,
    mavutil.mavlink.MAV_CMD_SET_GPS_GLOBAL_ORIGIN,
    0,  # confirmation
    0,  # param1: 未使用
    0,  # param2: 未使用
    0,  # param3: 未使用
    0,  # param4: 未使用
    47.397742,  # param5: 纬度（度）
    8.545594,   # param6: 经度（度）
    488.0       # param7: 高度（米）
)
```

### 自动初始化时机

EKF会在首次收到有效GPS数据时自动初始化NED原点：

```63:82:src/modules/ekf2/EKF/gps_checks.cpp
	if (_filter_initialised && !_NED_origin_initialised && _gps_checks_passed) {
		// If we have good GPS data set the origin's WGS-84 position to the last gps fix
		const double lat = gps.lat * 1.0e-7;
		const double lon = gps.lon * 1.0e-7;

		if (!_pos_ref.isInitialized()) {
			_pos_ref.initReference(lat, lon, _time_last_imu);

			// if we are already doing aiding, correct for the change in position since the EKF started navigating
			if (isHorizontalAidingActive()) {
				double est_lat;
				double est_lon;
				_pos_ref.reproject(-_state.pos(0), -_state.pos(1), est_lat, est_lon);
				_pos_ref.initReference(est_lat, est_lon, _time_last_imu);
			}
		}

		// Take the current GPS height and subtract the filter height above origin to estimate the GPS height of the origin
		_gps_alt_ref = 1e-3f * (float)gps.alt + _state.pos(2);
		_NED_origin_initialised = true;
```

---

## 方法四：通过uORB主题直接发布

### 直接发布Home Position

可以创建一个测试工具或修改现有模块，直接发布`home_position`主题：

```cpp
#include <uORB/topics/home_position.h>
#include <uORB/Publication.hpp>

// 创建发布器
uORB::Publication<home_position_s> _home_pub{ORB_ID(home_position)};

// 手动设置Home Position
home_position_s home{};
home.timestamp = hrt_absolute_time();
home.lat = 47.397742;  // 纬度（度）
home.lon = 8.545594;   // 经度（度）
home.alt = 488.0f;     // 高度（米，AMSL）
home.valid_hpos = true;
home.valid_alt = true;
home.manual_home = true;

// 发布
_home_pub.publish(home);
```

### 直接发布GPS数据

也可以通过发布`vehicle_gps_position`主题来模拟GPS数据：

```cpp
#include <uORB/topics/vehicle_gps_position.h>
#include <uORB/PublicationMulti.hpp>

// 创建发布器
uORB::PublicationMulti<vehicle_gps_position_s> _gps_pub{ORB_ID(vehicle_gps_position)};

// 手动设置GPS数据
vehicle_gps_position_s gps{};
gps.timestamp = hrt_absolute_time();
gps.lat = 473977420;   // 纬度（1e-7度）
gps.lon = 85455940;    // 经度（1e-7度）
gps.alt = 488000;      // 高度（毫米）
gps.fix_type = 3;      // 3D fix
gps.eph = 0.5f;        // 水平精度
gps.epv = 0.8f;        // 垂直精度
gps.satellites_used = 16;

// 发布
_gps_pub.publish(gps);
```

---

## 代码实现示例

### 示例1：在GPS驱动中添加手动设置功能

在`GPS::run()`函数中添加参数控制：

```cpp
// 在GPS::run()函数开始处添加
int32_t manual_lat = 0;
int32_t manual_lon = 0;
int32_t manual_alt = 0;
bool use_manual_gps = false;

param_t param_manual_lat = param_find("GPS_MANUAL_LAT");
param_t param_manual_lon = param_find("GPS_MANUAL_LON");
param_t param_manual_alt = param_find("GPS_MANUAL_ALT");
param_t param_use_manual = param_find("GPS_USE_MANUAL");

if (param_manual_lat != PARAM_INVALID) {
    param_get(param_manual_lat, &manual_lat);
}
if (param_manual_lon != PARAM_INVALID) {
    param_get(param_manual_lon, &manual_lon);
}
if (param_manual_alt != PARAM_INVALID) {
    param_get(param_manual_alt, &manual_alt);
}
if (param_use_manual != PARAM_INVALID) {
    int32_t use_manual = 0;
    param_get(param_use_manual, &use_manual);
    use_manual_gps = (use_manual != 0);
}

// 在publish()调用前，如果启用手动GPS，则覆盖数据
if (use_manual_gps && manual_lat != 0 && manual_lon != 0) {
    _report_gps_pos.lat = manual_lat;
    _report_gps_pos.lon = manual_lon;
    _report_gps_pos.alt = manual_alt;
    _report_gps_pos.fix_type = 3;  // 3D fix
    _report_gps_pos.eph = 0.5f;
    _report_gps_pos.epv = 0.8f;
    _report_gps_pos.satellites_used = 16;
    _report_gps_pos.timestamp = hrt_absolute_time();
}
```

### 示例2：创建独立的测试工具模块

创建一个测试模块来手动设置GPS起点：

```cpp
// 文件：src/modules/test_gps_manual/test_gps_manual.cpp
#include <px4_platform_common/module.h>
#include <uORB/topics/vehicle_gps_position.h>
#include <uORB/PublicationMulti.hpp>
#include <uORB/topics/home_position.h>
#include <uORB/Publication.hpp>

class TestGpsManual : public ModuleBase<TestGpsManual>
{
public:
    TestGpsManual();
    ~TestGpsManual() = default;

    static int task_spawn(int argc, char *argv[]);
    void run() override;

private:
    uORB::PublicationMulti<vehicle_gps_position_s> _gps_pub{ORB_ID(vehicle_gps_position)};
    uORB::Publication<home_position_s> _home_pub{ORB_ID(home_position)};
};

TestGpsManual::TestGpsManual()
{
}

void TestGpsManual::run()
{
    // 设置目标位置（示例：苏黎世）
    const double lat = 47.397742;
    const double lon = 8.545594;
    const float alt = 488.0f;

    // 发布GPS数据
    vehicle_gps_position_s gps{};
    gps.timestamp = hrt_absolute_time();
    gps.lat = static_cast<int32_t>(lat * 1e7);
    gps.lon = static_cast<int32_t>(lon * 1e7);
    gps.alt = static_cast<int32_t>(alt * 1000);
    gps.fix_type = 3;
    gps.eph = 0.5f;
    gps.epv = 0.8f;
    gps.satellites_used = 16;
    _gps_pub.publish(gps);

    // 发布Home Position
    home_position_s home{};
    home.timestamp = hrt_absolute_time();
    home.lat = lat;
    home.lon = lon;
    home.alt = alt;
    home.valid_hpos = true;
    home.valid_alt = true;
    home.manual_home = true;
    _home_pub.publish(home);

    PX4_INFO("Manual GPS position set: lat=%.6f, lon=%.6f, alt=%.1f",
             lat, lon, alt);
}

int TestGpsManual::task_spawn(int argc, char *argv[])
{
    TestGpsManual *instance = new TestGpsManual();
    if (instance) {
        _object.store(instance);
        _task_id = task_id_is_work_queue;
        instance->run();
        return PX4_OK;
    }
    return PX4_ERROR;
}
```

---

## 注意事项

### 1. **数据单位转换**

- **GPS数据**：经纬度单位为1e-7度，高度单位为毫米
- **Home Position**：经纬度单位为度，高度单位为米
- **转换时注意精度**：避免截断误差

### 2. **依赖关系**

- **Home Position设置**：需要有效的本地位置参考（`local_pos.xy_global && local_pos.z_global`）
- **EKF初始化**：需要EKF已经初始化完成
- **GPS数据发布**：需要GPS驱动正常运行

### 3. **时机问题**

- **过早设置**：如果EKF或本地位置估计器未初始化，设置可能无效
- **过晚设置**：如果已经自动设置了Home Position，手动设置可能被覆盖

### 4. **参数检查**

- **COM_HOME_EN**：必须启用才能设置Home Position
- **GPS数据有效性**：确保fix_type、eph、epv等字段设置合理
- **坐标范围**：检查经纬度是否在有效范围内

### 5. **测试建议**

1. **先测试MAVLink命令方式**：最简单，无需修改代码
2. **验证Home Position**：使用`uorb top home_position`查看
3. **检查EKF原点**：使用`ekf2 status`查看NED原点是否设置
4. **测试返航功能**：验证RTL模式是否能正确返航

### 6. **常见问题**

**问题1**: Home Position设置后立即被覆盖
- **原因**：GPS驱动持续发布新的GPS数据，触发自动重新设置
- **解决**：需要禁用GPS数据的自动更新，或使用`manual_home`标志

**问题2**: EKF NED原点未设置
- **原因**：EKF需要GPS检查通过才能设置原点
- **解决**：确保GPS数据质量足够（fix_type >= 3, eph < 阈值）

**问题3**: 本地坐标不匹配
- **原因**：Home Position和NED原点不一致
- **解决**：确保两者使用相同的经纬度参考

---

## 总结

手动设置GPS定位起点有四种主要方法：

1. **MAVLink命令**（推荐）：最简单，无需修改代码，适合运行时设置
2. **修改GPS驱动**：直接控制GPS数据源，适合开发测试
3. **设置EKF原点**：影响导航系统，适合精确控制
4. **uORB主题发布**：灵活性高，适合创建测试工具

**建议使用顺序**：
1. 首先尝试MAVLink命令方式
2. 如果无法满足需求，再考虑修改代码
3. 开发测试时可以使用uORB主题发布方式

---

## 参考资料

- `src/modules/commander/Commander.cpp`: Home Position设置逻辑
- `src/modules/ekf2/EKF/ekf_helper.cpp`: EKF原点设置
- `src/modules/ekf2/EKF/gps_checks.cpp`: GPS数据检查和原点初始化
- `msg/home_position.msg`: Home Position消息定义
- `msg/sensor_gps.msg`: GPS传感器消息定义

