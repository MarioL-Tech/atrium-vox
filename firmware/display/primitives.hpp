#pragma once
#include "../src/vox.hpp"
#include <algorithm>
#include <cmath>

namespace vox {
using Color = uint16_t;
constexpr Color rgb(int r, int g, int b) {
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3);
}
constexpr Color violet = rgb(153,135,255), blue = rgb(146,197,255);
constexpr Color mint = rgb(124,248,236), aqua = rgb(38,233,225);
constexpr Color turquoise = rgb(20,200,246), white = rgb(238,251,255);
constexpr Color ink = rgb(10,14,31), rose = rgb(255,132,161);

// Five columns per capital, low bit on top. Local labels only.
inline constexpr uint8_t letters[][5] = {
    {126,9,9,9,126}, {127,73,73,73,54}, {62,65,65,65,34}, {127,65,65,34,28},
    {127,73,73,73,65}, {127,9,9,9,1}, {62,65,73,73,122}, {127,8,8,8,127},
    {0,65,127,65,0}, {}, {127,8,20,34,65}, {127,64,64,64,64},
    {127,2,12,2,127}, {127,4,8,16,127}, {62,65,65,65,62},
    {127,9,9,9,6}, {}, {127,9,25,41,70}, {38,73,73,73,50},
    {1,1,127,1,1}, {63,64,64,64,63}, {31,32,64,32,31}, {63,64,48,64,63},
    {99,20,8,20,99}, {3,4,120,4,3}, {97,81,73,69,67}
};
inline constexpr uint8_t digits[][5] = {
    {62,65,65,65,62},{0,66,127,64,0},{98,81,73,73,70},{34,65,73,73,54},
    {24,20,18,127,16},{39,69,69,69,57},{62,73,73,73,50},{1,113,9,5,3},
    {54,73,73,73,54},{38,73,73,73,62},{0,0,20,0,0}
};

template<class Canvas>
void caption(Canvas& screen, std::string_view label, int top, Color color) {
    int left = 121-6*int(label.size());
    for (char c : label) {
        const auto glyph = c >= 'A' && c <= 'Z' ? letters[c-'A'] :
                           c >= '0' && c <= ':' ? digits[c-'0'] : nullptr;
        if (c=='.') for(int y=10;y<14;++y) screen.span(left+3,top+y,4,color);
        if (glyph) for (int x=0; x<5; ++x)
            for (int y=0; y<14; ++y)
                if (glyph[x] & (1 << (y/2))) screen.span(left+2*x,top+y,2,color);
        left += 12;
    }
}

inline Color scale(Color c, unsigned percent) {
    return (((c>>11)*percent/100)<<11) | ((((c>>5)&63)*percent/100)<<5)
        | ((c&31)*percent/100);
}

}
