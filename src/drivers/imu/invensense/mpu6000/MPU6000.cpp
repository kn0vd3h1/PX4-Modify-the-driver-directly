/****************************************************************************
 *
 *   Copyright (c) 2020-2021 PX4 Development Team. All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 *
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in
 *    the documentation and/or other materials provided with the
 *    distribution.
 * 3. Neither the name PX4 nor the names of its contributors may be
 *    used to endorse or promote products derived from this software
 *    without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
 * "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
 * LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS
 * FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE
 * COPYRIGHT OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING,
 * BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS
 * OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED
 * AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN
 * ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 *
 ****************************************************************************/

#include "MPU6000.hpp"
#include <parameters/param.h>

using namespace time_literals;

static constexpr int16_t combine(uint8_t msb, uint8_t lsb)
{
	return (msb << 8u) | lsb;
}

MPU6000::MPU6000(const I2CSPIDriverConfig &config) :
	SPI(config),
	I2CSPIDriver(config),
	_drdy_gpio(config.drdy_gpio),
	_px4_accel(get_device_id(), config.rotation),
	_px4_gyro(get_device_id(), config.rotation)
{
	if (config.drdy_gpio != 0) {
		_drdy_missed_perf = perf_alloc(PC_COUNT, MODULE_NAME": DRDY missed");
	}

	ConfigureSampleRate(_px4_gyro.get_max_rate_hz());
}

MPU6000::~MPU6000()
{
	perf_free(_bad_register_perf);
	perf_free(_bad_transfer_perf);
	perf_free(_fifo_empty_perf);
	perf_free(_fifo_overflow_perf);
	perf_free(_fifo_reset_perf);
	perf_free(_drdy_missed_perf);
}

int MPU6000::init()
{
	int ret = SPI::init();

	if (ret != PX4_OK) {
		DEVICE_DEBUG("SPI::init failed (%i)", ret);
		return ret;
	}

	return Reset() ? 0 : -1;
}

bool MPU6000::Reset()
{
	_state = STATE::RESET;
	DataReadyInterruptDisable();
	ScheduleClear();
	ScheduleNow();
	return true;
}

void MPU6000::exit_and_cleanup()
{
	DataReadyInterruptDisable();
	I2CSPIDriverBase::exit_and_cleanup();
}

void MPU6000::print_status()
{
	I2CSPIDriverBase::print_status();

	PX4_INFO("FIFO empty interval: %d us (%.1f Hz)", _fifo_empty_interval_us, 1e6 / _fifo_empty_interval_us);

	perf_print_counter(_bad_register_perf);
	perf_print_counter(_bad_transfer_perf);
	perf_print_counter(_fifo_empty_perf);
	perf_print_counter(_fifo_overflow_perf);
	perf_print_counter(_fifo_reset_perf);
	perf_print_counter(_drdy_missed_perf);
}

int MPU6000::probe()
{
	const uint8_t whoami = RegisterRead(Register::WHO_AM_I);

	if (whoami != WHOAMI) {
		DEVICE_DEBUG("unexpected WHO_AM_I 0x%02x", whoami);
		return PX4_ERROR;
	}

	return PX4_OK;
}

void MPU6000::RunImpl()
{
	// 获取当前绝对时间戳（微秒），用于后续的时间计算和采样时间戳
	const hrt_abstime now = hrt_absolute_time();

	// 根据当前驱动状态执行相应的操作（状态机模式）
	switch (_state) {
	case STATE::RESET:
		// PWR_MGMT_1: Device Reset
		// 写入电源管理寄存器，设置设备复位位，触发MPU6000硬件复位
		RegisterWrite(Register::PWR_MGMT_1, PWR_MGMT_1_BIT::DEVICE_RESET);
		// 记录复位开始的时间戳，用于后续判断复位超时
		_reset_timestamp = now;
		// 清零失败计数器，重新开始计数
		_failure_count = 0;
		// 转换到等待复位完成状态
		_state = STATE::WAIT_FOR_RESET;
		// Wait 100ms (Document Number: RM-MPU-6000A-00 Page 41 of 46)
		// 延迟100ms后再次运行，等待传感器复位完成（根据MPU6000数据手册要求）
		ScheduleDelayed(100_ms);
		break;

	case STATE::WAIT_FOR_RESET:

		// The reset value is 0x00 for all registers other than the registers below
		//  Document Number: RM-MPU-6000A-00 Page 8 of 46
		// 检查复位是否成功：读取WHO_AM_I寄存器确认芯片ID为0x68，且PWR_MGMT_1寄存器为0x40
		if ((RegisterRead(Register::WHO_AM_I) == WHOAMI)
		    && (RegisterRead(Register::PWR_MGMT_1) == 0x40)) {

			// Wakeup and reset digital signal path
			// 唤醒传感器并选择内部时钟源（CLKSEL_0）
			RegisterWrite(Register::PWR_MGMT_1, PWR_MGMT_1_BIT::CLKSEL_0);
			// 复位数字信号路径：同时复位陀螺仪、加速度计和温度传感器的信号路径
			RegisterWrite(Register::SIGNAL_PATH_RESET,
				      SIGNAL_PATH_RESET_BIT::GYRO_RESET | SIGNAL_PATH_RESET_BIT::ACCEL_RESET | SIGNAL_PATH_RESET_BIT::TEMP_RESET);
			// 复位用户控制寄存器：复位信号路径条件，并禁用I2C接口（使用SPI）
			RegisterWrite(Register::USER_CTRL, USER_CTRL_BIT::SIG_COND_RESET | USER_CTRL_BIT::I2C_IF_DIS);

			// if reset succeeded then configure
			// 如果复位成功，转换到配置状态
			_state = STATE::CONFIGURE;
			// Wait another 100ms (Document Number: RM-MPU-6000A-00 Page 41 of 46)
			// 再等待100ms后运行配置逻辑（根据MPU6000数据手册要求）
			ScheduleDelayed(100_ms);

		} else {
			// RESET not complete
			// 复位未完成，检查是否超时
			if (hrt_elapsed_time(&_reset_timestamp) > 1000_ms) {
				// 如果等待时间超过1秒，认为复位失败，输出调试信息并重新复位
				PX4_DEBUG("Reset failed, retrying");
				_state = STATE::RESET;
				ScheduleDelayed(100_ms);

			} else {
				// 如果等待时间未超过1秒，继续等待，10ms后再次检查
				PX4_DEBUG("Reset not complete, check again in 10 ms");
				ScheduleDelayed(10_ms);
			}
		}

		break;

	case STATE::CONFIGURE:
		// 执行配置函数，配置所有必要的寄存器（陀螺仪、加速度计、FIFO等）
		if (Configure()) {
			// if configure succeeded then start reading from FIFO
			// 如果配置成功，转换到FIFO读取状态，开始正常的数据采集
			_state = STATE::FIFO_READ;

			// 尝试配置数据就绪中断（如果硬件支持DRDY GPIO引脚）
			if (DataReadyInterruptConfigure()) {
				// 中断配置成功，启用中断模式
				_data_ready_interrupt_enabled = true;

				// backup schedule as a watchdog timeout
				// 设置延迟调度作为看门狗超时，防止中断失效（100ms后作为备份）
				ScheduleDelayed(100_ms);

			} else {
				// 中断配置失败（没有DRDY GPIO），使用轮询模式
				_data_ready_interrupt_enabled = false;
				// 设置定期调度，按固定间隔（_fifo_empty_interval_us）循环运行
				ScheduleOnInterval(_fifo_empty_interval_us, _fifo_empty_interval_us);
			}

			// 复位FIFO缓冲区，清空所有旧数据，准备开始新的数据采集
			FIFOReset();

		} else {
			// CONFIGURE not complete
			// 配置失败，检查总时间是否超时
			if (hrt_elapsed_time(&_reset_timestamp) > 1000_ms) {
				// 如果从复位开始总时间超过1秒，认为配置失败，输出调试信息并回到复位状态
				PX4_DEBUG("Configure failed, resetting");
				_state = STATE::RESET;

			} else {
				// 如果总时间未超过1秒，输出调试信息，继续重试配置
				PX4_DEBUG("Configure failed, retrying");
			}

			// 延迟100ms后重试配置
			ScheduleDelayed(100_ms);
		}

		break;

	case STATE::FIFO_READ: {
			// 初始化采样时间戳为当前时间（如果没有中断，将使用这个时间）
			hrt_abstime timestamp_sample = now;

			// 如果启用了数据就绪中断模式
			if (_data_ready_interrupt_enabled) {
				// scheduled from interrupt if _drdy_timestamp_sample was set as expected
				// 从中断时间戳变量中获取并清零（原子操作），获取中断触发时的精确时间戳
				const hrt_abstime drdy_timestamp_sample = _drdy_timestamp_sample.fetch_and(0);

				// 检查中断时间戳是否有效（时间差在正常间隔内）
				if ((now - drdy_timestamp_sample) < _fifo_empty_interval_us) {
					// 如果中断时间戳有效，使用中断时间戳作为采样时间戳（更精确）
					timestamp_sample = drdy_timestamp_sample;

				} else {
					// 如果中断时间戳太旧（超过正常间隔），记录中断丢失性能计数
					perf_count(_drdy_missed_perf);
				}

				// push backup schedule back
				// 重新设置看门狗延迟调度，延迟时间为正常间隔的2倍，防止中断失效
				ScheduleDelayed(_fifo_empty_interval_us * 2);
			}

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



			// 如果FIFO已满（数据量达到或超过1024字节）
			if (fifo_count >= FIFO::SIZE) {
				// 复位FIFO缓冲区，清空所有数据
				FIFOReset();
				// 记录FIFO溢出性能计数
				perf_count(_fifo_overflow_perf);

			// 如果FIFO为空（没有数据）
			} else if (fifo_count == 0) {
				// 记录FIFO为空性能计数（这是正常情况，不算错误）
				perf_count(_fifo_empty_perf);

			// 如果FIFO中有数据（0 < fifo_count < 1024）
			} else {
				// FIFO count (size in bytes) should be a multiple of the FIFO::DATA structure
				// FIFO数据量（字节数）应该是FIFO::DATA结构体大小的倍数
				// 计算FIFO中的样本数（每个样本12字节：加速度计6字节 + 陀螺仪6字节）
				uint8_t samples = fifo_count / sizeof(FIFO::DATA);

				// tolerate minor jitter, leave sample to next iteration if behind by only 1
				// 容忍轻微的时序抖动：如果样本数刚好比预期多1个，减少1个样本到下次处理
				if (samples == _fifo_gyro_samples + 1) {
					// 调整时间戳，减去一个样本的时间间隔
					timestamp_sample -= static_cast<int>(FIFO_SAMPLE_DT);
					// 减少样本数，留到下次处理
					samples--;
				}

				// 如果样本数超过最大处理能力（超出可以发布的最大样本数）
				if (samples > FIFO_MAX_SAMPLES) {
					// not technically an overflow, but more samples than we expected or can publish
					// 技术上不是溢出，但样本数超过预期或可以发布的数量
					// 复位FIFO，清空数据
					FIFOReset();
					// 记录FIFO溢出性能计数
					perf_count(_fifo_overflow_perf);

				// 如果样本数在有效范围内（至少1个样本）
				} else if (samples >= 1) {
					// 读取FIFO数据并处理（读取陀螺仪和加速度计数据）
					if (FIFORead(timestamp_sample, samples)) {
						// 读取成功，设置成功标志
						success = true;

						// 如果之前有失败记录，减少失败计数（恢复机制）
						if (_failure_count > 0) {
							_failure_count--;
						}
					}
				}
			}

			// 如果读取失败（success == false）
			if (!success) {
				// 增加失败计数器
				_failure_count++;

				// full reset if things are failing consistently
				// 如果连续失败超过10次，执行完全复位
				if (_failure_count > 10) {
					// 输出调试信息：因为持续失败而完全复位
					PX4_DEBUG("Full reset because things are failing consistently");
					// 调用Reset()函数，回到RESET状态重新初始化
					Reset();
					// 立即返回，不执行后续代码
					return;
				}
			}

			// 如果读取失败，或者距离上次寄存器检查超过100ms
			if (!success || hrt_elapsed_time(&_last_config_check_timestamp) > 100_ms) {
				// check configuration registers periodically or immediately following any failure
				// 定期检查配置寄存器，或在失败后立即检查
				// 检查当前索引指向的配置寄存器是否配置正确
				if (RegisterCheck(_register_cfg[_checked_register])) {
					// 寄存器检查成功，更新检查时间戳为当前时间
					_last_config_check_timestamp = now;
					// 循环递增检查的寄存器索引（检查下一个寄存器，共7个寄存器）
					_checked_register = (_checked_register + 1) % size_register_cfg;

				} else {
					// register check failed, force reset
					// 寄存器检查失败，记录性能计数
					perf_count(_bad_register_perf);
					// 输出调试信息：因为寄存器检查失败而强制复位，显示失败的寄存器地址
					PX4_DEBUG("Force reset because register 0x%02hhX check failed ", (uint8_t)_register_cfg[_checked_register].reg);
					// 调用Reset()函数，回到RESET状态重新初始化
					Reset();
				}

			// 如果读取成功且不需要检查寄存器（距离上次检查未超过100ms）
			} else {
				// periodically update temperature (~1 Hz)
				// 定期更新温度数据（约每秒一次）
				// 如果距离上次温度更新超过1秒
				if (hrt_elapsed_time(&_temperature_update_timestamp) >= 1_s) {
					// 读取温度寄存器并更新到加速度计和陀螺仪对象
					UpdateTemperature();
					// 更新温度更新时间戳为当前时间
					_temperature_update_timestamp = now;
				}
			}
		}

		break;
	}
}

void MPU6000::ConfigureAccel()
{
	const uint8_t AFS_SEL = RegisterRead(Register::ACCEL_CONFIG) & (Bit4 | Bit3); // [4:3] AFS_SEL[1:0]

	switch (AFS_SEL) {
	case AFS_SEL_2G:
		_px4_accel.set_scale(CONSTANTS_ONE_G / 16384.f);
		_px4_accel.set_range(2.f * CONSTANTS_ONE_G);
		break;

	case AFS_SEL_4G:
		_px4_accel.set_scale(CONSTANTS_ONE_G / 8192.f);
		_px4_accel.set_range(4.f * CONSTANTS_ONE_G);
		break;

	case AFS_SEL_8G:
		_px4_accel.set_scale(CONSTANTS_ONE_G / 4096.f);
		_px4_accel.set_range(8.f * CONSTANTS_ONE_G);
		break;

	case AFS_SEL_16G:
		_px4_accel.set_scale(CONSTANTS_ONE_G / 2048.f);
		_px4_accel.set_range(16.f * CONSTANTS_ONE_G);
		break;
	}
}

void MPU6000::ConfigureGyro()
{
	const uint8_t GYRO_FS_SEL = RegisterRead(Register::GYRO_CONFIG) & (Bit4 | Bit3); // [4:3] FS_SEL[1:0]

	float range_dps = 0.f;

	switch (GYRO_FS_SEL) {
	case FS_SEL_250_DPS:
		range_dps = 250.f;
		break;

	case FS_SEL_500_DPS:
		range_dps = 500.f;
		break;

	case FS_SEL_1000_DPS:
		range_dps = 1000.f;
		break;

	case FS_SEL_2000_DPS:
		range_dps = 2000.f;
		break;
	}

	_px4_gyro.set_scale(math::radians(range_dps / 32768.f));
	_px4_gyro.set_range(math::radians(range_dps));
}

void MPU6000::ConfigureSampleRate(int sample_rate)
{
	// round down to nearest FIFO sample dt
	const float min_interval = FIFO_SAMPLE_DT * 4; // limit to 2 kHz (500 us interval)
	_fifo_empty_interval_us = math::max(roundf((1e6f / (float)sample_rate) / min_interval) * min_interval, min_interval);

	_fifo_gyro_samples = roundf(math::min((float)_fifo_empty_interval_us / (1e6f / GYRO_RATE), (float)FIFO_MAX_SAMPLES));

	// recompute FIFO empty interval (us) with actual gyro sample limit
	_fifo_empty_interval_us = _fifo_gyro_samples * (1e6f / GYRO_RATE);
}

bool MPU6000::Configure()
{
	// first set and clear all configured register bits
	for (const auto &reg_cfg : _register_cfg) {
		RegisterSetAndClearBits(reg_cfg.reg, reg_cfg.set_bits, reg_cfg.clear_bits);
	}

	// now check that all are configured
	bool success = true;

	for (const auto &reg_cfg : _register_cfg) {
		if (!RegisterCheck(reg_cfg)) {
			success = false;
		}
	}

	ConfigureAccel();
	ConfigureGyro();

	return success;
}

int MPU6000::DataReadyInterruptCallback(int irq, void *context, void *arg)
{
	static_cast<MPU6000 *>(arg)->DataReady();
	return 0;
}

void MPU6000::DataReady()
{
	// at least the required number of samples in the FIFO
	if (++_drdy_count >= _fifo_gyro_samples) {
		_drdy_timestamp_sample.store(hrt_absolute_time());
		_drdy_count -= _fifo_gyro_samples;
		ScheduleNow();
	}
}

bool MPU6000::DataReadyInterruptConfigure()
{
	if (_drdy_gpio == 0) {
		return false;
	}

	// Setup data ready on falling edge
	return px4_arch_gpiosetevent(_drdy_gpio, false, true, true, &DataReadyInterruptCallback, this) == 0;
}

bool MPU6000::DataReadyInterruptDisable()
{
	if (_drdy_gpio == 0) {
		return false;
	}

	return px4_arch_gpiosetevent(_drdy_gpio, false, false, false, nullptr, nullptr) == 0;
}

bool MPU6000::RegisterCheck(const register_config_t &reg_cfg)
{
	bool success = true;

	const uint8_t reg_value = RegisterRead(reg_cfg.reg);

	if (reg_cfg.set_bits && ((reg_value & reg_cfg.set_bits) != reg_cfg.set_bits)) {
		PX4_DEBUG("0x%02hhX: 0x%02hhX (0x%02hhX not set)", (uint8_t)reg_cfg.reg, reg_value, reg_cfg.set_bits);
		success = false;
	}

	if (reg_cfg.clear_bits && ((reg_value & reg_cfg.clear_bits) != 0)) {
		PX4_DEBUG("0x%02hhX: 0x%02hhX (0x%02hhX not cleared)", (uint8_t)reg_cfg.reg, reg_value, reg_cfg.clear_bits);
		success = false;
	}

	return success;
}

uint8_t MPU6000::RegisterRead(Register reg)
{
	uint8_t cmd[2] {};
	cmd[0] = static_cast<uint8_t>(reg) | DIR_READ;
	set_frequency(SPI_SPEED); // low speed for regular registers
	px4_udelay(10);
	transfer(cmd, cmd, sizeof(cmd));
	return cmd[1];
}

void MPU6000::RegisterWrite(Register reg, uint8_t value)
{
	uint8_t cmd[2] { (uint8_t)reg, value };
	set_frequency(SPI_SPEED); // low speed for regular registers
	px4_udelay(10);
	transfer(cmd, cmd, sizeof(cmd));
}

void MPU6000::RegisterSetAndClearBits(Register reg, uint8_t setbits, uint8_t clearbits)
{
	const uint8_t orig_val = RegisterRead(reg);

	uint8_t val = (orig_val & ~clearbits) | setbits;

	if (orig_val != val) {
		RegisterWrite(reg, val);
	}
}

uint16_t MPU6000::FIFOReadCount()
{
	// read FIFO count
	uint8_t fifo_count_buf[3] {};
	fifo_count_buf[0] = static_cast<uint8_t>(Register::FIFO_COUNTH) | DIR_READ;
	set_frequency(SPI_SPEED_SENSOR);

	if (transfer(fifo_count_buf, fifo_count_buf, sizeof(fifo_count_buf)) != PX4_OK) {
		perf_count(_bad_transfer_perf);
		return 0;
	}

	return combine(fifo_count_buf[1], fifo_count_buf[2]);
}

bool MPU6000::FIFORead(const hrt_abstime &timestamp_sample, uint8_t samples)
{
	FIFOTransferBuffer buffer{};
	const size_t transfer_size = math::min(samples * sizeof(FIFO::DATA) + 1, FIFO::SIZE);
	set_frequency(SPI_SPEED_SENSOR);

	if (transfer((uint8_t *)&buffer, (uint8_t *)&buffer, transfer_size) != PX4_OK) {
		perf_count(_bad_transfer_perf);
		return false;
	}


	ProcessGyro(timestamp_sample, buffer.f, samples);
	return ProcessAccel(timestamp_sample, buffer.f, samples);
}

void MPU6000::FIFOReset()
{
	perf_count(_fifo_reset_perf);

	// FIFO_EN: disable FIFO
	RegisterWrite(Register::FIFO_EN, 0);

	// USER_CTRL: reset FIFO
	RegisterSetAndClearBits(Register::USER_CTRL, USER_CTRL_BIT::FIFO_RESET, USER_CTRL_BIT::FIFO_EN);

	// reset while FIFO is disabled
	_drdy_count = 0;
	_drdy_timestamp_sample.store(0);

	// FIFO_EN: enable both gyro and accel
	// USER_CTRL: re-enable FIFO
	for (const auto &r : _register_cfg) {
		if ((r.reg == Register::FIFO_EN) || (r.reg == Register::USER_CTRL)) {
			RegisterSetAndClearBits(r.reg, r.set_bits, r.clear_bits);
		}
	}
}

static bool fifo_accel_equal(const FIFO::DATA &f0, const FIFO::DATA &f1)
{
	return (memcmp(&f0.ACCEL_XOUT_H, &f1.ACCEL_XOUT_H, 6) == 0);
}

bool MPU6000::ProcessAccel(const hrt_abstime &timestamp_sample, const FIFO::DATA fifo[], const uint8_t samples)
{
	sensor_accel_fifo_s accel{};
	accel.timestamp_sample = timestamp_sample;
	accel.samples = 0;
	accel.dt = FIFO_SAMPLE_DT * SAMPLES_PER_TRANSFER;

	bool bad_data = false;

	// FIFO contains 8 duplicated accel samples per gyro sample
	for (int i = 0; i < samples; i++) {
		_fifo_accel_samples_count++;

		// only process new FIFO samples (1 every 8 samples expected)
		const bool new_sample = !fifo_accel_equal(fifo[i], _fifo_sample_last_new_accel);

		// process every 8th sample
		if (_fifo_accel_samples_count == SAMPLES_PER_TRANSFER) {
			int16_t accel_x = combine(fifo[i].ACCEL_XOUT_H, fifo[i].ACCEL_XOUT_L);
			int16_t accel_y = combine(fifo[i].ACCEL_YOUT_H, fifo[i].ACCEL_YOUT_L);
			int16_t accel_z = combine(fifo[i].ACCEL_ZOUT_H, fifo[i].ACCEL_ZOUT_L);

			// sensor's frame is +x forward, +y left, +z up
			//  flip y & z to publish right handed with z down (x forward, y right, z down)
			accel.x[accel.samples] = accel_x;
			accel.y[accel.samples] = (accel_y == INT16_MIN) ? INT16_MAX : -accel_y;
			accel.z[accel.samples] = (accel_z == INT16_MIN) ? INT16_MAX : -accel_z;
			accel.samples++;

		} else if (new_sample && (_fifo_accel_samples_count > 1)) {
			// a new unique sample after fewer than 8 samples is an error
			bad_data = true;
			perf_count(_bad_transfer_perf);
		}

		// reset previous unique sample and counter
		if (new_sample || (_fifo_accel_samples_count == SAMPLES_PER_TRANSFER)) {
			_fifo_accel_samples_count = 0;
			_fifo_sample_last_new_accel = fifo[i];
		}
	}

	_px4_accel.set_error_count(perf_event_count(_bad_register_perf) + perf_event_count(_bad_transfer_perf) +
				   perf_event_count(_fifo_empty_perf) + perf_event_count(_fifo_overflow_perf));

	if (accel.samples > 0) {
		_px4_accel.updateFIFO(accel);
	}

	return !bad_data;
}

void MPU6000::ProcessGyro(const hrt_abstime &timestamp_sample, const FIFO::DATA fifo[], const uint8_t samples)
{
	sensor_gyro_fifo_s gyro{};
	gyro.timestamp_sample = timestamp_sample;
	gyro.samples = samples;
	gyro.dt = FIFO_SAMPLE_DT;

	for (int i = 0; i < samples; i++) {
		const int16_t gyro_x = combine(fifo[i].GYRO_XOUT_H, fifo[i].GYRO_XOUT_L);
		const int16_t gyro_y = combine(fifo[i].GYRO_YOUT_H, fifo[i].GYRO_YOUT_L);
		const int16_t gyro_z = combine(fifo[i].GYRO_ZOUT_H, fifo[i].GYRO_ZOUT_L);

		// sensor's frame is +x forward, +y left, +z up
		//  flip y & z to publish right handed with z down (x forward, y right, z down)
		gyro.x[i] = gyro_x;
		gyro.y[i] = (gyro_y == INT16_MIN) ? INT16_MAX : -gyro_y;
		gyro.z[i] = (gyro_z == INT16_MIN) ? INT16_MAX : -gyro_z;
	}

	_px4_gyro.set_error_count(perf_event_count(_bad_register_perf) + perf_event_count(_bad_transfer_perf) +
				  perf_event_count(_fifo_empty_perf) + perf_event_count(_fifo_overflow_perf));

	_px4_gyro.updateFIFO(gyro);
}

void MPU6000::UpdateTemperature()
{
	// read current temperature
	uint8_t temperature_buf[3] {};
	temperature_buf[0] = static_cast<uint8_t>(Register::TEMP_OUT_H) | DIR_READ;
	set_frequency(SPI_SPEED_SENSOR);

	if (transfer(temperature_buf, temperature_buf, sizeof(temperature_buf)) != PX4_OK) {
		perf_count(_bad_transfer_perf);
		return;
	}

	const int16_t TEMP_OUT = combine(temperature_buf[1], temperature_buf[2]);
	const float TEMP_degC = (TEMP_OUT / TEMPERATURE_SENSITIVITY) + TEMPERATURE_OFFSET;

	if (PX4_ISFINITE(TEMP_degC)) {
		_px4_accel.set_temperature(TEMP_degC);
		_px4_gyro.set_temperature(TEMP_degC);
	}
}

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
