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
};

struct Mock : Adapter {
    // Scripted stand-ins for a future model's choice, not speech recognition.
    enum Topic { General, Puzzle, GoodNews, DifficultDay, Discovery, Mystery, Joke, Late };
    Topic topic = General;
    bool reactOnly = false;
    void choose(Vox& device, Topic next) {
        topic = next;
        constexpr const char* hints[] = {"neutral","curious","joyful","caring","excited",
                                        "confused","laughing","sleepy"};
        const bool gentle = topic == DifficultDay || topic == Late;
        const bool lively = topic == Discovery || topic == Joke;
        device.suggest(producing,hints[topic],gentle ? 50 : 100,lively ? 3000 : 5000,
                       gentle ? Ring::Blue : lively ? Ring::Gold :
                       topic == Puzzle ? Ring::Violet : Ring::Teal,
                       lively ? Effect::Ripple : Effect::Breathe,reactOnly);
    }
    Ticket lastTurn = 0, producing = 0;
    // Simulate a trusted choice for this reply, never parse arbitrary text.
    bool display(Vox& device, DisplayIntent intent) {
        return device.displayIntent(producing, intent);
    }
    unsigned submissions = 0, stops = 0;
    uint32_t elapsed = 0;
    void submitSynthetic(Ticket id) override {
        ++submissions;
        lastTurn = producing = id;
        elapsed = 0;
    }
    void stopOutput(Ticket id) override {
        ++stops;
        if (producing == id) producing = 0;
    }
    void step(Vox& device, uint32_t now) {
        if (producing && !elapsed) {
            choose(device, topic);
            reactOnly = false;
        }
        if (producing && ++elapsed > 50) {
            if (elapsed > 200) {
                device.finished(producing);
                producing = 0;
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
