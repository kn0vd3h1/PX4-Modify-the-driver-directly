#include <px4_platform_common/module.h>
#include <px4_platform_common/px4_work_queue/ScheduledWorkItem.hpp>
#include <uORB/uORB.h>
// #include <uORB/topics/mmio_access.h>  // 暂时注释，等待uORB主题生成
#include "mmio_log.h"          // 你的双缓冲接口
#include "mmio_wrap.h"         // now_us()

// 临时定义mmio_access_s结构体，等待uORB主题生成
struct mmio_access_s {
    uint64_t timestamp;
    uint32_t addr;
    uint32_t val_before;
    uint32_t val_after;
    uint8_t  size;
    uint8_t  type;
    uint16_t task_id;
    uint32_t pc;
    uint32_t seq;
};

using namespace time_literals;

class MmioUlogBridge : public px4::ScheduledWorkItem
{
public:
    MmioUlogBridge() : ScheduledWorkItem(MODULE_NAME, px4::wq_configurations::lp_default) {}
    ~MmioUlogBridge() override { ScheduleClear(); }

    bool init()
    {
        // 暂时注释uORB相关代码，等待uORB主题生成
        // _pub = orb_advertise(ORB_ID(mmio_access), nullptr);
        // if (_pub == nullptr) return false;
        ScheduleOnInterval(10_ms);          // 100 Hz 可改
        return true;
    }

private:
    void Run() override
    {
        /* 1. 后台缓冲区满就换 */
        if (mmio_log_should_swap()) mmio_log_swap_buffers();

        /* 2. 一次性把后台数据全搬走 - 使用静态变量避免栈帧过大 */
        static mmio_log_entry_t ents[MMIO_RING_SIZE];
        int n = mmio_log_get_background_data(ents, MMIO_RING_SIZE);
        if (n == 0) return;

        // 暂时注释uORB发布代码，等待uORB主题生成
        /*
        for (int i = 0; i < n; ++i) {
            mmio_access_s pkt{};
            pkt.timestamp   = ents[i].timestamp;
            pkt.addr        = ents[i].addr;
            pkt.val_before  = ents[i].val_before;
            pkt.val_after   = ents[i].val_after;
            pkt.size        = ents[i].size;
            pkt.type        = ents[i].type;
            pkt.task_id     = ents[i].task_id;
            pkt.seq         = ents[i].seq;
            orb_publish(ORB_ID(mmio_access), _pub, &pkt);
        }
        */
        mmio_log_clear_background_buffer();   // 清空后台缓冲
    }

    orb_advert_t _pub{nullptr};
};

/* 模块入口 */
extern "C" __EXPORT int mmio_ulog_bridge_main(int argc, char *argv[])
{
    if (argc > 1 && !strcmp(argv[1], "start")) {
        static MmioUlogBridge *inst = new MmioUlogBridge;
        if (!inst || !inst->init()) {
            PX4_ERR("start failed");
            return -1;
        }
        PX4_INFO("mmio_ulog_bridge started");
        return 0;
    }
    PX4_INFO("usage: mmio_ulog_bridge start");
    return -1;
}
