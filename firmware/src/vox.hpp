#pragma once
#include "../audio/output.hpp"
#include "companion.hpp"
#include <string_view>

namespace vox {
enum class State { Idle, Listening, Processing, Speaking, Muted, Disconnected };
enum class DisplayIntent { ScreenOff, Bedtime, ScreenOn, Morning };

struct Adapter {
    virtual void submitSynthetic(Ticket) = 0;
    virtual void stopOutput(Ticket) = 0; // never cancel a chat
};

// Single event loop. Tickets are never reused in this process, even on reconnect.
// One output per synthetic turn. They are NOT protocol request IDs.
class Vox {
    Adapter& adapter;
    Output audio;
    bool connected = false, muted = true, held = false, capturing = false;
    bool playing = false;
    bool dark = false, displayDecided = false;
    Ticket serial = 0, active = 0;
    Animation expression;
    uint32_t lastTick = 0, fading = 0;
    bool visualOnly = false, bedtimeMode = false;

    void retire(bool notify = true) {
        const auto old = active;
        active = 0;
        expression = {};
        visualOnly = false;
        playing = false;
        audio.stop();
        if (old && notify) adapter.stopOutput(old);
    }
public:
    Companion local;
    Vox(Adapter& a, Sink& s) : adapter(a), audio(s) {}
    State state() const {
        if (!connected) return State::Disconnected;
        if (muted) return State::Muted;
        if (capturing) return State::Listening;
        if (playing) return State::Speaking;
        return active ? State::Processing : State::Idle;
    }
    unsigned pending() const { return audio.pending(); }
    Mood mood() const { return expression.mood; }
    const Animation& animation() const { return expression; }
    uint32_t fadeLeft() const { return fading; }
    bool silentReaction() const { return visualOnly; }
    bool quietOutput() const { return local.whisper || local.night || bedtimeMode; }
    // Display policy is independent of audio, mute and link state.
    bool screenOn() const { return !dark || capturing || fading; }
    void wakeScreen() {
        fading = 0;
        dark = false;
        displayDecided = true; // a delayed hint must not undo local wake
    }
    void goodMorning() {
        wakeScreen();
        bedtimeMode = false;
        local.notice = local.reminder = 0;
        local.showBriefing = local.briefing;
        if (connected && !muted && !capturing)
            local.morning = local.showBriefing ? 7000 : 2400;
    }
    bool displayIntent(Ticket id, DisplayIntent intent) {
        if (!id || id != active || displayDecided) return false;
        switch (intent) {
        case DisplayIntent::Bedtime:
            fading = dark ? 0 : Companion::fadeMs;
            bedtimeMode = true;
            dark = true;
            local.notice = local.morning = 0;
            break;
        case DisplayIntent::ScreenOff:
            local.morning = fading = 0;
            dark = true;
            break;
        case DisplayIntent::ScreenOn: dark = false; break;
        case DisplayIntent::Morning: goodMorning(); break;
        default: return false;
        }
        displayDecided = true;
        return true;
    }
    // Local presentation hint, not a Relay message. No free-form drawing,
    // system-state changes or control actions from generated content.
    bool suggest(Ticket id, std::string_view hint, unsigned intensity = 100,
                 uint32_t duration = 5000, Ring ring = Ring::Teal,
                 Effect effect = Effect::Still, bool silent = false) {
        if (!id || id != active || intensity < 1 || intensity > 100 ||
            duration < 200 || duration > 10000 || ring < Ring::Teal ||
            ring > Ring::Blue || effect < Effect::Still || effect > Effect::Ripple)
            return false;
        Mood choice;
        if (hint == "neutral") choice = Mood::Neutral;
        else if (hint == "curious") choice = Mood::Curious;
        else if (hint == "joyful") choice = Mood::Joyful;
        else if (hint == "caring") choice = Mood::Caring;
        else if (hint == "excited") choice = Mood::Excited;
        else if (hint == "confused") choice = Mood::Confused;
        else if (hint == "laughing") choice = Mood::Laughing;
        else if (hint == "sleepy") choice = Mood::Sleepy;
        else return false;
        if (silent && (playing || audio.pending())) return false;
        expression = {choice,ring,effect,intensity,duration};
        if (silent) visualOnly = true; // never reopen audio on a later hint
        return true;
    }
    void link(bool up) {
        connected = up;
        if (!up) interrupt();
    }
    // Sample the maintained physical switch at boot and on every change.
    void mute(bool on) {
        muted = on;
        if (on) interrupt();
    }
    void interrupt() {
        local.morning = fading = 0;
        capturing = false;
        retire();
    }
    void talk(bool down) {
        if (held == down) return;
        held = down;
        if (down) {
            if (connected && !muted) {
                interrupt();
                capturing = true;
            }
        } else if (capturing) {
            capturing = false;
            if (serial == UINT64_MAX) return;
            active = ++serial;
            displayDecided = false;
            adapter.submitSynthetic(active);
        }
    }
    bool frame(Ticket id, uint32_t seq, const Block& block, uint32_t now) {
        if (!id || id != active || visualOnly) return false;
        if (!audio.push(seq, block, now)) {
            retire();
            return false;
        }
        return true;
    }
    void tick(uint32_t now) {
        const uint32_t dt = now - lastTick;
        lastTick = now;
        local.advance(dt);
        fading -= std::min(fading,dt);
        if (expression.remaining <= dt) expression = {};
        else expression.remaining -= dt;
        if (!audio.pending()) return;
        if (!audio.play(now,quietOutput())) retire();
        else playing = true;
    }
    // The fixture signals completion after draining the last block.
    void finished(Ticket id) {
        if (id && id == active) retire(false);
    }
};
}
