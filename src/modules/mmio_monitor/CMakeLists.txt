px4_add_module(
    MODULE modules__mmio_monitor
    MAIN mmio_monitor
    COMPILE_FLAGS
    SRCS
        mmio_log.c
        mmio_wrap.c
        mmio_writer.c
        mmio_monitor.c
)

px4_add_module(
    MODULE modules__mmio_attack_sim
    MAIN mmio_attack_sim
    COMPILE_FLAGS
    SRCS
        mmio_log.c
        mmio_wrap.c
        mmio_writer.c
        mmio_attack_sim.c
)

# 添加条件编译支持
if(CONFIG_MMIO_MONITOR_ENABLED)
    target_compile_definitions(modules__mmio_monitor PRIVATE CONFIG_MMIO_MONITOR_ENABLED=1)
    target_compile_definitions(modules__mmio_attack_sim PRIVATE CONFIG_MMIO_MONITOR_ENABLED=1)
endif()
