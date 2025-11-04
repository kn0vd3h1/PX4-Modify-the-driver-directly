# GPS传感器读取数据流程分析

## 文档信息

- **传感器类型**: GPS（全球定位系统）
- **接口类型**: UART/Serial、SPI
- **支持协议**: UBX、MTK、Ashtech、Emlid Reach、Femto、NMEA
- **文档版本**: v1.0
- **创建日期**: 2024

---

## 目录

1. [概述](#概述)
2. [驱动架构](#驱动架构)
3. [初始化流程](#初始化流程)
4. [主循环数据读取流程](#主循环数据读取流程)
5. [串口数据读取机制](#串口数据读取机制)
6. [数据解析流程（以UBX为例）](#数据解析流程以ubx为例)
7. [数据发布机制](#数据发布机制)
8. [关键代码解析](#关键代码解析)

---

## 概述

GPS驱动是PX4中负责接收和处理GPS定位数据的核心模块。通过串口（UART）或SPI接口与GPS模块通信，支持多种GPS协议（UBX、NMEA等），解析定位数据并发布到uORB系统中供其他模块使用。

### GPS驱动特点

- **多协议支持**：UBX（u-blox）、MTK、Ashtech、Emlid Reach、Femto、NMEA
- **多接口支持**：UART、SPI
- **双GPS支持**：主GPS和辅助GPS
- **实时数据解析**：采用状态机解析GPS协议数据包
- **数据发布**：通过uORB发布位置、速度、卫星信息等

---

## 驱动架构

### 代码结构

```
GPS驱动架构
├── gps.cpp                    # GPS主驱动类（GPS类）
├── gps.h                      # GPS类头文件定义
├── devices/                   # 各协议驱动实现
│   ├── src/
│   │   ├── ubx.cpp           # UBX协议驱动（u-blox）
│   │   ├── ubx.h             # UBX协议头文件
│   │   ├── nmea.cpp          # NMEA协议驱动
│   │   ├── mtk.cpp           # MTK协议驱动
│   │   ├── ashtech.cpp       # Ashtech协议驱动
│   │   ├── emlid_reach.cpp   # Emlid Reach协议驱动
│   │   ├── femto.cpp         # Femto协议驱动
│   │   └── gps_helper.h      # GPSHelper基类定义
│   └── definitions.h          # GPS相关定义
└── module.yaml                # 模块配置
```

### 核心类关系

```
GPS (主驱动类)
    ├── ModuleBase<GPS>        # PX4模块基类
    ├── device::Device         # 设备基类
    ├── GPSHelper*             # GPS协议解析器指针
    │   ├── GPSDriverUBX       # UBX协议解析器
    │   ├── GPSDriverNMEA      # NMEA协议解析器
    │   ├── GPSDriverMTK       # MTK协议解析器
    │   └── ...                # 其他协议解析器
    ├── sensor_gps_s           # GPS位置数据结构
    └── satellite_info_s       # 卫星信息数据结构
```

### GPS数据结构

GPS驱动主要使用以下数据结构：

- **sensor_gps_s**：GPS位置、速度、时间等完整数据
- **satellite_info_s**：卫星信息（可见卫星、信号强度等）
- **gps_inject_data_s**：RTCM校正数据注入

---

## 初始化流程

### 1. 模块启动入口

GPS模块通过`gps_main()`函数启动：

```cpp
int gps_main(int argc, char *argv[])
{
    return GPS::main(argc, argv);
}
```

### 2. 任务创建

```cpp
int GPS::task_spawn(int argc, char *argv[], Instance instance)
{
    px4_main_t entry_point;
    if (instance == Instance::Main) {
        entry_point = (px4_main_t)&run_trampoline;
    } else {
        entry_point = (px4_main_t)&run_trampoline_secondary;
    }

    int task_id = px4_task_spawn_cmd("gps", SCHED_DEFAULT,
                   SCHED_PRIORITY_SLOW_DRIVER, TASK_STACK_SIZE,
                   entry_point, (char *const *)argv);
    // ...
}
```

### 3. GPS对象创建

```290:349:src/drivers/gps/gps.cpp
GPS::GPS(const char *path, gps_driver_mode_t mode, GPSHelper::Interface interface, Instance instance,
	 unsigned configured_baudrate) :
	Device(MODULE_NAME),
	_configured_baudrate(configured_baudrate),
	_mode(mode),
	_interface(interface),
	_instance(instance)
{
	/* store port name */
	strncpy(_port, path, sizeof(_port) - 1);
	/* enforce null termination */
	_port[sizeof(_port) - 1] = '\0';

	_report_gps_pos.heading = NAN;
	_report_gps_pos.heading_offset = NAN;

	int32_t enable_sat_info = 0;
	param_get(param_find("GPS_SAT_INFO"), &enable_sat_info);

	/* create satellite info data object if requested */
	if (enable_sat_info) {
		_sat_info = new GPS_Sat_Info();
		_p_report_sat_info = &_sat_info->_data;
		memset(_p_report_sat_info, 0, sizeof(*_p_report_sat_info));
	}

	if (_interface == GPSHelper::Interface::UART) {
		set_device_bus_type(device::Device::DeviceBusType::DeviceBusType_SERIAL);

		char c = _port[strlen(_port) - 1]; // last digit of path (eg /dev/ttyS2)
		set_device_bus(atoi(&c));

	} else if (_interface == GPSHelper::Interface::SPI) {
		set_device_bus_type(device::Device::DeviceBusType::DeviceBusType_SPI);
	}

	if (_mode == gps_driver_mode_t::None) {
		// use parameter to select mode if not provided via CLI
		char protocol_param_name[16];
		snprintf(protocol_param_name, sizeof(protocol_param_name), "GPS_%i_PROTOCOL", (int)_instance + 1);
		int32_t protocol = 0;
		param_get(param_find(protocol_param_name), &protocol);

		switch (protocol) {
		case 1: _mode = gps_driver_mode_t::UBX; break;
#ifndef CONSTRAINED_FLASH

		case 2: _mode = gps_driver_mode_t::MTK; break;

		case 3: _mode = gps_driver_mode_t::ASHTECH; break;

		case 4: _mode = gps_driver_mode_t::EMLIDREACH; break;

		case 5: _mode = gps_driver_mode_t::FEMTOMES; break;

		case 6: _mode = gps_driver_mode_t::NMEA; break;
#endif // CONSTRAINED_FLASH
		}
	}
```

### 4. run()函数主循环初始化

```717:873:src/drivers/gps/gps.cpp
void
GPS::run()
{
	param_t handle = param_find("GPS_YAW_OFFSET");
	float heading_offset = 0.f;

	if (handle != PARAM_INVALID) {
		param_get(handle, &heading_offset);
		heading_offset = matrix::wrap_pi(math::radians(heading_offset));
	}

	int32_t gps_ubx_dynmodel = 7; // default to 7: airborne with <2g acceleration
	handle = param_find("GPS_UBX_DYNMODEL");

	if (handle != PARAM_INVALID) {
		param_get(handle, &gps_ubx_dynmodel);
	}

	handle = param_find("GPS_UBX_MODE");

	GPSDriverUBX::UBXMode ubx_mode{GPSDriverUBX::UBXMode::Normal};

	if (handle != PARAM_INVALID) {
		int32_t gps_ubx_mode = 0;
		param_get(handle, &gps_ubx_mode);

		if (gps_ubx_mode == 1) { // heading
			if (_instance == Instance::Main) {
				ubx_mode = GPSDriverUBX::UBXMode::RoverWithMovingBase;

			} else {
				ubx_mode = GPSDriverUBX::UBXMode::MovingBase;
			}

		} else if (gps_ubx_mode == 2) {
			ubx_mode = GPSDriverUBX::UBXMode::MovingBase;

		} else if (gps_ubx_mode == 3) {
			if (_instance == Instance::Main) {
				ubx_mode = GPSDriverUBX::UBXMode::RoverWithMovingBaseUART1;

			} else {
				ubx_mode = GPSDriverUBX::UBXMode::MovingBaseUART1;
			}

		} else if (gps_ubx_mode == 4) {
			ubx_mode = GPSDriverUBX::UBXMode::MovingBaseUART1;
		}
	}

	int32_t gnssSystemsParam = static_cast<int32_t>(GPSHelper::GNSSSystemsMask::RECEIVER_DEFAULTS);

	if (_instance == Instance::Main) {
		handle = param_find("GPS_1_GNSS");
		param_get(handle, &gnssSystemsParam);

	} else if (_instance == Instance::Secondary) {
		handle = param_find("GPS_2_GNSS");
		param_get(handle, &gnssSystemsParam);
	}

	initializeCommunicationDump();

	uint64_t last_rate_measurement = hrt_absolute_time();
	unsigned last_rate_count = 0;

	/* loop handling received serial bytes and also configuring in between */
	while (!should_exit()) {
		if (_helper != nullptr) {
			delete (_helper);
			_helper = nullptr;
		}

		if (_serial_fd < 0) {
			/* open the serial port */
			_serial_fd = ::open(_port, O_RDWR | O_NOCTTY);

			if (_serial_fd < 0) {
				PX4_ERR("failed to open %s err: %d", _port, errno);
				px4_sleep(1);
				continue;
			}

#ifdef __PX4_LINUX

			if (_interface == GPSHelper::Interface::SPI) {
				int spi_speed = 1000000; // make sure the bus speed is not too high (required on RPi)
				int status_value = ::ioctl(_serial_fd, SPI_IOC_WR_MAX_SPEED_HZ, &spi_speed);

				if (status_value < 0) {
					PX4_ERR("SPI_IOC_WR_MAX_SPEED_HZ failed for %s (%d)", _port, errno);
				}

				status_value = ::ioctl(_serial_fd, SPI_IOC_RD_MAX_SPEED_HZ, &spi_speed);

				if (status_value < 0) {
					PX4_ERR("SPI_IOC_RD_MAX_SPEED_HZ failed for %s (%d)", _port, errno);
				}
			}

#endif /* __PX4_LINUX */
		}

		switch (_mode) {
		case gps_driver_mode_t::None:
			_mode = gps_driver_mode_t::UBX;

		/* FALLTHROUGH */
		case gps_driver_mode_t::UBX:
			_helper = new GPSDriverUBX(_interface, &GPS::callback, this, &_report_gps_pos, _p_report_sat_info,
						   gps_ubx_dynmodel, heading_offset, ubx_mode);
			set_device_type(DRV_GPS_DEVTYPE_UBX);
			break;
#ifndef CONSTRAINED_FLASH

		case gps_driver_mode_t::MTK:
			_helper = new GPSDriverMTK(&GPS::callback, this, &_report_gps_pos);
			set_device_type(DRV_GPS_DEVTYPE_MTK);
			break;

		case gps_driver_mode_t::ASHTECH:
			_helper = new GPSDriverAshtech(&GPS::callback, this, &_report_gps_pos, _p_report_sat_info, heading_offset);
			set_device_type(DRV_GPS_DEVTYPE_ASHTECH);
			break;

		case gps_driver_mode_t::EMLIDREACH:
			_helper = new GPSDriverEmlidReach(&GPS::callback, this, &_report_gps_pos, _p_report_sat_info);
			set_device_type(DRV_GPS_DEVTYPE_EMLID_REACH);
			break;

		case gps_driver_mode_t::FEMTOMES:
			_helper = new GPSDriverFemto(&GPS::callback, this, &_report_gps_pos, _p_report_sat_info, heading_offset);
			set_device_type(DRV_GPS_DEVTYPE_FEMTOMES);
			break;

		case gps_driver_mode_t::NMEA:
			_helper = new GPSDriverNMEA(&GPS::callback, this, &_report_gps_pos, _p_report_sat_info, heading_offset);
			set_device_type(DRV_GPS_DEVTYPE_NMEA);
			break;
#endif // CONSTRAINED_FLASH

		default:
			break;
		}

		_baudrate = _configured_baudrate;
		GPSHelper::GPSConfig gpsConfig{};
		gpsConfig.gnss_systems = static_cast<GPSHelper::GNSSSystemsMask>(gnssSystemsParam);

		if (_instance == Instance::Main && _dump_communication_mode == gps_dump_comm_mode_t::RTCM) {
			gpsConfig.output_mode = GPSHelper::OutputMode::GPSAndRTCM;

		} else {
			gpsConfig.output_mode = GPSHelper::OutputMode::GPS;
		}

		if (_helper && _helper->configure(_baudrate, gpsConfig) == 0) {
```

初始化流程总结：

1. **读取参数**：GPS_YAW_OFFSET、GPS_UBX_DYNMODEL、GPS_UBX_MODE等
2. **打开串口**：使用`open()`打开GPS设备文件（如`/dev/ttyS2`）
3. **创建协议驱动**：根据`_mode`创建对应的协议解析器（UBX、NMEA等）
4. **配置GPS**：调用`_helper->configure()`配置GPS模块（波特率、输出消息等）

---

## 主循环数据读取流程

### GPS主循环数据读取流程图

```mermaid
graph TD
    A[GPS::run 主循环开始] --> B{是否退出?}
    B -->|是| Z[退出循环]
    B -->|否| C[调用 _helper->receive timeout]

    C --> D[GPSDriverUBX::receive]
    D --> E[循环读取数据]
    E --> F[调用 read buf, timeout]
    F --> G[GPS::callback readDeviceData]
    G --> H[GPS::pollOrRead]

    H --> I[使用poll轮询串口]
    I --> J{有数据?}
    J -->|否| K[等待或超时]
    K --> L{超时?}
    L -->|是| M[返回-1]
    L -->|否| I

    J -->|是| N[等待32字节数据]
    N --> O[read串口数据]
    O --> P[返回读取字节数]
    P --> Q[逐字节调用parseChar]

    Q --> R[UBX状态机解析]
    R --> S{解析完成?}
    S -->|否| E
    S -->|是| T[payloadRxDone处理消息]

    T --> U[填充 _report_gps_pos]
    U --> V[设置 _got_posllh/_got_velned]
    V --> W[返回handled标志]
    W --> X{handled & 1?}

    X -->|是| Y1[publish GPS位置]
    X -->|否| Y2{handled & 2?}
    Y2 -->|是| Y3[publishSatelliteInfo]
    Y2 -->|否| Y4[继续循环]
    Y1 --> Y4
    Y3 --> Y4

    Y4 --> AA{每5秒?}
    AA -->|是| AB[计算更新率统计]
    AA -->|否| AC[更新健康状态]
    AB --> AC
    AC --> B

    M --> AD[设置_healthy=false]
    AD --> B

    style A fill:#e1f5ff
    style Z fill:#ffe1e1
    style Y1 fill:#e1ffe1
    style Y3 fill:#e1ffe1
    style T fill:#fff5e1
    style R fill:#fff5e1
```

### 数据流向图

```
┌─────────────────────────────────────────────────────────────────┐
│                     GPS主循环数据读取流程                        │
└─────────────────────────────────────────────────────────────────┘

    GPS模块 (串口/SPI)
            │
            ▼
    ┌──────────────────┐
    │  pollOrRead()    │  ← 使用poll()非阻塞轮询，等待32字节数据
    │  - poll()轮询    │
    │  - read()读取    │
    └──────────────────┘
            │
            ▼
    ┌──────────────────┐
    │  receive()      │  ← 协议驱动的接收循环
    │  - 循环调用read()│
    └──────────────────┘
            │
            ▼
    ┌──────────────────┐
    │  parseChar()     │  ← 逐字节解析，状态机
    │  状态机解析      │
    └──────────────────┘
            │
            ▼
    ┌──────────────────┐
    │  payloadRxDone() │  ← 处理完整消息
    │  - NAV-PVT       │
    │  - NAV-POSLLH    │
    │  - NAV-VELNED    │
    └──────────────────┘
            │
            ▼
    ┌──────────────────┐
    │  填充数据结构    │
    │  _report_gps_pos │
    └──────────────────┘
            │
            ▼
    ┌──────────────────┐
    │  publish()       │  ← 发布到uORB
    │  vehicle_gps_    │
    │  position主题    │
    └──────────────────┘
            │
            ▼
        其他模块订阅使用
```

### run()函数主循环

```916:990:src/drivers/gps/gps.cpp
			int helper_ret;
			unsigned receive_timeout = TIMEOUT_5HZ;

			if ((ubx_mode == GPSDriverUBX::UBXMode::RoverWithMovingBase)
			    || (ubx_mode == GPSDriverUBX::UBXMode::RoverWithMovingBaseUART1)) {
				/* The MB rover will wait as long as possible to compute a navigation solution,
				 * possibly lowering the navigation rate all the way to 1 Hz while doing so. */
				receive_timeout = TIMEOUT_1HZ;
			}

			while ((helper_ret = _helper->receive(receive_timeout)) > 0 && !should_exit()) {

				if (helper_ret & 1) {
					publish();

					last_rate_count++;
				}

				if (_p_report_sat_info && (helper_ret & 2)) {
					publishSatelliteInfo();
				}

				reset_if_scheduled();

				/* measure update rate every 5 seconds */
				if (hrt_absolute_time() - last_rate_measurement > RATE_MEASUREMENT_PERIOD) {
					float dt = (float)((hrt_absolute_time() - last_rate_measurement)) / 1000000.0f;
					_rate = last_rate_count / dt;
					_rate_rtcm_injection = _last_rate_rtcm_injection_count / dt;
					_rate_reading = _num_bytes_read / dt;
					last_rate_measurement = hrt_absolute_time();
					last_rate_count = 0;
					_last_rate_rtcm_injection_count = 0;
					_num_bytes_read = 0;
					_helper->storeUpdateRates();
					_helper->resetUpdateRates();
				}

				if (!_healthy) {
					// Helpful for debugging, but too verbose for normal ops
//						const char *mode_str = "unknown";
//
//						switch (_mode) {
//						case gps_driver_mode_t::UBX:
//							mode_str = "UBX";
//							break;
//
//						case gps_driver_mode_t::MTK:
//							mode_str = "MTK";
//							break;
//
//						case gps_driver_mode_t::ASHTECH:
//							mode_str = "ASHTECH";
//							break;
//
//						case gps_driver_mode_t::EMLIDREACH:
//							mode_str = "EMLID REACH";
//							break;
//
//						default:
//							break;
//						}
//
//						PX4_WARN("module found: %s", mode_str);
					_healthy = true;
				}
			}

			if (_healthy) {
				_healthy = false;
				_rate = 0.0f;
				_rate_rtcm_injection = 0.0f;
			}
		}
```

主循环流程：

1. **调用receive()**：调用协议驱动的`receive()`方法接收数据
2. **检查返回值**：
   - `helper_ret & 1`：有GPS位置数据，调用`publish()`发布
   - `helper_ret & 2`：有卫星信息，调用`publishSatelliteInfo()`发布
3. **统计更新率**：每5秒计算一次数据更新率
4. **健康状态管理**：根据数据接收情况更新健康状态

---

## 串口数据读取机制

### pollOrRead()函数

```438:506:src/drivers/gps/gps.cpp
int GPS::pollOrRead(uint8_t *buf, size_t buf_length, int timeout)
{
	handleInjectDataTopic();

#if !defined(__PX4_QURT)

	/* For non QURT, use the usual polling. */

	//Poll only for the serial data. In the same thread we also need to handle orb messages,
	//so ideally we would poll on both, the serial fd and orb subscription. Unfortunately the
	//two pollings use different underlying mechanisms (at least under posix), which makes this
	//impossible. Instead we limit the maximum polling interval and regularly check for new orb
	//messages.
	//FIXME: add a unified poll() API
	const int max_timeout = 50;

	pollfd fds[1];
	fds[0].fd = _serial_fd;
	fds[0].events = POLLIN;

	int ret = poll(fds, sizeof(fds) / sizeof(fds[0]), math::min(max_timeout, timeout));

	if (ret > 0) {
		/* if we have new data from GPS, go handle it */
		if (fds[0].revents & POLLIN) {
			/*
			 * We are here because poll says there is some data, so this
			 * won't block even on a blocking device. But don't read immediately
			 * by 1-2 bytes, wait for some more data to save expensive read() calls.
			 * If we have all requested data available, read it without waiting.
			 * If more bytes are available, we'll go back to poll() again.
			 */
			const unsigned character_count = 32; // minimum bytes that we want to read
			unsigned baudrate = _baudrate == 0 ? 115200 : _baudrate;
			const unsigned sleeptime = character_count * 1000000 / (baudrate / 10);

#ifdef __PX4_NUTTX
			int err = 0;
			int bytes_available = 0;
			err = ::ioctl(_serial_fd, FIONREAD, (unsigned long)&bytes_available);

			if (err != 0 || bytes_available < (int)character_count) {
				px4_usleep(sleeptime);
			}

#else
			px4_usleep(sleeptime);
#endif

			ret = ::read(_serial_fd, buf, buf_length);

			if (ret > 0) {
				_num_bytes_read += ret;
			}

		} else {
			ret = -1;
		}
	}

	return ret;

#else
	/* For QURT, just use read for now, since this doesn't block, we need to slow it down
	 * just a bit. */
	px4_usleep(10000);
	return ::read(_serial_fd, buf, buf_length);
#endif
}
```

**关键机制**：

1. **使用poll()非阻塞轮询**：避免阻塞，同时处理其他消息
2. **批量读取优化**：等待至少32字节数据再读取，减少系统调用
3. **超时控制**：最大超时50ms，避免长时间阻塞
4. **统计读取字节数**：记录`_num_bytes_read`用于统计

### 回调机制

GPS驱动通过回调函数与协议驱动通信：

```375:436:src/drivers/gps/gps.cpp
int GPS::callback(GPSCallbackType type, void *data1, int data2, void *user)
{
	GPS *gps = (GPS *)user;

	timespec rtc_system_time;

	switch (type) {
	case GPSCallbackType::readDeviceData: {
			int timeout;
			memcpy(&timeout, data1, sizeof(timeout));
			int num_read = gps->pollOrRead((uint8_t *)data1, data2, timeout);

			if (num_read > 0) {
				gps->dumpGpsData((uint8_t *)data1, (size_t)num_read, gps_dump_comm_mode_t::Full, false);
			}

			return num_read;
		}

	case GPSCallbackType::writeDeviceData:
		gps->dumpGpsData((uint8_t *)data1, (size_t)data2, gps_dump_comm_mode_t::Full, true);

		return ::write(gps->_serial_fd, data1, (size_t)data2);

	case GPSCallbackType::setBaudrate:
		return gps->setBaudrate(data2);

	case GPSCallbackType::gotRTCMMessage:
		gps->publishRTCMCorrections((uint8_t *)data1, (size_t)data2);
		gps->dumpGpsData((uint8_t *)data1, (size_t)data2, gps_dump_comm_mode_t::RTCM, false);
		break;

	case GPSCallbackType::gotRelativePositionMessage:
		if (data1 && data2 == sizeof(sensor_gnss_relative_s)) {
			gps->publishRelativePosition(*static_cast<sensor_gnss_relative_s *>(data1));
		}

		break;

	case GPSCallbackType::surveyInStatus:
		/* not used */
		break;

	case GPSCallbackType::setClock:

		px4_clock_gettime
```

回调类型包括：
- **readDeviceData**：读取设备数据
- **writeDeviceData**：写入设备数据
- **setBaudrate**：设置波特率
- **gotRTCMMessage**：收到RTCM消息
- **gotRelativePositionMessage**：收到相对位置消息

---

## 数据解析流程（以UBX为例）

### UBX协议receive()函数

```1010:1065:src/drivers/gps/devices/src/ubx.cpp
int	// -1 = error, 0 = no message handled, 1 = message handled, 2 = sat info message handled
GPSDriverUBX::receive(unsigned timeout)
{
	uint8_t buf[GPS_READ_BUFFER_SIZE];

	/* timeout additional to poll */
	gps_abstime time_started = gps_absolute_time();

	int handled = 0;

	while (true) {
		bool ready_to_return = _configured ? (_got_posllh && _got_velned) : handled;

		/* Wait for only UBX_PACKET_TIMEOUT if something already received. */
		int ret = read(buf, sizeof(buf), ready_to_return ? UBX_PACKET_TIMEOUT : timeout);

		if (ret < 0) {
			/* something went wrong when polling or reading */
			UBX_WARN("ubx poll_or_read err");
			return -1;

		} else if (ret == 0) {
			/* return success if ready */
			if (ready_to_return) {
				_got_posllh = false;
				_got_velned = false;
				return handled;
			}

		} else {
			//UBX_DEBUG("read %d bytes", ret);

			/* pass received bytes to the packet decoder */
			for (int i = 0; i < ret; i++) {
				handled |= parseChar(buf[i]);
				//UBX_DEBUG("parsed %d: 0x%x", i, buf[i]);
			}

			if (_interface == Interface::SPI) {
				if (buf[ret - 1] == 0xff) {
					if (ready_to_return) {
						_got_posllh = false;
						_got_velned = false;
						return handled;
					}
				}
			}
		}

		/* abort after timeout if no useful packets received */
		if (time_started + timeout * 1000 < gps_absolute_time()) {
			UBX_DEBUG("timed out, returning");
			return -1;
		}
	}
}
```

**receive()流程**：

1. **循环读取**：持续读取串口数据直到超时
2. **逐字节解析**：对每个字节调用`parseChar()`
3. **返回条件**：
   - 已配置且收到位置和速度消息：返回handled
   - 超时：返回-1
   - 已收到数据且准备返回：返回handled

### UBX协议parseChar()状态机

```1067:1216:src/drivers/gps/devices/src/ubx.cpp
int	// 0 = decoding, 1 = message handled, 2 = sat info message handled
GPSDriverUBX::parseChar(const uint8_t b)
{
	int ret = 0;

	switch (_decode_state) {

	/* Expecting Sync1 */
	case UBX_DECODE_SYNC1:
		if (b == UBX_SYNC1) {	// Sync1 found --> expecting Sync2
			UBX_TRACE_PARSER("A");
			_decode_state = UBX_DECODE_SYNC2;

		} else if (b == RTCM3_PREAMBLE && _rtcm_parsing) {
			UBX_TRACE_PARSER("RTCM");
			_decode_state = UBX_DECODE_RTCM3;
			_rtcm_parsing->addByte(b);
		}

		break;

	/* Expecting Sync2 */
	case UBX_DECODE_SYNC2:
		if (b == UBX_SYNC2) {	// Sync2 found --> expecting Class
			UBX_TRACE_PARSER("B");
			_decode_state = UBX_DECODE_CLASS;

		} else {		// Sync1 not followed by Sync2: reset parser
			decodeInit();
		}

		break;

	/* Expecting Class */
	case UBX_DECODE_CLASS:
		UBX_TRACE_PARSER("C");
		addByteToChecksum(b);  // checksum is calculated for everything except Sync and Checksum bytes
		_rx_msg = b;
		_decode_state = UBX_DECODE_ID;
		break;

	/* Expecting ID */
	case UBX_DECODE_ID:
		UBX_TRACE_PARSER("D");
		addByteToChecksum(b);
		_rx_msg |= b << 8;
		_decode_state = UBX_DECODE_LENGTH1;
		break;

	/* Expecting first length byte */
	case UBX_DECODE_LENGTH1:
		UBX_TRACE_PARSER("E");
		addByteToChecksum(b);
		_rx_payload_length = b;
		_decode_state = UBX_DECODE_LENGTH2;
		break;

	/* Expecting second length byte */
	case UBX_DECODE_LENGTH2:
		UBX_TRACE_PARSER("F");
		addByteToChecksum(b);
		_rx_payload_length |= b << 8;	// calculate payload size

		if (payloadRxInit() != 0) {	// start payload reception
			// payload will not be handled, discard message
			decodeInit();

		} else {
			_decode_state = (_rx_payload_length > 0) ? UBX_DECODE_PAYLOAD : UBX_DECODE_CHKSUM1;
		}

		break;

	/* Expecting payload */
	case UBX_DECODE_PAYLOAD:
		UBX_TRACE_PARSER(".");
		addByteToChecksum(b);

		switch (_rx_msg) {
		case UBX_MSG_NAV_SAT:
			ret = payloadRxAddNavSat(b);	// add a NAV-SAT payload byte
			break;

		case UBX_MSG_NAV_SVINFO:
			ret = payloadRxAddNavSvinfo(b);	// add a NAV-SVINFO payload byte
			break;

		case UBX_MSG_MON_VER:
			ret = payloadRxAddMonVer(b);	// add a MON-VER payload byte
			break;

		default:
			ret = payloadRxAdd(b);		// add a payload byte
			break;
		}

		if (ret < 0) {
			// payload not handled, discard message
			decodeInit();

		} else if (ret > 0) {
			// payload complete, expecting checksum
			_decode_state = UBX_DECODE_CHKSUM1;

		} else {
			// expecting more payload, stay in state UBX_DECODE_PAYLOAD
		}

		ret = 0;
		break;

	/* Expecting first checksum byte */
	case UBX_DECODE_CHKSUM1:
		if (_rx_ck_a != b) {
			UBX_DEBUG("ubx checksum err");
			decodeInit();

		} else {
			_decode_state = UBX_DECODE_CHKSUM2;
		}

		break;

	/* Expecting second checksum byte */
	case UBX_DECODE_CHKSUM2:
		if (_rx_ck_b != b) {
			UBX_DEBUG("ubx checksum err");

		} else {
			ret = payloadRxDone();	// finish payload processing
		}

		decodeInit();
		break;

	case UBX_DECODE_RTCM3:
		if (_rtcm_parsing->addByte(b)) {
			//UBX_DEBUG("got RTCM message with length %i", static_cast<int>(_rtcm_parsing->messageLength()));
			gotRTCMMessage(_rtcm_parsing->message(), _rtcm_parsing->messageLength());
			decodeInit();
		}

		break;

	default:
		break;
	}

	return ret;
}
```

**UBX协议状态机**：

1. **UBX_DECODE_SYNC1**：等待同步字节1（0xB5）
2. **UBX_DECODE_SYNC2**：等待同步字节2（0x62）
3. **UBX_DECODE_CLASS**：接收消息类（Class）
4. **UBX_DECODE_ID**：接收消息ID
5. **UBX_DECODE_LENGTH1/2**：接收长度（2字节）
6. **UBX_DECODE_PAYLOAD**：接收载荷数据
7. **UBX_DECODE_CHKSUM1/2**：验证校验和
8. **payloadRxDone()**：处理完整消息

### UBX消息处理（以NAV-PVT为例）

```1764:1873:src/drivers/gps/devices/src/ubx.cpp
int	// 0 = no message handled, 1 = message handled, 2 = sat info message handled
GPSDriverUBX::payloadRxDone()
{
	int ret = 0;

	// return if no message handled
	if (_rx_state != UBX_RXMSG_HANDLE) {
		return ret;
	}

	// handle message
	switch (_rx_msg) {

	case UBX_MSG_NAV_PVT:
		UBX_TRACE_RXMSG("Rx NAV-PVT");

		//Check if position fix flag is good
		if ((_buf.payload_rx_nav_pvt.flags & UBX_RX_NAV_PVT_FLAGS_GNSSFIXOK) == 1) {
			_gps_position->fix_type		 = _buf.payload_rx_nav_pvt.fixType;

			if (_buf.payload_rx_nav_pvt.flags & UBX_RX_NAV_PVT_FLAGS_DIFFSOLN) {
				_gps_position->fix_type = 4; //DGPS
			}

			uint8_t carr_soln = _buf.payload_rx_nav_pvt.flags >> 6;

			if (carr_soln == 1) {
				_gps_position->fix_type = 5; //Float RTK

			} else if (carr_soln == 2) {
				_gps_position->fix_type = 6; //Fixed RTK
			}

			_gps_position->vel_ned_valid = true;

		} else {
			_gps_position->fix_type		 = 0;
			_gps_position->vel_ned_valid = false;
		}

		_gps_position->satellites_used	= _buf.payload_rx_nav_pvt.numSV;

		_gps_position->lat		= _buf.payload_rx_nav_pvt.lat;
		_gps_position->lon		= _buf.payload_rx_nav_pvt.lon;
		_gps_position->alt		= _buf.payload_rx_nav_pvt.hMSL;
		_gps_position->alt_ellipsoid	= _buf.payload_rx_nav_pvt.height;

		_gps_position->eph		= static_cast<float>(_buf.payload_rx_nav_pvt.hAcc) * 1e-3f;
		_gps_position->epv		= static_cast<float>(_buf.payload_rx_nav_pvt.vAcc) * 1e-3f;
		_gps_position->s_variance_m_s	= static_cast<float>(_buf.payload_rx_nav_pvt.sAcc) * 1e-3f;

		_gps_position->vel_m_s		= static_cast<float>(_buf.payload_rx_nav_pvt.gSpeed) * 1e-3f;

		_gps_position->vel_n_m_s	= static_cast<float>(_buf.payload_rx_nav_pvt.velN) * 1e-3f;
		_gps_position->vel_e_m_s	= static_cast<float>(_buf.payload_rx_nav_pvt.velE) * 1e-3f;
		_gps_position->vel_d_m_s	= static_cast<float>(_buf.payload_rx_nav_pvt.velD) * 1e-3f;

		_gps_position->cog_rad		= static_cast<float>(_buf.payload_rx_nav_pvt.headMot) * M_DEG_TO_RAD_F * 1e-5f;
		_gps_position->c_variance_rad	= static_cast<float>(_buf.payload_rx_nav_pvt.headAcc) * M_DEG_TO_RAD_F * 1e-5f;

		//Check if time and date fix flags are good
		if ((_buf.payload_rx_nav_pvt.valid & UBX_RX_NAV_PVT_VALID_VALIDDATE)
		    && (_buf.payload_rx_nav_pvt.valid & UBX_RX_NAV_PVT_VALID_VALIDTIME)
		    && (_buf.payload_rx_nav_pvt.valid & UBX_RX_NAV_PVT_VALID_FULLYRESOLVED)) {
			/* convert to unix timestamp */
			tm timeinfo{};
			timeinfo.tm_year	= _buf.payload_rx_nav_pvt.year - 1900;
			timeinfo.tm_mon		= _buf.payload_rx_nav_pvt.month - 1;
			timeinfo.tm_mday	= _buf.payload_rx_nav_pvt.day;
			timeinfo.tm_hour	= _buf.payload_rx_nav_pvt.hour;
			timeinfo.tm_min		= _buf.payload_rx_nav_pvt.min;
			timeinfo.tm_sec		= _buf.payload_rx_nav_pvt.sec;

#ifndef NO_MKTIME
			time_t epoch = mktime(&timeinfo);

			if (epoch > GPS_EPOCH_SECS) {
				// FMUv2+ boards have a hardware RTC, but GPS helps us to configure it
				// and control its drift. Since we rely on the HRT for our monotonic
				// clock, updating it from time to time is safe.

				timespec ts{};
				ts.tv_sec = epoch;
				ts.tv_nsec = _buf.payload_rx_nav_pvt.nano;

				setClock(ts);

				_gps_position->time_utc_usec = static_cast<uint64_t>(epoch) * 1000000ULL;
				_gps_position->time_utc_usec += _buf.payload_rx_nav_pvt.nano / 1000;

			} else {
				_gps_position->time_utc_usec = 0;
			}

#else
			_gps_position->time_utc_usec = 0;
#endif
		}

		_gps_position->timestamp = gps_absolute_time();
		_last_timestamp_time = _gps_position->timestamp;

		_rate_count_vel++;
		_rate_count_lat_lon++;

		_got_posllh = true;
		_got_velned = true;

		ret = 1;
		break;
```

**NAV-PVT消息处理**：

1. **解析定位类型**：根据flags确定fix_type（无定位、2D、3D、DGPS、RTK等）
2. **提取位置数据**：纬度、经度、高度
3. **提取速度数据**：NED速度、地面速度
4. **提取精度数据**：水平精度（eph）、垂直精度（epv）、速度精度
5. **时间同步**：解析GPS时间并同步系统时钟
6. **设置标志**：`_got_posllh`、`_got_velned`表示收到完整数据

---

## 数据发布机制

### publish()函数

```1141:1152:src/drivers/gps/gps.cpp
GPS::publish()
{
	if (_instance == Instance::Main || _is_gps_main_advertised.load()) {
		_report_gps_pos.device_id = get_device_id();

		_report_gps_pos_pub.publish(_report_gps_pos);
		// Heading/yaw data can be updated at a lower rate than the other navigation data.
		// The uORB message definition requires this data to be set to a NAN if no new valid data is available.
		_report_gps_pos.heading = NAN;
		_is_gps_main_advertised.store(true);
	}
}
```

**发布流程**：

1. **检查实例**：主GPS或已发布过的主GPS
2. **设置设备ID**：`device_id = get_device_id()`
3. **发布uORB消息**：发布到`vehicle_gps_position`主题
4. **重置heading**：设为NAN（如果未更新）

### publishSatelliteInfo()函数

```1154:1165:src/drivers/gps/gps.cpp
void
GPS::publishSatelliteInfo()
{
	if (_instance == Instance::Main) {
		if (_p_report_sat_info != nullptr) {
			_report_sat_info_pub.publish(*_p_report_sat_info);
		}

	} else {
		//we don't publish satellite info for the secondary gps
	}
}
```

**卫星信息发布**：仅主GPS发布卫星信息，辅助GPS不发布。

### 发布的数据结构

GPS驱动发布的主要uORB消息：

1. **vehicle_gps_position**（sensor_gps_s）：
   - 位置：纬度、经度、高度
   - 速度：NED速度、地面速度
   - 精度：水平精度、垂直精度、速度精度
   - 时间：UTC时间戳
   - 定位类型：fix_type
   - 卫星数：satellites_used

2. **satellite_info**（satellite_info_s）：
   - 可见卫星数
   - 各卫星的SNR、仰角、方位角等

---

## 关键代码解析

### 1. 数据读取优化

```cpp
// 等待至少32字节数据再读取，减少系统调用
const unsigned character_count = 32;
unsigned baudrate = _baudrate == 0 ? 115200 : _baudrate;
const unsigned sleeptime = character_count * 1000000 / (baudrate / 10);
px4_usleep(sleeptime);
```

**优化原理**：根据波特率计算等待时间，确保读取到足够的数据，避免频繁的小数据读取。

### 2. 状态机解析

UBX协议使用状态机逐字节解析，确保数据完整性：
- 同步字节验证
- 长度验证
- 校验和验证
- 只有完整且正确的消息才会被处理

### 3. 回调机制

GPS驱动通过回调函数实现平台无关的通信：
- **readDeviceData**：协议驱动需要读取数据时调用
- **writeDeviceData**：协议驱动需要写入数据时调用
- **setBaudrate**：协议驱动需要改变波特率时调用

### 4. 多协议支持

通过策略模式支持多种GPS协议：
- 统一的`GPSHelper`基类接口
- 各协议实现`receive()`、`configure()`等方法
- 运行时根据配置创建对应的协议驱动

### 5. 双GPS支持

- **主GPS**：发布位置和卫星信息
- **辅助GPS**：仅发布位置数据，用于双GPS融合

---

## 总结

GPS驱动采用以下设计模式：

1. **分层架构**：GPS类（设备管理） + GPSHelper（协议解析）
2. **状态机解析**：逐字节解析协议数据包
3. **回调机制**：平台无关的设备访问
4. **非阻塞读取**：使用poll()实现高效的数据读取
5. **多协议支持**：通过策略模式支持多种GPS协议

整个数据流程：

```
GPS模块 → 串口/SPI → pollOrRead() → receive() → parseChar()
→ payloadRxDone() → publish() → uORB主题 → 其他模块订阅
```

---

## 参考资料

- PX4 GPS驱动源码：`src/drivers/gps/`
- UBX协议规范：u-blox官方文档
- NMEA协议规范：NMEA 0183标准

