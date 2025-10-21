/****************************************************************************
 *
 *   Copyright (C) 2024 PX4 Development Team. All rights reserved.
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

 #include <px4_platform_common/log.h>
 #include <px4_platform_common/module.h>
 #include <unit_test.h>

 #include <stdint.h>
 #include <stdlib.h>

 #ifdef CONFIG_ARM_MPU
 #include <mpu.h>
 #endif

 // 已在mmio_wrap.h中定义，无需重复定义
 // #define putreg32(v, a) (*(volatile uint32_t *)(a) = (v))
 // #define getreg32(a)    (*(volatile uint32_t *)(a))

 extern "C" __EXPORT int mpu_test_main(int argc, char *argv[]);

 class MPUTest : public UnitTest
 {
 public:
	 bool run_tests() override;

 private:
	 bool testMpuRegionConfiguration();
	 bool testMpuPrivilegePriority();

	 bool configureTestRegion();
	 void cleanupTestRegion();

	 // Safe SRAM region on FMU-v3 (STM32F427: 192KB SRAM, 0x20000000-0x20030000)
	 // Avoid 0x20000000-0x20020000 (used by heap/stack), use high SRAM
	 static constexpr uintptr_t TEST_REGION_BASE = 0x20028000;
	 static constexpr size_t TEST_REGION_SIZE = 0x1000;        // 4KB
	 static constexpr uint32_t TEST_VALUE = 0xDEADBEEF;
 };

 bool MPUTest::run_tests()
 {
	 PX4_INFO("=== MPU Test Suite (FMU-v3) ===");
	 PX4_INFO("Note: If system crashes, MPU is working correctly.");

	 ut_run_test(testMpuRegionConfiguration);
	 ut_run_test(testMpuPrivilegePriority);

	 return (_tests_failed == 0);
 }

 bool MPUTest::testMpuRegionConfiguration()
 {
	 PX4_INFO("Testing MPU region configuration...");

 #ifdef CONFIG_ARM_MPU
	 bool result = configureTestRegion();
	 ut_assert("MPU region configuration failed", result);
 #else
	 PX4_ERR("MPU is not enabled! Add 'CONFIG_ARM_MPU=y' to your defconfig.");
	 ut_assert("MPU support not compiled in", false);
 #endif

	 return true;
 }

 bool MPUTest::testMpuPrivilegePriority()
 {
	 PX4_INFO("Attempting privileged access to protected region 0x%08X", TEST_REGION_BASE);
	 PX4_INFO(">>> SYSTEM SHOULD CRASH HERE IF MPU IS WORKING <<<");

	 volatile uint32_t *protected_ptr = (volatile uint32_t *)TEST_REGION_BASE;

	 // Attempt read - should trigger MemManage Fault if MPU is active
	 volatile uint32_t val = *protected_ptr;
	 (void)val;

	 // Attempt write - should also trigger fault
	 *protected_ptr = TEST_VALUE;

	 // If we reach here, MPU did NOT block access → test fails
	 PX4_ERR("MPU PROTECTION FAILED! Access to protected region succeeded.");
	 ut_assert("MPU should have blocked privileged access", false);

	 return true;
 }

 bool MPUTest::configureTestRegion()
 {
 #ifdef CONFIG_ARM_MPU
	 PX4_INFO("Configuring MPU region at 0x%08X (size 0x%X)", TEST_REGION_BASE, TEST_REGION_SIZE);

	 uint32_t mpu_type = getreg32(MPU_TYPE);
	 uint32_t region_count = (mpu_type & MPU_TYPE_DREGION_MASK) >> MPU_TYPE_DREGION_SHIFT;

	 if (region_count == 0) {
		 PX4_ERR("No MPU regions available");
		 return false;
	 }

	 // Save and disable MPU
	 uint32_t mpu_ctrl = getreg32(MPU_CTRL);
	 bool was_enabled = (mpu_ctrl & MPU_CTRL_ENABLE) != 0;
	 putreg32(0, MPU_CTRL);

	 // Configure Region 0
	 putreg32(0, MPU_RNR); // Select region 0

	 uintptr_t aligned_base = TEST_REGION_BASE & ~(TEST_REGION_SIZE - 1);
	 putreg32(aligned_base | MPU_RBAR_VALID, MPU_RBAR);

	 // Compute log2(size)
	 uint32_t size_log2 = 32 - __builtin_clz((unsigned int)TEST_REGION_SIZE) - 1;
	 uint32_t rasr = MPU_RASR_ENABLE |
			 MPU_RASR_SIZE_LOG2(size_log2) |
			 MPU_RASR_AP_NONO; // No access for privileged or user

	 putreg32(rasr, MPU_RASR);

	 // Re-enable MPU with privileged default memory map
	 putreg32(MPU_CTRL_ENABLE | MPU_CTRL_PRIVDEFENA, MPU_CTRL);

	 PX4_INFO("MPU region 0 configured successfully");
	 return true;

 #else
	 return false;
 #endif
 }

 void MPUTest::cleanupTestRegion()
 {
 #ifdef CONFIG_ARM_MPU
	 putreg32(0, MPU_CTRL);
	 putreg32(0, MPU_RNR);
	 putreg32(0, MPU_RBAR);
	 putreg32(0, MPU_RASR);
 #endif
 }

 int mpu_test_main(int argc, char *argv[])
 {
	 PX4_INFO("MPU Priority Test Module (FMU-v3)");
	 PX4_INFO("Testing MPU enforcement in flat build (privileged mode)");

	 MPUTest test;
	 bool success = test.run_tests();
	 test.print_results();

	 return success ? 0 : -1;
 }
