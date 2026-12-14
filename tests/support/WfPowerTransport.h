#pragma once
#include "sony/transport/FakeTransport.h"
#include "sony/protocol/FrameCodec.h"
#include <atomic>

// Hardware-shaped, deterministic replies for the WF-1000XM6 2.0.5 profile.
// No incoming data is queued before the host actually sends its request.
class WfPowerTransport : public sony::transport::FakeTransport {
    std::atomic<uint8_t> seq{0};
public:
    std::atomic<int> connects{0};
    std::atomic<bool> silent{false}, offlineLeft{false}, dropNoise{false}, dropBattery{false};
    std::atomic<uint8_t> left{32}, right{67}, leftFlag{0}, rightFlag{0}, codec{2};
    void connect(const sony::transport::DeviceAddress& address) override {
        ++connects; clearIncoming(); seq=0;
        FakeTransport::connect(address);
    }
    void notify(std::vector<uint8_t> p) {
        using namespace sony::protocol;
        queueIncoming(FrameCodec::encode({DataType::DataMdr, static_cast<uint8_t>(seq++ & 1),std::move(p)}));
    }
    std::size_t send(std::span<const std::byte> bytes) override {
        using namespace sony::protocol;
        const auto n=FakeTransport::send(bytes);
        const auto frame=FrameCodec::decode({reinterpret_cast<const uint8_t*>(bytes.data()),bytes.size()});
        if (frame.type!=DataType::DataMdr || frame.payload.size()<2 || silent) return n;
        queueIncoming(FrameCodec::encode({DataType::Ack, static_cast<uint8_t>(1-(frame.sequence & 1)), {}}));
        const auto type=frame.payload[1];
        switch (frame.payload[0]) {
        case 0: notify({1,0,3,0,48,51,0,0}); break;
        case 0x04: notify({5,2,5,'2','.','0','.','5'}); break;
        case 0x12:
            if (type==1) notify({0x13,1,static_cast<uint8_t>(!offlineLeft),1});
            if (type==2) notify({0x13,2,codec.load()});
            break;
        case 0x22:
            if (dropBattery) break;
            if (type==9 || type==1) notify({0x23,type,static_cast<uint8_t>(offlineLeft ? 0 : left.load()),
                leftFlag.load(),right.load(),rightFlag.load(),100,100});
            if (type==10 || type==2) notify({0x23,type,100,0,30});
            break;
        case 0x26: notify({0x27,5,17,0}); break;
        case 0x56: notify({0x57,4,0,10,6,6,6,6,6,6,6,6,6,6}); break;
        case 0x66: if (!dropNoise) notify({0x67,0x19,1,1,0,0,20,0,0}); break;
        case 0xe6: notify({0xe7,1,0}); break;
        case 0xf6: notify({0xf7,0x0c,1,1}); break;
        }
        return n;
    }
};
