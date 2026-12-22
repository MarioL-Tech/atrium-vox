#pragma once
#include "../firmware/communication/mock.hpp"

namespace vox::demo { class Conversation; }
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

private:
    friend class demo::Conversation;
    bool handsFree=false;
    Sink* const localGreetings;
    Output bound=Output::Text;
    bool boundOnce=false,boundHeld=false;
    // Availability is not permission. Only a fresh selection can clear
    // a loss. A one-shot never changes the persistent hold.
    bool held=false,onceHeld=false;
    bool nextHeld() const { return temporary ? onceHeld : held; }
    Output effective(Output out,bool blocked) const {
        if(blocked || !online[unsigned(out)]) return Output::Text;
        if(privacy && out!=Output::Headphones) return Output::Text;
        return out;
    }
    void changing(Vox& device) {
        if(producing) device.interrupt();
        else if(localGreetings) localGreetings->silence();
    }
public:
    explicit AudioRoutes(Sink* greetings=nullptr):localGreetings(greetings) {}
    // Fixed greetings have only an SDL sink. A remote selection never
    // authorizes local announcements.
    bool mayGreet(const Sink& sink) const {
        if(&sink!=localGreetings || privacy || handsFree) return false;
        if(producing) return bound==Output::Vox && current==Output::Vox;
        return preference==Output::Vox && resolve()==Output::Vox;
    }

    Output requested() const { return temporary ? once : preference; }
    // Keep the choice (including an unavailable choice) attached to this
    // reply. The next preference may already differ after a one-shot.
    Output selected() const { return producing ? bound : requested(); }
    bool oneShot() const { return producing ? boundOnce : temporary; }
    bool needsSelection() const { return producing ? boundHeld : nextHeld(); }
    void toggleAvailability(Vox& device) {
        auto out=selected();
        available(device,out,!online[unsigned(out)]);
    }
    Output resolve() const { return effective(requested(),nextHeld()); }
    // Display only: show the return route without consuming an override.
    Output persistentOutput() const { return effective(preference,held); }
    bool persistentHeld() const { return held; }
    // Local owner input only. Never feed model responses to this fixture.
    bool select(Vox& device,std::string_view phrase,bool oneReply=false) {
        for (unsigned i=0;i<5;++i) if (phrase==phrases[i]) {
            changing(device);
            temporary=oneReply;
            if (oneReply) {
                once=Output(i);
                onceHeld=!online[i];
            } else {
                preference=Output(i);
                held=!online[i];
            }
            return true;
        }
        return false;
    }
    void setPrivate(Vox& device,bool enabled) {
        if (privacy!=enabled) changing(device);
        privacy=enabled;
    }
    void available(Vox& device,Output out,bool up) {
        if (out<Output::Headphones || out>Output::TV) return;
        online[unsigned(out)]=up;
        if(up) return;
        if(preference==out) held=true;
        if(temporary && once==out) onceHeld=true;
        if(producing && bound==out) boundHeld=true;
        if(producing && current==out) device.interrupt();
    }
    Binding submitSynthetic(Ticket id) override {
        auto binding=Mock::submitSynthetic(id);
        bound=requested();
        boundOnce=temporary;
        boundHeld=nextHeld();
        current=binding.silent || binding.target!=Destination::Here ? Output::Text : resolve();
        temporary=false;
        binding.silent=current!=Output::Vox;
        return binding;
    }
    void disconnected() override {
        Mock::disconnected();
        if(preference>=Output::Headphones && preference<=Output::TV) held=true;
        // Never drop a pending one-turn restriction into the local
        // default on reconnect. Keep only a silent next submission.
        if(temporary) onceHeld=true;
        current=Output::Text;
    }
};
}
