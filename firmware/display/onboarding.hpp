#pragma once
#include "pairing.hpp"

namespace vox {
// Matrix includes four modules of quiet space on every edge. Fit the
// complete square inside the circular panel without resampling any module.
template<class Canvas>
void setupDisc(Canvas& screen) {
    for(int y=0;y<240;++y) {
        screen.span(0,y,240,0);
        int dy=y-120;
        for(int r:{118,116}) if(std::abs(dy)<=r) {
            int dx=int(std::sqrt(float(r*r-dy*dy)));
            screen.span(120-dx,y,2*dx+1,r==118 ? scale(aqua,45) : ink);
        }
    }
}

template<class Canvas,class Matrix>
bool setupQr(Canvas& screen,const Matrix& matrix,std::string_view title,
             std::string_view hint) {
    setupDisc(screen);
    int size=matrix.width();
    if(size<29 || size>53 || size!=matrix.height()) return false;
    int factor=164/size;
    int left=120-size*factor/2;
    caption(screen,title,18,aqua);
    for(int row=0;row<size;++row) for(int y=0;y<factor;++y) {
        int line=left+row*factor+y;
        screen.span(left,line,size*factor,0xffff);
        for(int x=0;x<size;++x) if(matrix.get(x,row))
            screen.span(left+x*factor,line,factor,0);
    }
    caption(screen,hint,207,white);
    return true;
}

template<class Canvas>
void setupPin(Canvas& screen,std::string_view pin) {
    setupDisc(screen);
    if(pin.size()!=64) return;
    caption(screen,"CHECK SHA256",38,aqua);
    for(int i=0;i<4;++i) caption(screen,pin.substr(i*16,16),76+i*23,white);
    caption(screen,"MATCH ONLY",183,blue);
}
}
