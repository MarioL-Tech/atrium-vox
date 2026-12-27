#pragma once
#include "gc9a01.hpp"

namespace vox {
// Offline only. One exclusive, synchronous, already configured 240x240 RGB565
// sink. Its owner supplies idleEpoch(): a stable nonzero uint32_t, never
// reused or wrapped. Retire it BEFORE
// any other write, scene/mapping change, reset, sleep or uncertain continuity.
// No such owner in the application. This neither starts nor wakes a display.
template<class Bus>
class IdlePainter {
    struct Rect {
        uint8_t x=240,y=240,right=0,bottom=0; // half-open
        int width() const { return right-x; }
        int height() const { return bottom-y; }
        bool operator==(Rect b) const {
            return x==b.x && y==b.y && right==b.right && bottom==b.bottom;
        }
        Rect unite(Rect b) const {
            return {std::min(x,b.x),std::min(y,b.y),std::max(right,b.right),std::max(bottom,b.bottom)};
        }
    };
    // Only the two neutral aqua ovals move in face(Idle,ms) without a
    // device. Their bounds include bounce, glance AND the independent blink.
    struct Pose {
        Rect eyes[2];
        bool valid=true;
        void span(int x,int y,int n,Color c) {
            if (c!=aqua) return;
            int side=x>=120;
            if (x<57+side*78 || x>105+side*78 || n<=0 || n>106+side*78-x || y<75 || y>145) {
                valid=false;
                return;
            }
            auto& eye=eyes[side];
            eye=eye.unite({uint8_t(x),uint8_t(y),uint8_t(x+n),uint8_t(y+1)});
        }
        bool complete() const {
            for (auto eye:eyes)
                if (eye.width()!=35 || eye.height()<9 || eye.height()>67) return false;
            return valid;
        }
    };
    struct Tile {
        alignas(4) uint8_t bytes[8*240*2];
        Rect clip;
        void span(int x,int y,int n,Color c) {
            if (y<clip.y || y>=clip.bottom) return;
            for (int i=std::max(x,int(clip.x));i<std::min(x+n,int(clip.right));++i) {
                int k=2*((y-clip.y)*clip.width()+i-clip.x);
                bytes[k]=uint8_t(c>>8);
                bytes[k+1]=uint8_t(c);
            }
        }
    } tile;
    // Measure and paint through one face<Canvas> specialization. Neither
    // view outlives its synchronous render call.
    struct Canvas {
        Tile& tile;
        Pose* measure;
        void span(int x,int y,int n,Color c) {
            if (measure) measure->span(x,y,n,c);
            else tile.span(x,y,n,c);
        }
    };
    Bus& bus;
    uint32_t epoch;
    Rect committed[2];
    bool seeded=false,busy=false;

    bool current() const {
        if (!epoch) return false;
        const uint32_t observed=bus.idleEpoch();
        return epoch && epoch==observed; // include invalidation during observation
    }

    // Recheck even between FIFO bursts. Still release CS on a failed command.
    struct Guard {
        IdlePainter& owner;
        // send() checks immediately before transmit selects the panel.
        bool select(bool active) { return owner.bus.select(active); }
        bool data(bool active) { return owner.current() && owner.bus.data(active); }
        bool write(const uint8_t* p,size_t n) { return owner.current() && owner.bus.write(p,n); }
    };
    friend class DisplayFirst;
    bool send(uint8_t cmd,const void* bytes,size_t size) {
        Guard io{*this};
        return current() && GC9A01<Guard>::transmit(io,cmd,bytes,size) && current();
    }

    bool paint(Rect area,uint32_t ms) {
        // Odd eye widths get one real neighbor, never wire padding. Right
        // edge <=184 before expansion. Every row and FIFO tail is word-sized.
        if (area.width()%2) ++area.right;
        const int rows=int(sizeof tile.bytes)/(2*area.width());
        for (int top=area.y;top<area.bottom;top+=rows) {
            const Rect clip{area.x,uint8_t(top),area.right,uint8_t(std::min(top+rows,int(area.bottom)))};
            tile.clip=clip;
            const size_t count=2*clip.width()*clip.height();
            std::memset(tile.bytes,0,count);
            Canvas pixels{tile,nullptr};
            face(pixels,State::Idle,ms); // include the old eyes' background
            const uint8_t columns[]={0,clip.x,0,uint8_t(clip.right-1)};
            const uint8_t lines[]={0,clip.y,0,uint8_t(clip.bottom-1)};
            if (!DisplayFirst::window(*this,columns,lines,tile.bytes,count)) return false;
        }
        return true;
    }

    bool render(uint32_t ms) {
        Pose next;
        Canvas bounds{tile,&next};
        face(bounds,State::Idle,ms);
        if (!next.complete()) return false;
        if (!seeded) {
            if (!paint({0,0,240,240},ms)) return false;
        } else {
            for (int i=0;i<2;++i) {
                Rect eye=next.eyes[i];
                if (!(eye==committed[i]) && !paint(eye.unite(committed[i]),ms)) return false;
            }
        }
        if (!current()) return false;
        std::copy_n(next.eyes,2,committed);
        seeded=true;
        return true;
    }
public:
    // Keep off the task stack. Even a new instance must paint its own seed.
    explicit IdlePainter(Bus& sink):bus(sink),epoch(sink.idleEpoch()) {}
    IdlePainter(const IdlePainter&)=delete;
    void invalidate() { epoch=0; }
    bool draw(uint32_t ms) {
        if (busy) {
            invalidate();
            return false;
        }
        busy=true;
        bool ok=current() && render(ms);
        if (!ok) invalidate();
        busy=false;
        return ok;
    }
};
}
