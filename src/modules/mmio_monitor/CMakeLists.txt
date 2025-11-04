# mmio_monitor 主模块
px4_add_module(
    MODULE modules__mmio_monitor
    MAIN mmio_monitor
    COMPILE_FLAGS
    SRCS
        mmio_log.c
        mmio_wrap.c
        mmio_monitor.c
        mmio_anomaly_risk.c
    DEPENDS
        uORB
)

# 暂时注释mmio_ulog_bridge模块，避免链接冲突
# mmio_ulog_bridge 模块 - 包含必要的源文件
# px4_add_module(
#     MODULE modules__mmio_ulog_bridge
#     MAIN mmio_ulog_bridge
#     COMPILE_FLAGS
#     SRCS
#         mmio_log.c
#         mmio_wrap.c
#         mmio_ulog_bridge.cpp
#     DEPENDS
#         uORB
# )

# 添加条件编译支持
if(CONFIG_MMIO_MONITOR_ENABLED)
    target_compile_definitions(modules__mmio_monitor PRIVATE CONFIG_MMIO_MONITOR_ENABLED=1)
    # target_compile_definitions(modules__mmio_ulog_bridge PRIVATE CONFIG_MMIO_MONITOR_ENABLED=1)
endif()
