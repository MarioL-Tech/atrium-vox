#pragma once
#include "../src/vox.hpp"

namespace vox {
struct Meter : Sink {
    int peak = 0;
    unsigned blocks = 0;
    void play(const Block& b) override {
        peak = 0;
        for (int sample : b) {
            if (sample < 0) sample = -sample;
            if (sample > peak) peak = sample;
        }
        ++blocks;
    }
    void silence() override { peak = 0; }
    bool drained() const override { return true; }
};

struct Mock : Adapter {
    // Scripted stand-ins for a future model's choice, not speech recognition.
    enum Topic { General, Puzzle, GoodNews, DifficultDay, Discovery, Mystery, Joke, Late,
                 Sarcasm, Compliment, Mishap, Embarrassed, Complex };
    Topic topic = General;
    Presence nextBot = Presence::Actuarius, source = Presence::Actuarius;
    Destination nextRoute = Destination::Here, target = Destination::Here;
    // A fake second client can follow the same synthetic ticket, never its audio.
    Ticket phone = 0, pc = 0, tvPreview = 0;
    bool reactOnly = false;
    void choose(Vox& device, Topic next) {
        topic = next;
        constexpr const char* hints[] = {"neutral","curious","joyful","caring","excited",
                                        "confused","laughing","sleepy","side-eye",
                                        "hearts","dizzy","shy","thinking"};
        auto profile = device.local.daily.profile;
        const bool gentle = topic == DifficultDay || topic == Late;
        const bool lively = topic == Discovery || topic == Joke;
        const char* hint = hints[topic];
        if (profile==Profile::Professional) hint = topic==Complex ? "thinking" : "neutral";
        if (profile==Profile::Mischievous && topic==General) hint = "side-eye";
        device.suggest(producing,hint,profile==Profile::Calm ? 35 : gentle ? 50 : 100,lively ? 3000 : 5000,
                       gentle ? Ring::Blue : lively ? Ring::Gold :
                       topic == Puzzle ? Ring::Violet : Ring::Teal,
                       lively ? Effect::Ripple : Effect::Breathe);
    }
    Ticket lastTurn = 0, producing = 0;
    uint32_t sequence = 0;
    bool command(Vox& device, Action action) {
        return producing && device.control(producing,source,++sequence,action);
    }
    // Simulate a trusted choice for this reply, never parse arbitrary text.
    bool display(Vox& device, DisplayIntent intent) {
        return device.displayIntent(producing, intent);
    }
    unsigned submissions = 0, stops = 0;
    uint32_t elapsed = 0;
    Binding submitSynthetic(Ticket id) override {
        source = nextBot;
        nextBot = Presence::Actuarius;
        target = nextRoute;
        nextRoute = Destination::Here;
        phone = target==Destination::Phone ? id : 0;
        pc = target==Destination::PC ? id : 0;
        tvPreview = target==Destination::TVPreview ? id : 0;
        ++submissions;
        lastTurn = producing = id;
        sequence = 0;
        elapsed = 0;
        const bool silent = reactOnly;
        reactOnly = false;
        return {source,target,silent};
    }
    void stopOutput(Ticket id) override {
        ++stops;
        if (producing == id) producing = 0;
    }
    void disconnected() override {
        source = nextBot = Presence::Actuarius;
        target = nextRoute = Destination::Here;
        phone = pc = tvPreview = producing = 0;
        reactOnly = false;
    }
    void step(Vox& device, uint32_t now) {
        if (producing && !device.project(producing,source,target,elapsed/2)) {
            device.interrupt();
            return;
        }
        if (producing && !elapsed && target==Destination::Here) choose(device, topic);
        if (producing && ++elapsed > 50) {
            if (elapsed > 200) {
                device.finished(producing);
                producing = 0;
                device.tick(now);
                return;
            }
            if (!device.silentReaction()) {
                Block tone{};
                const int amplitude = 3000 + (elapsed % 20) * 700;
                for (unsigned i = 0; i < tone.size(); ++i)
                    tone[i] = (i % 48 < 24) ? amplitude : -amplitude;
                device.frame(producing, elapsed - 51, tone, now);
            }
        }
        device.tick(now);
    }
};
}
