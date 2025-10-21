# PX4模块构建配置 - MMIO监控模块
# 定义MMIO监控模块的构建规则和依赖关系
px4_add_module(
	MODULE modules__mmio_monitor  # 模块名称：mmio_monitor
	MAIN mmio_monitor             # 主程序入口点
	SRCS                          # 源文件列表
		mmio_log.c               # MMIO日志记录功能实现
		mmio_wrap.c              # MMIO访问包装函数实现
		mmio_monitor.c           # MMIO监控主程序实现
		mmio_attack_sim.c        # MMIO攻击模拟程序实现
	DEPENDS                       # 依赖项（当前为空）
	)
