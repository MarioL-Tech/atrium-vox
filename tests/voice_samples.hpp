#pragma once
#include "../sim/voice_draft.hpp"
#include <cassert>

namespace synthetic {
using Json=vox::sim::VoiceDraft::Json;
inline Json event(Json start,const char* type) {
    start.erase("format");
    start["type"]=type;
    return start;
}
inline Json frame(const Json& start,unsigned seq,bool capture=false,bool silence=false) {
    auto f=event(start,capture ? "capture.frame" : "playback.frame");
    f["sequence"]=seq;
    unsigned char pcm[960]{},encoded[1281];
    if(!silence) { pcm[0]=0; pcm[1]=0x80; } // -32768 in little endian
    size_t used=0;
    assert(!mbedtls_base64_encode(encoded,sizeof encoded,&used,pcm,capture ? 640 : 960));
    f["audio"]=std::string(reinterpret_cast<char*>(encoded),used);
    return f;
}
}
