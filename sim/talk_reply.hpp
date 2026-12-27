#pragma once
#include <SDL.h>
#include <memory>
#include <string>
#include <utility>

namespace vox::talk {
// One canvas, fixed font, wrap width and colour. Never key by string
// address, length or texture dimensions: another answer can reuse all three.
struct ReplyTexture {
    using Texture=std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)>;
    Texture pixels{nullptr,SDL_DestroyTexture};
    int w=0,h=0;

    // Called after drawing. Larger answers still use the ordinary frame-local texture.
    void retain(Texture next,int width,int height) {
        constexpr int maxPixels=2097152;
        if(width>0 && height>0 && width<=maxPixels/height) {
            pixels=std::move(next);
            w=width;
            h=height;
        } else pixels.reset();
    }
    // SessionCore clears the old reply on a successful submission, before
    // a later advance can receive the next one. Failed writes keep it.
    void afterAdvance(const std::string& reply) {
        if(reply.empty()) pixels.reset();
    }
    void event(Uint32 type) {
        if(type==SDL_RENDER_DEVICE_RESET || type==SDL_RENDER_TARGETS_RESET) pixels.reset();
    }
};
}
