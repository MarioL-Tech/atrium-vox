#pragma once
#include "../sim/virtual.hpp"

namespace synthetic {
// Fixed decoded T1 callbacks only. Never pass the projected answer to TTS.
struct Projection final : vox::sim::FixturePeer {
    static constexpr const char* draftLine="Anzeige wird geprueft.";
    static constexpr const char* finalLine="Prüfe die Anzeige & <OK> zuerst. Licht bleibt aus.";
    Json text(const std::string& id,bool final) const override {
        auto event=FixturePeer::text(id,final);
        if(final) event["reply"]=finalLine;
        else event["text"]=draftLine;
        return event;
    }
};
}
