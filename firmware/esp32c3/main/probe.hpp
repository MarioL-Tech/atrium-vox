#pragma once
#include "../../communication/mock.hpp"
#include "../../display/strips.hpp"

namespace vox {
// Same test on the host and C3. No peripheral access or real audio.
class Probe {
    Mock mock;
    Meter meter;
    Vox device{mock,meter};
    Strips<> display;

    bool draw(State expected, uint32_t ms) {
        if (device.state()!=expected) return false;
        int rows=0;
        bool indicator=false;
        display.draw(device,ms,meter.peak,false,[&](int, const auto& pixels) {
            for (const auto& row:pixels) {
                if (rows==30) indicator=row[120]==rose;
                for (auto color:row) checksum=checksum*33u+color;
                ++rows;
            }
        });
        return rows==240 && indicator==(expected==State::Listening);
    }
public:
    uint32_t checksum=0;

    bool run() {
        device.link(true);
        device.talk(true);
        device.talk(false);
        if (mock.submissions || !draw(State::Muted,0)) return false;
        device.mute(false);
        if (!draw(State::Idle,10)) return false;
        device.talk(true);
        if (!draw(State::Listening,20)) return false;
        device.talk(false);
        if (!draw(State::Processing,40)) return false;
        for (int i=1;i<=52;++i) mock.step(device,20*i);
        const Ticket id=mock.lastTurn;
        if (!id || meter.blocks!=2 || !meter.peak || !draw(State::Speaking,1040)) return false;
        if (!device.frame(id,2,Block{},1040) || device.pending()!=1) return false;
        device.interrupt();
        if (meter.peak || device.pending() || mock.stops!=1) return false;
        device.link(false);
        if (!draw(State::Disconnected,1060)) return false;
        device.link(true);
        bool stale=device.frame(id,3,Block{},1080);
        device.mute(true);
        device.link(false);
        return !stale && !meter.peak && !device.pending() && mock.submissions==1;
    }
};
}
