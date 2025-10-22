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
# px4_add_module(
#     MODULE modules__mmio_monitor_attack
#     MAIN mmio_monitor_attack
#     COMPILE_FLAGS
#     SRCS
#         mmio_log.c
#         mmio_wrap.c
#         mmio_writer.c
#         mmio_monitor.c
# )
