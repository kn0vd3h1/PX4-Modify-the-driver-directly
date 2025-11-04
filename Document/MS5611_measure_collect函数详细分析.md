# MS5611 measure() 和 collect() 函数详细分析文档

## 文档信息

- **文档版本**: v1.0
- **创建日期**: 2024
- **文件位置**: `src/drivers/barometer/ms5611/`
- **核心函数**: `measure()` 和 `collect()`

---

## 目录

1. [函数概述](#函数概述)
2. [状态机主循环 RunImpl()](#状态机主循环-runimpl)
3. [measure() 函数详解](#measure-函数详解)
4. [collect() 函数详解](#collect-函数详解)
5. [底层接口实现](#底层接口实现)
6. [调用关系图](#调用关系图)

---

## 函数概述

### 核心函数作用

- **`measure()`**: 发送转换命令给传感器，启动温度或压力的ADC转换
- **`collect()`**: 读取转换完成的ADC原始数据，进行数据处理和温度补偿，最终发布uORB消息

### 函数调用关系

```
RunImpl() (状态机主循环)
    ├─→ measure()    ──► 发送转换命令（温度/压力）
    └─→ collect()    ──► 读取ADC数据并处理
```

---

## 状态机主循环 RunImpl()

**文件位置**: `src/drivers/barometer/ms5611/ms5611.cpp` (160-213行)

```cpp
void
MS5611::RunImpl()
{
	int ret;
	unsigned dummy;

	/* collection phase? */
	// 判断当前是否处于采集阶段
	if (_collect_phase) {

		/* perform collection */
		// 执行数据采集：读取ADC数据并进行处理
		ret = collect();

		if (ret != OK) {
			// 采集失败处理
			if (ret == -6) {
				/*
				 * The ms5611 seems to regularly fail to respond to
				 * its address; this happens often enough that we'd rather not
				 * spam the console with a message for this.
				 */
				// MS5611传感器经常会无法响应其地址，这种情况经常发生，
				// 因此我们不希望在控制台输出太多消息
			} else {
				//DEVICE_LOG("collection error %d", ret);
			}

			/* issue a reset command to the sensor */
			// 发送复位命令给传感器
			_interface->ioctl(IOCTL_RESET, dummy);

			/* reset the collection state machine and try again - we need
			 * to wait 2.8 ms after issuing the sensor reset command
			 * according to the MS5611 datasheet
			 */
			// 重置采集状态机并重试
			// 根据MS5611数据手册，发送复位命令后需要等待2.8ms
			ScheduleDelayed(2800);
			return;
		}

		/* next phase is measurement */
		// 下一阶段为测量阶段
		_collect_phase = false;
	}

	/* measurement phase */
	// 测量阶段：发送转换命令
	ret = measure();

	if (ret != OK) {
		/* issue a reset command to the sensor */
		// 测量失败，发送复位命令
		_interface->ioctl(IOCTL_RESET, dummy);

		/* reset the collection state machine and try again */
		// 重置状态机并重试
		start();
		return;
	}

	/* next phase is collection */
	// 下一阶段为采集阶段
	_collect_phase = true;

	/* schedule a fresh cycle call when the measurement is done */
	// 当测量完成时，调度下一次循环调用
	// MS5611_CONVERSION_INTERVAL = 10000微秒（10ms），足够OSR1024转换完成
	ScheduleDelayed(MS5611_CONVERSION_INTERVAL);
}
```

### 状态机工作流程

```
┌─────────────────────────────────┐
│  初始状态: _collect_phase=false │
└──────────────┬──────────────────┘
               │
               ▼
        ┌──────────────┐
        │ measure()    │  ← 发送转换命令
        └──────┬───────┘
               │ 等待10ms
               ▼
     _collect_phase = true
               │
               ▼
        ┌──────────────┐
        │ collect()    │  ← 读取并处理数据
        └──────┬───────┘
               │
               ▼
     _collect_phase = false
               │
               └───────► (循环继续)
```

---

## measure() 函数详解

**文件位置**: `src/drivers/barometer/ms5611/ms5611.cpp` (215-237行)

### 函数功能

发送转换命令给MS5611传感器，启动温度或压力的ADC转换过程。

### 完整代码（含中文注释）

```cpp
int
MS5611::measure()
{
	// 开始性能计数器统计（测量命令发送耗时）
	perf_begin(_measure_perf);

	/*
	 * In phase zero, request temperature; in other phases, request pressure.
	 */
	// 根据测量阶段选择转换命令地址：
	// - _measure_phase == 0: 请求温度转换（ADDR_CMD_CONVERT_D2）
	// - _measure_phase > 0:  请求压力转换（ADDR_CMD_CONVERT_D1）
	//
	// ADDR_CMD_CONVERT_D2 = 0x54 (温度转换，OSR1024)
	// ADDR_CMD_CONVERT_D1 = 0x44 (压力转换，OSR1024)
	unsigned addr = (_measure_phase == 0) ? ADDR_CMD_CONVERT_D2 : ADDR_CMD_CONVERT_D1;

	/*
	 * Send the command to begin measuring.
	 */
	// 通过接口层发送测量命令
	// IOCTL_MEASURE: ioctl操作码，用于发送测量命令
	// addr: 转换命令地址（温度或压力）
	int ret = _interface->ioctl(IOCTL_MEASURE, addr);

	// 如果命令发送失败，增加通信错误计数
	if (OK != ret) {
		perf_count(_comms_errors);
	}

	// 结束性能计数器统计
	perf_end(_measure_perf);

	return ret;
}
```

### 关键点说明

1. **命令选择逻辑**:
   - `_measure_phase == 0`: 发送温度转换命令（D2）
   - `_measure_phase > 0`: 发送压力转换命令（D1）

2. **命令地址定义**:
   ```cpp
   // 在 MS5611.hpp 中定义
   #define ADDR_CMD_CONVERT_D2  ADDR_CMD_CONVERT_D2_OSR1024  // 0x54
   #define ADDR_CMD_CONVERT_D1  ADDR_CMD_CONVERT_D1_OSR1024  // 0x44
   ```

3. **转换时间**:
   - OSR1024模式下，转换时间约为2.28ms
   - 驱动等待10ms（MS5611_CONVERSION_INTERVAL），确保转换完成

---

## collect() 函数详解

**文件位置**: `src/drivers/barometer/ms5611/ms5611.cpp` (239-358行)

### 函数功能

1. 读取ADC转换后的24位原始数据
2. 根据测量阶段进行不同处理：
   - **温度阶段** (`_measure_phase == 0`): 计算温度，更新补偿系数 `_OFF` 和 `_SENS`
   - **压力阶段** (`_measure_phase > 0`): 使用补偿系数计算压力值，发布uORB消息
3. 更新状态机相位

### 完整代码（含中文注释）

```cpp
int
MS5611::collect()
{
	uint32_t raw;  // 存储从传感器读取的24位ADC原始数据

	// 开始性能计数器统计（数据采集耗时）
	perf_begin(_sample_perf);

	/* read the most recent measurement - read offset/size are hardcoded in the interface */
	// 读取最近的测量结果
	// offset和size在接口层硬编码，这里传入0只是占位符
	const hrt_abstime timestamp_sample = hrt_absolute_time();  // 记录采样时间戳
	int ret = _interface->read(0, (void *)&raw, 0);  // 读取24位ADC数据

	// 如果读取失败，增加通信错误计数并返回
	if (ret < 0) {
		perf_count(_comms_errors);
		perf_end(_sample_perf);
		return ret;
	}

	// 根据传感器文档：
	// 如果在ADC读取命令之前未执行转换，或者ADC读取命令被重复执行，
	// 传感器将返回0作为输出结果。
	//
	// 我们在I2C的初始化阶段看到过0值，因此添加此保护措施。
	if (raw == 0) {
		perf_count(_comms_errors);
		perf_end(_sample_perf);
		return ret;
	}

	/* handle a measurement */
	// 处理测量数据
	if (_measure_phase == 0) {
		// ========== 温度测量阶段 ==========

		/* temperature offset (in ADC units) */
		// 计算温度偏移量（ADC单位）
		// dT = 实际温度ADC值 - 参考温度ADC值
		// _prom.c5_reference_temp: PROM中的参考温度系数（C5）
		// << 8: 左移8位，因为C5在PROM中存储时已经包含了位移
		int32_t dT = (int32_t)raw - ((int32_t)_prom.c5_reference_temp << 8);

		/* absolute temperature in centidegrees - note intermediate value is outside 32-bit range */
		// 计算绝对温度（单位：百分之一度）
		// TEMP = 2000 + (dT * C6) / 2^23
		// 注意：中间计算结果可能超出32位整数范围，因此使用64位计算
		// _prom.c6_temp_coeff_temp: 温度系数（C6）
		int32_t TEMP = 2000 + (int32_t)(((int64_t)dT * _prom.c6_temp_coeff_temp) >> 23);

		/* base sensor scale/offset values */
		// 计算基础传感器缩放/偏移值
		if (_device_type == MS5611_DEVICE) {
			/* Perform MS5611 Calculation */
			// 执行MS5611计算

			// OFF = (C2 << 16) + (C4 * dT) / 2^7
			// C2: 压力偏移系数
			// C4: 温度对压力偏移的影响系数
			_OFF  = ((int64_t)_prom.c2_pressure_offset << 16) + (((int64_t)_prom.c4_temp_coeff_pres_offset * dT) >> 7);

			// SENS = (C1 << 15) + (C3 * dT) / 2^8
			// C1: 压力敏感度系数
			// C3: 温度对压力敏感度的影响系数
			_SENS = ((int64_t)_prom.c1_pressure_sens << 15) + (((int64_t)_prom.c3_temp_coeff_pres_sens * dT) >> 8);

			/* MS5611 temperature compensation */
			// MS5611温度补偿（低温补偿）
			if (TEMP < 2000) {
				// 当温度低于2000（即20°C）时，需要进行二阶温度补偿

				// T2 = dT^2 / 2^31
				int32_t T2 = POW2(dT) >> 31;

				// f = (TEMP - 2000)^2
				int64_t f = POW2((int64_t)TEMP - 2000);

				// OFF2 = 5 * (TEMP-2000)^2 / 2^1
				// 二阶压力偏移补偿
				int64_t OFF2 = 5 * f >> 1;

				// SENS2 = 5 * (TEMP-2000)^2 / 2^2
				// 二阶压力敏感度补偿
				int64_t SENS2 = 5 * f >> 2;

				if (TEMP < -1500) {
					// 当温度低于-1500（即-15°C）时，需要额外的低温补偿

					// f2 = (TEMP + 1500)^2
					int64_t f2 = POW2(TEMP + 1500);

					// 增加额外的偏移补偿
					OFF2 += 7 * f2;

					// 增加额外的敏感度补偿
					SENS2 += 11 * f2 >> 1;
				}

				// 应用补偿：从温度和补偿系数中减去二阶补偿项
				TEMP -= T2;      // 温度补偿
				_OFF  -= OFF2;   // 压力偏移补偿
				_SENS -= SENS2;  // 压力敏感度补偿
			}

		} else if (_device_type == MS5607_DEVICE) {
			/* Perform MS5607 Calculation */
			// 执行MS5607计算（与MS5611的系数略有不同）

			// MS5607的计算公式：
			// OFF = (C2 << 17) + (C4 * dT) / 2^6
			_OFF  = ((int64_t)_prom.c2_pressure_offset << 17) + (((int64_t)_prom.c4_temp_coeff_pres_offset * dT) >> 6);

			// SENS = (C1 << 16) + (C3 * dT) / 2^7
			_SENS = ((int64_t)_prom.c1_pressure_sens << 16) + (((int64_t)_prom.c3_temp_coeff_pres_sens * dT) >> 7);

			/* MS5607 temperature compensation */
			// MS5607温度补偿
			if (TEMP < 2000) {
				int32_t T2 = POW2(dT) >> 31;

				int64_t f = POW2((int64_t)TEMP - 2000);

				// MS5607的补偿系数与MS5611不同
				// OFF2 = 61 * (TEMP-2000)^2 / 2^4
				int64_t OFF2 = 61 * f >> 4;

				// SENS2 = 2 * (TEMP-2000)^2
				int64_t SENS2 = 2 * f;

				if (TEMP < -1500) {
					int64_t f2 = POW2(TEMP + 1500);
					// MS5607的低温补偿系数也不同
					OFF2 += 15 * f2;
					SENS2 += 8 * f2;
				}

				TEMP -= T2;
				_OFF  -= OFF2;
				_SENS -= SENS2;
			}
		}

		// 保存温度值（转换为摄氏度）
		// TEMP单位是百分之一度，除以100得到摄氏度
		_last_temperature = TEMP / 100.0f;

	} else {
		// ========== 压力测量阶段 ==========

		/* pressure calculation, result in Pa */
		// 压力计算，结果单位为帕斯卡（Pa）
		// P = ((raw * SENS) / 2^21 - OFF) / 2^15
		//
		// 算法说明：
		// 1. raw * SENS: 原始ADC值乘以温度补偿后的敏感度
		// 2. >> 21: 右移21位，相当于除以2^21
		// 3. - _OFF: 减去温度补偿后的偏移量
		// 4. >> 15: 右移15位，相当于除以2^15
		// 最终得到以Pa为单位的压力值
		int32_t P = (((raw * _SENS) >> 21) - _OFF) >> 15;

		_last_pressure = P;  // 保存压力值

		// 发布数据到uORB
		// 只有在驱动已初始化且压力和温度值有效时才发布
		if (_initialized && PX4_ISFINITE(_last_pressure) && PX4_ISFINITE(_last_temperature)) {
			// 创建sensor_baro消息结构
			sensor_baro_s sensor_baro{};

			// 设置采样时间戳（传感器实际采样时间）
			sensor_baro.timestamp_sample = timestamp_sample;

			// 设置设备ID（唯一标识传感器实例）
			sensor_baro.device_id = _interface->get_device_id();

			// 设置压力值（Pa）
			sensor_baro.pressure = P;

			// 设置温度值（°C）
			sensor_baro.temperature = _last_temperature;

			// 设置错误计数（通信错误次数）
			sensor_baro.error_count = perf_event_count(_comms_errors);

			// 设置消息发布时间戳（当前系统时间）
			sensor_baro.timestamp = hrt_absolute_time();

			// 发布消息到uORB
			_sensor_baro_pub.publish(sensor_baro);
		}

	}

	/* update the measurement state machine */
	// 更新测量状态机相位
	// INCREMENT宏将_measure_phase递增，当达到MS5611_MEASUREMENT_RATIO + 1时重置为0
	// MS5611_MEASUREMENT_RATIO = 3，表示每3次压力测量伴随1次温度测量
	// 因此相位循环：0(温度) → 1(压力) → 2(压力) → 3(压力) → 0(温度) ...
	INCREMENT(_measure_phase, MS5611_MEASUREMENT_RATIO + 1);

	// 结束性能计数器统计
	perf_end(_sample_perf);

	return OK;
}
```

### 温度处理流程（_measure_phase == 0）

```
读取ADC原始数据 (raw)
    ↓
计算温度偏移 dT = raw - (C5 << 8)
    ↓
计算绝对温度 TEMP = 2000 + (dT * C6) / 2^23
    ↓
计算压力补偿系数
    ├─→ OFF = (C2 << 16) + (C4 * dT) / 2^7
    └─→ SENS = (C1 << 15) + (C3 * dT) / 2^8
    ↓
低温补偿（TEMP < 2000°C）
    ├─→ 计算二阶补偿项
    └─→ 更新OFF和SENS
    ↓
保存温度值 _last_temperature = TEMP / 100.0f
```

### 压力处理流程（_measure_phase > 0）

```
读取ADC原始数据 (raw)
    ↓
使用之前计算的OFF和SENS计算压力
P = ((raw * SENS) / 2^21 - OFF) / 2^15
    ↓
保存压力值 _last_pressure = P
    ↓
发布uORB消息 sensor_baro
    ├─→ pressure: 压力值（Pa）
    ├─→ temperature: 温度值（°C）
    └─→ timestamp_sample: 采样时间戳
```

---

## 底层接口实现

### SPI接口实现

**文件位置**: `src/drivers/barometer/ms5611/ms5611_spi.cpp`

#### ioctl() 函数（171-195行）

```cpp
int
MS5611_SPI::ioctl(unsigned operation, unsigned &arg)
{
	int ret;

	switch (operation) {
	case IOCTL_RESET:
		// 复位命令：重置传感器
		ret = _reset();
		break;

	case IOCTL_MEASURE:
		// 测量命令：arg为转换命令地址（温度或压力）
		ret = _measure(arg);
		break;

	default:
		// 无效的操作码
		ret = EINVAL;
	}

	if (ret != OK) {
		errno = ret;
		return -1;
	}

	return 0;
}
```

#### _measure() 函数（205-211行）

```cpp
int
MS5611_SPI::_measure(unsigned addr)
{
	// 构建SPI命令
	// addr: 转换命令地址（0x44或0x54）
	// DIR_WRITE: SPI写方向标志位（bit 7 = 1）
	uint8_t cmd = addr | DIR_WRITE;

	// 发送SPI命令（只写，不读取）
	// send: 发送缓冲区（命令字节）
	// recv: 接收缓冲区（nullptr表示不读取）
	// len: 传输长度（1字节）
	return _transfer(&cmd, nullptr, 1);
}
```

### I2C接口实现

**文件位置**: `src/drivers/barometer/ms5611/ms5611_i2c.cpp`

#### ioctl() 函数（122-141行）

```cpp
int
MS5611_I2C::ioctl(unsigned operation, unsigned &arg)
{
	int ret;

	switch (operation) {
	case IOCTL_RESET:
		// 复位命令
		ret = _reset();
		break;

	case IOCTL_MEASURE:
		// 测量命令
		ret = _measure(arg);
		break;

	default:
		// 无效的操作码
		ret = EINVAL;
	}

	return ret;
}
```

#### _measure() 函数（191-196行）

```cpp
int
MS5611_I2C::_measure(unsigned addr)
{
	// 构建I2C命令
	// addr: 转换命令地址（0x44或0x54）
	uint8_t cmd = addr;

	// 发送I2C命令
	// send: 发送缓冲区（命令字节）
	// send_len: 发送长度（1字节）
	// recv: 接收缓冲区（nullptr表示不读取）
	// recv_len: 接收长度（0）
	return transfer(&cmd, 1, nullptr, 0);
}
```

### 数据读取接口

#### SPI读取（146-169行）

```cpp
int
MS5611_SPI::read(unsigned offset, void *data, unsigned count)
{
	// 联合体用于字节序转换
	union _cvt {
		uint8_t	b[4];   // 字节数组
		uint32_t w;      // 32位字
	} *cvt = (_cvt *)data;

	// SPI读取缓冲区
	// 第一个字节为读取命令（0x00 | DIR_WRITE），后3字节用于接收数据
	uint8_t buf[4] = { 0 | DIR_WRITE, 0, 0, 0 };

	/* read the most recent measurement */
	// 读取最近的测量结果
	// 同时发送读取命令和接收数据（全双工SPI）
	int ret = _transfer(&buf[0], &buf[0], sizeof(buf));

	if (ret == OK) {
		/* fetch the raw value */
		// 提取原始值，并进行字节序转换
		// SPI返回：buf[3] MSB, buf[2], buf[1] LSB
		// 转换为小端序：b[0] LSB, b[1], b[2] MSB, b[3] = 0
		cvt->b[0] = buf[3];  // 最高位字节
		cvt->b[1] = buf[2];
		cvt->b[2] = buf[1];  // 最低位字节
		cvt->b[3] = 0;       // 最高字节清零（24位数据）

		ret = count;
	}

	return ret;
}
```

#### I2C读取（98-120行）

```cpp
int
MS5611_I2C::read(unsigned offset, void *data, unsigned count)
{
	// 联合体用于字节序转换
	union _cvt {
		uint8_t	b[4];
		uint32_t w;
	} *cvt = (_cvt *)data;

	// I2C读取缓冲区（3字节）
	uint8_t buf[3];

	/* read the most recent measurement */
	// 读取最近的测量结果
	// 先发送读取命令（0x00），然后接收3字节数据
	uint8_t cmd = 0;
	int ret = transfer(&cmd, 1, &buf[0], 3);

	if (ret == PX4_OK) {
		/* fetch the raw value */
		// 提取原始值，并进行字节序转换
		// I2C返回：buf[0] MSB, buf[1], buf[2] LSB（大端序）
		// 转换为小端序：b[0] LSB, b[1], b[2] MSB, b[3] = 0
		cvt->b[0] = buf[2];  // 最低位字节
		cvt->b[1] = buf[1];
		cvt->b[2] = buf[0];  // 最高位字节
		cvt->b[3] = 0;       // 最高字节清零（24位数据）
	}

	return ret;
}
```

---

## 调用关系图

### 完整调用链

```
┌─────────────────────────────────────────────────────────┐
│              RunImpl() 状态机主循环                       │
│          文件: ms5611.cpp, 行: 161-213                    │
└────────────────┬────────────────────────────────────────┘
                 │
                 ├─→ [_collect_phase == true]
                 │   │
                 │   └─→ collect()
                 │       文件: ms5611.cpp, 行: 240-358
                 │       │
                 │       ├─→ _interface->read(0, &raw, 0)
                 │       │   │
                 │       │   ├─→ SPI: MS5611_SPI::read()
                 │       │   │   文件: ms5611_spi.cpp, 行: 146-169
                 │       │   │   └─→ SPI::transfer() → 硬件读取24位ADC
                 │       │   │
                 │       │   └─→ I2C: MS5611_I2C::read()
                 │       │       文件: ms5611_i2c.cpp, 行: 98-120
                 │       │       └─→ I2C::transfer() → 硬件读取24位ADC
                 │       │
                 │       ├─→ if (_measure_phase == 0)
                 │       │   └─→ 温度处理：计算OFF和SENS
                 │       │
                 │       └─→ else
                 │           └─→ 压力处理：计算P，发布uORB
                 │
                 └─→ [else]
                     │
                     └─→ measure()
                         文件: ms5611.cpp, 行: 216-237
                         │
                         └─→ _interface->ioctl(IOCTL_MEASURE, addr)
                              │
                              ├─→ SPI: MS5611_SPI::ioctl()
                              │   文件: ms5611_spi.cpp, 行: 171-195
                              │   └─→ MS5611_SPI::_measure()
                              │       文件: ms5611_spi.cpp, 行: 205-211
                              │       └─→ SPI::transfer() → 硬件发送转换命令
                              │
                              └─→ I2C: MS5611_I2C::ioctl()
                                  文件: ms5611_i2c.cpp, 行: 122-141
                                  └─→ MS5611_I2C::_measure()
                                      文件: ms5611_i2c.cpp, 行: 191-196
                                      └─→ I2C::transfer() → 硬件发送转换命令
```

### 状态转换时序图

```
时间轴 →

t0: RunImpl() 启动
    ├─→ _collect_phase = false
    └─→ measure()
        └─→ 发送温度转换命令（D2）

t1: 等待10ms (MS5611_CONVERSION_INTERVAL)
    └─→ ADC转换进行中...

t2: RunImpl() 再次执行
    ├─→ _collect_phase = true
    └─→ collect()
        ├─→ 读取温度ADC数据
        ├─→ 计算温度 TEMP
        ├─→ 计算补偿系数 OFF 和 SENS
        └─→ _measure_phase = 1

t3: RunImpl() 继续
    ├─→ _collect_phase = false
    └─→ measure()
        └─→ 发送压力转换命令（D1）

t4: 等待10ms
    └─→ ADC转换进行中...

t5: RunImpl() 再次执行
    ├─→ _collect_phase = true
    └─→ collect()
        ├─→ 读取压力ADC数据
        ├─→ 计算压力 P
        ├─→ 发布uORB消息
        └─→ _measure_phase = 2

t6-t11: 重复压力测量（_measure_phase = 2, 3）

t12: _measure_phase 重置为0
     └─→ 回到温度测量阶段
```

---

## 关键数据结构

### 状态变量

```cpp
bool _collect_phase;           // 采集阶段标志
unsigned _measure_phase;        // 测量阶段：0=温度，1-3=压力
int64_t _OFF;                  // 压力偏移补偿系数
int64_t _SENS;                 // 压力敏感度补偿系数
float _last_pressure;          // 上次压力值（Pa）
float _last_temperature;       // 上次温度值（°C）
bool _initialized;              // 初始化标志
```

### PROM校准数据结构

```cpp
struct prom_s {
    uint16_t c1_pressure_sens;        // C1: 压力敏感度系数
    uint16_t c2_pressure_offset;     // C2: 压力偏移系数
    uint16_t c3_temp_coeff_pres_sens; // C3: 温度对压力敏感度的影响
    uint16_t c4_temp_coeff_pres_offset; // C4: 温度对压力偏移的影响
    uint16_t c5_reference_temp;       // C5: 参考温度
    uint16_t c6_temp_coeff_temp;      // C6: 温度系数
    uint16_t c7_crc;                  // C7: CRC校验值（低4位有效）
    uint16_t c8_reserved;             // C8: 保留
} _prom;
```

---

## 总结

### measure() 函数总结

- **位置**: `ms5611.cpp:216-237`
- **功能**: 发送ADC转换命令
- **输入**: 通过`_measure_phase`判断发送温度或压力命令
- **输出**: 返回命令发送结果（OK或错误码）

### collect() 函数总结

- **位置**: `ms5611.cpp:240-358`
- **功能**: 读取ADC数据并进行处理
- **处理分支**:
  - 温度阶段：计算温度，更新补偿系数
  - 压力阶段：计算压力，发布uORB消息
- **输出**: 返回处理结果（OK）

### 关键设计特点

1. **状态机设计**: 通过`_collect_phase`和`_measure_phase`控制测量流程
2. **温度补偿**: 使用二阶补偿算法提高低温精度
3. **接口抽象**: 通过`_interface`指针实现SPI/I2C统一接口
4. **错误处理**: 原始数据为0时检测并处理
5. **性能监控**: 使用perf计数器统计函数执行时间和错误次数

---

## 参考

- MS5611数据手册
- PX4源代码：`src/drivers/barometer/ms5611/`
- 相关文档：`Document/MS5611气压计读取流程分析.md`
