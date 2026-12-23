#pragma once
#include "display_first.hpp"

namespace vox {
// Write-only candidate. A completed transfer is not panel identification
// or proof of visibility. No vendor-specific power/gamma register guesses.
template<class Bus>
class GC9A01 {
    Bus& bus;
    DisplayFirst frame;
    bool attempted=false, configured=false;

    bool command(uint8_t cmd,const void* bytes=nullptr,size_t size=0) {
        bool ok=bus.select(true) && bus.data(false) && bus.write(&cmd,1);
        auto p=static_cast<const uint8_t*>(bytes);
        if (ok && size) ok=bus.data(true);
        while (ok && size) {
            const size_t n=std::min<size_t>(64,size);
            ok=bus.write(p,n);
            size-=n;
            p+=n;
        }
        // Even a failed command must attempt to release the panel.
        return bus.select(false) && ok;
    }

    bool draw() {
        bus.delayMs(20);
        if (!bus.reset(true)) return false;
        bus.delayMs(20);
        if (!bus.reset(false)) return false;
        bus.delayMs(150);
        if (!command(0x11)) return false; // sleep out
        bus.delayMs(150);
        const uint8_t format=0x05, order=0x08; // 16-bit MCU interface, BGR
        if (!command(0x28) || !command(0x3a,&format,1) ||
            !command(0x36,&order,1) || !command(0x21) || !command(0x13)) return false;
        configured=true;
        const bool sent=frame.show(*this);
        configured=false;
        return sent && command(0x29); // display on only after all pixels
    }

    friend class DisplayFirst;
    bool ready() const { return configured; }
    bool send(uint8_t cmd,const void* bytes,size_t size) {
        return configured && command(cmd,bytes,size);
    }
public:
    explicit GC9A01(Bus& io):bus(io) {}
    GC9A01(const GC9A01&)=delete;
    bool showOnce() {
        if (attempted) return false;
        attempted=true;
        if (!bus.open()) return false;
        bool ok=draw();
        return bus.close() && ok;
    }
};
}
