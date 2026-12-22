#pragma once
#include "../sim/virtual.hpp"

namespace synthetic {
// Fixed decoded T1 callbacks only. Never pass the projected answer to TTS.
struct Projection final : vox::sim::FixturePeer {
    Json text(const std::string& id,bool final) const override {
        auto event=FixturePeer::text(id,final);
        if(final) event["reply"]="Prüfe die Anzeige & <OK> zuerst. Licht bleibt aus.";
        else event["text"]="Anzeige wird geprueft.";
        return event;
    }
};
}
