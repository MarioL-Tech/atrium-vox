#pragma once
#include "face.hpp"

namespace vox {
// Low-RAM reference path. Keep this scratch object off a small task stack.
// The consumer must finish with each strip before returning. Rendering repeats
// the scene per strip: compare throughput with a full buffer on the real board.
template<int Rows = 8>
struct Strips {
    static_assert(Rows>0 && 240%Rows==0);
    Color pixels[Rows][240]{};
    int top=0;
    void span(int x,int y,int n,Color c) {
        if (y>=top && y<top+Rows) std::fill_n(&pixels[y-top][x],n,c);
    }
    template<class Write>
    void draw(const Vox& device,uint32_t ms,int peak,bool waveform,Write write) {
        for (top=0;top<240;top+=Rows) {
            for (auto& row:pixels) std::fill_n(row,240,0);
            render(*this,device,ms,peak,waveform);
            write(top,pixels);
        }
    }
};
}
