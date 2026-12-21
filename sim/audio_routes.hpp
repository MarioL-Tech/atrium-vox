#pragma once
#include "../firmware/communication/mock.hpp"

namespace vox {
// Desktop policy fixture only. Unlike a V handoff, the conversation stays on Vox.
struct AudioRoutes : Mock {
    enum class Output { Vox, Headphones, Laptop, TV, Text };
    static constexpr const char* names[]={"Vox","Headphones","Laptop","TV","Text"};
    static constexpr std::string_view phrases[]={
        "Sprich über Vox", "Sprich über meine Kopfhörer", "Sprich über den Laptop",
        "Sprich über den Fernseher", "Antworte nur schriftlich"
    };
    Output preference=Output::Vox, once=Output::Vox, current=Output::Text;
    bool temporary=false, privacy=false;
    // Availability is synthetic. Headphones represents a verified headphone sink only.
    bool online[5]={true,true,true,true,true};

    Output requested() const { return temporary ? once : preference; }
    Output resolve() const {
        auto out=requested();
        if (privacy) return out==Output::Headphones && online[1] ? out : Output::Text;
        return online[unsigned(out)] ? out : Output::Vox;
    }
    // Local owner input only. Never feed model responses to this fixture.
    bool select(Vox& device,std::string_view phrase,bool oneReply=false) {
        for (unsigned i=0;i<5;++i) if (phrase==phrases[i]) {
            if (producing) device.interrupt();
            temporary=oneReply;
            if (oneReply) once=Output(i);
            else preference=Output(i);
            return true;
        }
        return false;
    }
    void setPrivate(Vox& device,bool enabled) {
        if (privacy!=enabled && producing) device.interrupt();
        privacy=enabled;
    }
    void available(Vox& device,Output out,bool up) {
        if (out<Output::Headphones || out>Output::TV) return;
        online[unsigned(out)]=up;
        if (!up && producing && current==out) device.interrupt();
    }
    Binding submitSynthetic(Ticket id) override {
        auto binding=Mock::submitSynthetic(id);
        current=binding.silent || binding.target!=Destination::Here ? Output::Text : resolve();
        temporary=false;
        binding.silent=current!=Output::Vox;
        return binding;
    }
    void disconnected() override {
        Mock::disconnected();
        temporary=false;
        current=Output::Text;
    }
};
}
