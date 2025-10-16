px4_add_module(
    MODULE modules__mmio_monitor
    MAIN mmio_monitor
    SRCS
        mmio_log.c
        mmio_wrap.c
        mmio_monitor.c
        mmio_attack_sim.c
    DEPENDS
    )
