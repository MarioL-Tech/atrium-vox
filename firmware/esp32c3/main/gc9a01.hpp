#pragma once
#include "display_first.hpp"
#include "gc9a01_reference.hpp"

namespace vox {
enum class ReferenceFrame { Pattern, IdleFace };

// Write-only candidate. A completed transfer is not panel identification
// or proof of visibility. Neither offline reference frame is selected by
// the application; the default still models the R6 wire sequence.
template<class Bus,bool Diagnostic=false,ReferenceFrame Frame=ReferenceFrame::Pattern>
class GC9A01 {
    static_assert(Diagnostic || Frame==ReferenceFrame::Pattern,
                  "Reference frame selection requires the offline diagnostic");
    Bus& bus;
    DisplayFirst frame;
    bool attempted=false, configured=false;

    bool command(uint8_t cmd,const void* bytes=nullptr,size_t size=0) {
        return transmit(bus,cmd,bytes,size);
    }

    template<class> friend class IdlePainter;
    template<class,class> friend class DisplayWindow;
    static bool transmit(Bus& bus,uint8_t cmd,const void* bytes,size_t size) {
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

    bool diagnostic() {
        for (const auto& entry:gc9a01::reference) {
            if (entry.count>sizeof entry.parameters ||
                !command(entry.command,entry.parameters,entry.count)) return false;
            if (entry.delayMs) bus.delayMs(entry.delayMs);
        }
        configured=true;
        const bool sent=frame.show<Frame==ReferenceFrame::Pattern>(*this);
        configured=false;
        if (!sent) return false;
        // Bound the successful diagnostic, not power or physical exposure.
        // The module has no backlight control and SPI has no acknowledgment.
        bus.delayMs(2000);
        if (!command(0x28) || !command(0x10)) return false;
        bus.delayMs(150);
        return true;
    }

    bool draw() {
        bus.delayMs(20);
        if (!bus.reset(true)) return false;
        bus.delayMs(20);
        if (!bus.reset(false)) return false;
        bus.delayMs(150);
        if constexpr (Diagnostic) return diagnostic();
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
