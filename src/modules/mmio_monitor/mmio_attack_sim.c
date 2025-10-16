#include "mmio_wrap.h"
#include <stdio.h>
#include <unistd.h>

#define TEST_ADDR 0x40010000U

__EXPORT int mmio_attack_sim_main(int argc, char *argv[])
{
    printf("[mmio_attack_sim] starting simulated MMIO attack...\n");

    for (int i = 0; i < 1000; i++) {
        HW_WRITE32(TEST_ADDR, i);
        usleep(1000);  // 1 kHz 写入
    }

    printf("[mmio_attack_sim] done.\n");
    return 0;
}
