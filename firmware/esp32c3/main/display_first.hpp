#pragma once
#include "../../display/face.hpp"
#include <cstring>

namespace vox {
// One idle face for a 240x240, zero-offset DCS panel already configured
// for RGB565. No pin selection, controller initialization or backlight.
// Keep this object off the task stack. The sink must finish each command
// and its data synchronously; reject the frame on the first failure.
class DisplayFirst {
    uint8_t bytes[8][240][2]{};
    int top=0;
    bool attempted=false;

    template<class> friend class IdlePainter;
    template<class Panel>
    static bool window(Panel& panel,const uint8_t (&columns)[4],const uint8_t (&rows)[4],
                       const void* pixels,size_t count) {
        return panel.send(0x2a,columns,sizeof columns) &&
               panel.send(0x2b,rows,sizeof rows) &&
               panel.send(0x2c,pixels,count);
    }
public:
    void span(int x,int y,int n,Color c) {
        if (y<top || y>=top+8) return;
        for (int i=std::max(0,x); i<std::min(240,x+n); ++i) {
            auto& pixel=bytes[y-top][i];
            pixel[0]=uint8_t(c>>8);
            pixel[1]=uint8_t(c);
        }
    }

    template<bool Diagnostic=false,class Panel>
    bool show(Panel& panel) {
        if (attempted || !panel.ready()) return false;
        attempted=true;
        const uint8_t columns[]={0,0,0,239};
        for (top=0;top<240;top+=8) {
            std::memset(bytes,0,sizeof bytes);
            if constexpr (Diagnostic) {
                // Asymmetric landmarks remain inside the round aperture:
                // white cross above and left of center, black lower right.
                for (int y=top;y<top+8;++y) {
                    if (y>=104 && y<112) span(0,y,240,0xffff);
                    else {
                        span(0,y,88,y<104 ? 0xf800 : 0x001f);
                        span(88,y,8,0xffff);
                        span(96,y,144,y<104 ? 0x07e0 : 0);
                    }
                }
            } else face(*this,State::Idle,0);
            const uint8_t rows[]={0,uint8_t(top),0,uint8_t(top+7)};
            if (!window(panel,columns,rows,bytes,sizeof bytes)) return false;
        }
        return true;
    }
};
}
