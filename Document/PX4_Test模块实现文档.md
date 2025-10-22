# PX4 Test模块实现文档

## 概述

本文档详细记录了在PX4-Autopilot中新增test模块的完整步骤。该模块能够在fmu-v3固件中编译运行，并在NSH（NuttX Shell）中通过`test`命令打印"test success"信息，通过`test_second`命令打印"test_second success"信息。

## 新增模块的完整步骤

### 步骤1：创建模块目录结构

首先在`src/modules`目录下创建test模块的目录：

```bash
mkdir -p src/modules/test
cd src/modules/test
```

**目录结构**：
```
src/modules/test/
├── test_main.cpp      # 主程序文件
├── CMakeLists.txt     # 构建配置文件
└── Kconfig           # 配置选项文件
```

### 步骤2：创建主程序文件

创建`test_main.cpp`文件，实现两个NSH命令的功能：

```cpp
/****************************************************************************
 *
 *   Copyright (c) 2024 PX4 Development Team. All rights reserved.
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

/**
 * @file test_main.cpp
 *
 * Test module for PX4 - prints "test success" when test command is executed
 * and "test_second success" when test_second command is executed
 *
 * @author PX4 Development Team
 */

#include <px4_platform_common/px4_config.h>
#include <px4_platform_common/log.h>
#include <px4_platform_common/module.h>

extern "C" __EXPORT int test_main(int argc, char *argv[]);
extern "C" __EXPORT int test_second_main(int argc, char *argv[]);

int test_main(int argc, char *argv[])
{
	PX4_INFO("test success");
	return 0;
}

int test_second_main(int argc, char *argv[])
{
	PX4_INFO("test_second success");
	return 0;
}
```

**关键要点**：
- 必须包含必要的头文件
- 使用`extern "C" __EXPORT`声明导出函数
- 函数名必须是`<module_name>_main`格式
- 使用`PX4_INFO`宏输出日志信息
- 每个命令对应一个独立的函数

### 步骤3：创建CMakeLists.txt文件

创建`CMakeLists.txt`文件，定义两个模块：

```cmake
############################################################################
#
#   Copyright (c) 2024 PX4 Development Team. All rights reserved.
#
# Redistribution and use in source and binary forms, with or without
# modification, are permitted provided that the following conditions
# are met:
#
# 1. Redistributions of source code must retain the above copyright
#    notice, this list of conditions and the following disclaimer.
# 2. Redistributions in binary form must reproduce the above copyright
#    notice, this list of conditions and the following disclaimer in
#    the documentation and/or other materials provided with the
#    distribution.
# 3. Neither the name PX4 nor the names of its contributors may be
#    used to endorse or promote products derived from this software
#    without specific prior written permission.
#
# THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
# "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
# LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS
# FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE
# COPYRIGHT OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT,
# INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING,
# BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS
# OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED
# AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
# LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN
# ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
# POSSIBILITY OF SUCH DAMAGE.
#
############################################################################

px4_add_module(
	MODULE modules__test
	MAIN test
	COMPILE_FLAGS
	SRCS
		test_main.cpp
	)

px4_add_module(
	MODULE modules__test_second
	MAIN test_second
	COMPILE_FLAGS
	SRCS
		test_main.cpp
	)
```

**关键要点**：
- 使用`px4_add_module`函数定义模块
- `MODULE`参数格式：`modules__<module_name>`
- `MAIN`参数：模块名（不是函数名）
- 每个命令需要单独的`px4_add_module`调用
- 可以使用相同的源文件

### 步骤4：创建Kconfig文件

创建`Kconfig`文件，配置模块选项：

```
menuconfig MODULES_TEST
	bool "test"
	default y
	---help---
		Enable support for test module

menuconfig USER_TEST
	bool "test running as userspace module"
	default y
	depends on BOARD_PROTECTED && MODULES_TEST
	---help---
		Put test in userspace memory
```

**关键要点**：
- 使用`menuconfig`定义配置选项
- `MODULES_TEST`：模块是否启用
- `USER_TEST`：模块是否在用户空间运行
- `default y`：默认启用

### 步骤5：编译模块

在PX4根目录下执行编译：

```bash
cd /home/lixj/Experiment/PX4-直接修改驱动/PX4-Autopilot
make px4_fmu-v3_default
```

**编译过程**：
1. CMake配置阶段
2. 生成构建文件
3. 编译源文件
4. 链接生成固件

### 步骤6：验证命令注册

编译完成后，验证命令是否正确注册：

```bash
grep "test" build/px4_fmu-v3_default/NuttX/px4.bdat
```

**预期输出**：
```
{ "test", SCHED_PRIORITY_DEFAULT, 2048, test_main },
{ "test_second", SCHED_PRIORITY_DEFAULT, 2048, test_second_main },
```

### 步骤7：运行测试

1. **刷写固件**：将生成的固件刷写到硬件
2. **连接NSH终端**：通过串口或USB连接NSH
3. **执行命令**：

```bash
nsh> test
test success

nsh> test_second
test_second success
```

#### 验证命令存在

在NSH中可以使用以下命令验证：

```bash
nsh> help
# 查看所有可用命令，应该包含test和test_second

nsh> test help
# 如果实现了帮助功能，会显示帮助信息
```

## 在现有模块中添加新命令

### 添加test_second命令的步骤

在现有的test模块中添加test_second命令，展示了如何在单个模块中实现多个命令：

#### 1. 修改CMakeLists.txt
在现有的`px4_add_module`调用后，添加新的模块定义：

```cmake
px4_add_module(
	MODULE modules__test_second
	MAIN test_second
	COMPILE_FLAGS
	SRCS
		test_main.cpp
	)
```

**关键要点**：
- `MODULE`参数必须是唯一的：`modules__test_second`
- `MAIN`参数决定NSH命令名：`test_second`
- 可以使用相同的源文件：`test_main.cpp`

#### 2. 修改源代码
在`test_main.cpp`中添加新函数：

```cpp
extern "C" __EXPORT int test_second_main(int argc, char *argv[]);

int test_second_main(int argc, char *argv[])
{
	PX4_INFO("test_second success");
	return 0;
}
```

**关键要点**：
- 函数名必须是`<MAIN参数>_main`：`test_second_main`
- 必须使用`extern "C" __EXPORT`声明导出
- 函数签名必须匹配：`int (int argc, char *argv[])`

#### 3. 编译和验证
```bash
make px4_fmu-v3_default
grep "test" build/px4_fmu-v3_default/NuttX/px4.bdat
```

#### 4. 运行测试
```bash
nsh> test
test success

nsh> test_second
test_second success
```

### 注意事项

1. **函数命名限制**：
   - C/C++函数名不能包含连字符（-）
   - 使用下划线（_）代替连字符
   - `MAIN test-second` → 函数名`test_second_main`

2. **模块唯一性**：
   - 每个`px4_add_module`调用必须有唯一的`MODULE`参数
   - `MODULE modules__test`和`MODULE modules__test_second`是不同的模块

3. **源文件共享**：
   - 多个模块可以共享同一个源文件
   - 所有函数都在同一个文件中定义

## 扩展功能

### 添加参数支持

```cpp
#include <px4_platform_common/param.h>

int test_main(int argc, char *argv[])
{
	if (argc < 2) {
		PX4_INFO("Usage: test <message>");
		return 1;
	}

	PX4_INFO("test success: %s", argv[1]);
	return 0;
}
```

### 添加帮助功能

```cpp
int test_main(int argc, char *argv[])
{
	if (argc > 1 && strcmp(argv[1], "help") == 0) {
		PX4_INFO("Test module - prints test success message");
		PX4_INFO("Usage: test [help]");
		return 0;
	}

	PX4_INFO("test success");
	return 0;
}
```

## 常见错误和解决方案

### 错误1：函数声明冲突

**错误信息**：
```
error: conflicting declaration of 'int test_main(int, char**)' with 'C' linkage
```

**原因**：同时使用了`static`和`extern "C"`声明

**解决方案**：移除`static`关键字，只使用`extern "C" __EXPORT`

### 错误2：未定义引用

**错误信息**：
```
undefined reference to 'test_main_main'
```

**原因**：`MAIN`参数和函数名不匹配

**解决方案**：
- `MAIN test` → 函数名`test_main`
- `MAIN test_second` → 函数名`test_second_main`

### 错误3：函数名包含连字符

**错误信息**：
```
error: expected '=', ',', ';', 'asm' or '__attribute__' before '-' token
```

**原因**：C/C++函数名不能包含连字符

**解决方案**：使用下划线代替连字符

## test命令在NSH中的注册机制

### 命令注册流程

1. **CMakeLists.txt定义**：
   ```cmake
   px4_add_module(
       MODULE modules__test
       MAIN test
       SRCS test_main.cpp
   )
   ```

2. **函数导出**：
   ```cpp
   extern "C" __EXPORT int test_main(int argc, char *argv[]);
   ```

3. **生成命令表**：
   - 编译时生成`px4.bdat`文件
   - 包含所有注册的命令信息

4. **NuttX集成**：
   - `px4.bdat`被复制到NuttX构建目录
   - 生成`builtin_list.h`和`builtin_proto.h`
   - 注册到NSH命令系统

### 关键文件

1. **`build/px4_fmu-v3_default/NuttX/px4.bdat`**：
   ```
   { "test", SCHED_PRIORITY_DEFAULT, 2048, test_main },
   { "test_second", SCHED_PRIORITY_DEFAULT, 2048, test_second_main },
   ```

2. **`platforms/nuttx/NuttX/apps/builtin/Makefile`**：
   - 处理`.bdat`和`.pdat`文件
   - 生成`builtin_list.h`和`builtin_proto.h`

3. **`platforms/nuttx/NuttX/apps/builtin/builtin_list.h`**：
   - 包含所有内置命令的数组
   - NSH使用此文件注册命令

### 命令注册机制总结

1. **模块定义**：通过`px4_add_module`定义模块和命令
2. **函数导出**：使用`extern "C" __EXPORT`导出C兼容函数
3. **命名规则**：`MAIN`参数决定命令名，函数名必须是`<MAIN>_main`
4. **构建集成**：PX4构建系统自动处理命令注册
5. **NSH集成**：NuttX将命令集成到NSH中

## 通用实现步骤总结

### 创建新PX4模块的通用流程

#### 1. 目录结构
```
src/modules/<module_name>/
├── <module_name>_main.cpp    # 主程序文件
├── CMakeLists.txt            # 构建配置文件
└── Kconfig                   # 配置选项文件
```

#### 2. 源代码模板
```cpp
#include <px4_platform_common/px4_config.h>
#include <px4_platform_common/log.h>
#include <px4_platform_common/module.h>

extern "C" __EXPORT int <module_name>_main(int argc, char *argv[]);

int <module_name>_main(int argc, char *argv[])
{
    PX4_INFO("<module_name> success");
    return 0;
}
```

#### 3. CMakeLists.txt模板
```cmake
px4_add_module(
    MODULE modules__<module_name>
    MAIN <module_name>
    COMPILE_FLAGS
    SRCS
        <module_name>_main.cpp
    )
```

#### 4. Kconfig模板
```
menuconfig MODULES_<MODULE_NAME_UPPER>
    bool "<module_name>"
    default y
    ---help---
        Enable support for <module_name> module

menuconfig USER_<MODULE_NAME_UPPER>
    bool "<module_name> running as userspace module"
    default y
    depends on BOARD_PROTECTED && MODULES_<MODULE_NAME_UPPER>
    ---help---
        Put <module_name> in userspace memory
```

#### 5. 编译和测试
```bash
make px4_fmu-v3_default
grep "<module_name>" build/px4_fmu-v3_default/NuttX/px4.bdat
```

### 添加多个命令的通用流程

#### 1. 修改CMakeLists.txt
为每个命令添加独立的`px4_add_module`调用：

```cmake
px4_add_module(
    MODULE modules__<module_name>
    MAIN <module_name>
    SRCS <module_name>_main.cpp
)

px4_add_module(
    MODULE modules__<module_name>_<command>
    MAIN <module_name>_<command>
    SRCS <module_name>_main.cpp
)
```

#### 2. 修改源代码
添加对应的函数：

```cpp
extern "C" __EXPORT int <module_name>_main(int argc, char *argv[]);
extern "C" __EXPORT int <module_name>_<command>_main(int argc, char *argv[]);

int <module_name>_main(int argc, char *argv[])
{
    PX4_INFO("<module_name> success");
    return 0;
}

int <module_name>_<command>_main(int argc, char *argv[])
{
    PX4_INFO("<module_name>_<command> success");
    return 0;
}
```

### 关键规则总结

1. **命名规则**：
   - 模块名：小写，使用下划线
   - 函数名：`<MAIN参数>_main`
   - MODULE参数：`modules__<module_name>`

2. **函数声明**：
   - 必须使用`extern "C" __EXPORT`
   - 函数签名：`int (int argc, char *argv[])`

3. **构建配置**：
   - 每个命令需要独立的`px4_add_module`调用
   - 可以使用相同的源文件

4. **编译验证**：
   - 检查`px4.bdat`文件确认命令注册
   - 在NSH中测试命令执行

通过遵循这些通用步骤，可以快速创建新的PX4模块并实现多个NSH命令。
