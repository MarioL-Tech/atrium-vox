#pragma once
#include "../audio/output.hpp"
#include "../audio/capture16.hpp"
#include "controls.hpp"
#include <string_view>

namespace vox {
enum class State { Idle, Listening, Processing, Speaking, Muted, Disconnected, Settling };
enum class DisplayIntent { ScreenOff, Bedtime, ScreenOn, Morning };
enum class Presence { Actuarius, Inbox, Planner };
enum class Destination { Here, Phone, PC, TVPreview };
struct Binding {
    Presence bot = Presence::Actuarius;
    Destination target = Destination::Here;
    bool silent = false;
};

struct Adapter {
    virtual Binding submitSynthetic(Ticket) = 0;
    virtual void stopOutput(Ticket) = 0; // never cancel a chat
    virtual void disconnected() = 0;
};

// Single event loop. Tickets are never reused in this process, even on reconnect.
// One output per synthetic turn. They are NOT protocol request IDs.
class Vox {
    Adapter& adapter;
    Output audio;
    Capture16* const input;
    bool connected = false, muted = true, held = false, capturing = false;
    bool playing = false, stagedInput = false, draining = false;
    bool dark = false, displayDecided = false;
    Ticket serial = 0, active = 0;
    Animation expression;
    Mood previous = Mood::Neutral;
    uint32_t transition = 0, processing = 0;
    uint32_t lastTick = 0, fading = 0, perk = 0;
    bool visualOnly = false, bedtimeMode = false;
    Destination destination = Destination::Here;
    Presence speaker = Presence::Actuarius;
    Permissions permissions;
    uint32_t sequence = 0;
    Access access() const {
        switch (speaker) {
        case Presence::Actuarius: return permissions.actuarius;
        case Presence::Inbox: return permissions.inbox;
        case Presence::Planner: return permissions.planner;
        }
        return Access::Off;
    }
    int progress = -1;

    void retire(bool completed = false) {
        stagedInput=false;
        const auto old = active;
        active = 0;
        sequence = 0;
        expression = {};
        transition = processing = 0;
        visualOnly = false;
        progress = -1;
        destination = Destination::Here;
        speaker = Presence::Actuarius;
        if(input && (playing || !audio.driverDrained())) input->speakerUsed();
        if(!completed || !draining) audio.stop(completed && playing);
        playing = draining = false;
        if (old && !completed) adapter.stopOutput(old);
    }
public:
    Companion local;
    // The two-argument form keeps the keyboard-only synthetic turn fixture.
    Vox(Adapter& a, Sink& s, Capture16* mic=nullptr) : adapter(a), audio(s), input(mic) {}
    // Owner path only. Never let a model set these values.
    bool configure(Permissions next) {
        for (auto v : {next.actuarius,next.inbox,next.planner})
            if (v<Access::Off || v>Access::Full) return false;
        if (active || capturing || stagedInput) interrupt();
        permissions=next;
        return true;
    }
    // The adapter binds sender and ticket, not model-generated text.
    // Consume a matched sequence even for rejected payloads: never retry.
    bool control(Ticket turn, Presence sender, uint32_t seq, Action action) {
        if (!active || active!=turn || sender!=speaker || destination!=Destination::Here ||
            sequence==UINT32_MAX || seq!=sequence+1 || access()==Access::Off) return false;
        sequence=seq;
        if (action.key=="mood") return suggest(turn,action.value);
        if (access()==Access::Full) {
            if (action.key=="stop" && action.value=="playback") {
                interrupt();
                return true;
            }
            if (action.key=="screen") {
                if (action.value=="on") return displayIntent(turn,DisplayIntent::ScreenOn);
                if (action.value=="off") return displayIntent(turn,DisplayIntent::ScreenOff);
                if (action.value=="bedtime") return displayIntent(turn,DisplayIntent::Bedtime);
                if (action.value=="morning") return displayIntent(turn,DisplayIntent::Morning);
            }
        }
        return action.apply(local,access());
    }
    State state() const {
        if (!connected) return State::Disconnected;
        if (muted) return State::Muted;
        if (capturing) return input && !input->press() ? State::Settling : State::Listening;
        if (playing) return State::Speaking;
        return active || stagedInput ? State::Processing : State::Idle;
    }
    unsigned pending() const { return audio.pending(); }
    Mood mood() const { return expression.mood; }
    Mood visibleMood() const { return transition>120 ? previous : expression.mood; }
    uint32_t tween() const { return transition; }
    uint32_t thinkingMs() const { return processing; }
    const Animation& animation() const { return expression; }
    uint32_t fadeLeft() const { return fading; }
    uint32_t perkLeft() const { return perk; }
    bool silentReaction() const { return visualOnly; }
    Destination route() const { return destination; }
    Presence bot() const { return speaker; }
    int taskProgress() const { return progress; }
    // Fixture metadata only. A non-local route forbids audio for the entire turn.
    bool project(Ticket id, Presence bot, Destination target, int percent) {
        if (!id || id!=active || bot<Presence::Actuarius || bot>Presence::Planner ||
            target<Destination::Here || target>Destination::TVPreview ||
            percent<0 || percent>100 || percent<progress) return false;
        if (progress>=0 && (destination!=target || speaker!=bot)) return false;
        if (target!=Destination::Here) {
            if (playing || pending()) return false;
            visualOnly = true;
        }
        destination = target;
        speaker = bot;
        progress = percent;
        return true;
    }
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
    void bedtime() {
        fading = dark ? 0 : Companion::fadeMs;
        bedtimeMode = dark = displayDecided = true;
        local.notice = local.morning = 0;
        local.daily.ringing = 0;
    }
    // Only explicit local schedules can wake a dark panel automatically.
    void wallTime(int day, unsigned seconds) {
        if (seconds>=86400) return;
        auto& daily = local.daily;
        daily.seconds = seconds;
        int minute = seconds/60;
        local.night = minute>=22*60 || minute<7*60;
        bool bed = daily.bed.due(day,minute);
        bool wake = daily.wake.due(day,minute);
        bool alarm = daily.alarm.due(day,minute);
        if (bed && !capturing) bedtime();
        if (wake && !capturing) goodMorning();
        if (alarm) {
            wakeScreen();
            daily.ringing = 60000;
        }
    }
    bool displayIntent(Ticket id, DisplayIntent intent) {
        if (!id || id != active || displayDecided || destination!=Destination::Here ||
            access()!=Access::Full) return false;
        switch (intent) {
        case DisplayIntent::Bedtime:
            bedtime();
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
        if (!id || id != active || destination!=Destination::Here || access()==Access::Off ||
            intensity < 1 || intensity > 100 ||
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
        else if (hint == "side-eye") choice = Mood::SideEye;
        else if (hint == "hearts") choice = Mood::Hearts;
        else if (hint == "dizzy") choice = Mood::Dizzy;
        else if (hint == "shy") choice = Mood::Shy;
        else if (hint == "thinking") choice = Mood::Thinking;
        else return false;
        if (silent && (playing || audio.pending())) return false;
        if (expression.mood!=choice) {
            previous = visibleMood();
            transition = std::min<uint32_t>(240,duration);
        }
        expression = {choice,ring,effect,intensity,duration};
        if (silent) visualOnly = true; // never reopen audio on a later hint
        return true;
    }
    void link(bool up) {
        connected = up;
        if (!up) {
            interrupt();
            adapter.disconnected();
        }
    }
    // Sample the maintained physical switch at boot and on every change.
    void mute(bool on) {
        muted = on;
        if (on) interrupt();
    }
    void interrupt() {
        local.daily.idle.reset();
        local.morning = fading = 0;
        if(input) input->cancel();
        capturing = false;
        retire();
    }
    void talk(bool down) {
        if (held == down) return;
        held = down;
        if (down) {
            if (connected && !muted) {
                interrupt();
                local.startup = 0;
                perk = 300;
                capturing = !input || input->prepare();
            }
        } else if (capturing) {
            auto candidate=endCandidate();
            if(candidate) dispatch(candidate);
        }
    }
    // End local input without submitting to chat. A candidate is not
    // an active turn and cannot receive controls or playback.
    Ticket endCandidate() {
        held=false;
        if(!capturing) return 0;
        if(input && !audio.driverDrained()) { interrupt(); return 0; }
        capturing=false;
        if(serial==UINT64_MAX) {
            if(input) input->cancel();
            return 0;
        }
        if(input && !input->release()) return 0;
        stagedInput=true;
        return ++serial;
    }
    bool dispatch(Ticket candidate,bool allowVoice=true) {
        if(!stagedInput || candidate!=serial) return false;
        stagedInput=false;
        active=candidate;
        displayDecided=false;
        auto binding=adapter.submitSynthetic(active);
        visualOnly=!allowVoice || binding.silent;
        if(project(active,binding.bot,binding.target,0)) return true;
        retire();
        return false;
    }
    // Called by the local display driver after scanout and backlight wake,
    // never by a remote event. False also covers losing the indicator.
    bool indicator(uint64_t press,bool visible) {
        if(!input || !capturing || !press || press!=input->press()) return false;
        if(visible && audio.driverDrained() && input->visible(press)) return true;
        interrupt();
        return false;
    }
    bool micFrame(uint64_t press,uint32_t seq,const Stereo16Bus& block) {
        if(!input || !capturing || !press || press!=input->press()) return false;
        if(!audio.driverDrained()) { interrupt(); return false; }
        bool ok=input->push(press,seq,block);
        if(!input->press()) interrupt();
        return ok;
    }
    bool frame(Ticket id, uint32_t seq, const Block& block, uint32_t now) {
        if (!id || id != active || visualOnly || draining) return false;
        if (!audio.push(seq, block, now)) {
            retire();
            return false;
        }
        return true;
    }
    void tick(uint32_t now) {
        if(input) {
            bool drained=audio.driverDrained();
            input->observeOutput(now,drained);
            if(capturing) {
                if(!input->permitted() || (!drained && input->press())) interrupt();
                else if(!input->press() && !input->settling && !input->prepare()) interrupt();
            }
        }
        const uint32_t dt = now - lastTick;
        lastTick = now;
        local.advance(dt);
        transition -= std::min(dt,transition);
        if (state()==State::Processing) processing += dt;
        perk -= std::min(perk,dt);
        if (state()==State::Idle && screenOn()) local.daily.idle.advance(dt,local.daily.profile);
        else local.daily.idle.reset();
        fading -= std::min(fading,dt);
        if (expression.remaining <= dt) expression = {};
        else expression.remaining -= dt;
        if (!audio.pending()) return;
        if (!audio.play(now,quietOutput(),local.volume)) retire();
        else playing = true;
    }
    // Queue empty is not driver completion. Submit the converter tail once
    // and keep the turn interruptible until the sink confirms drain.
    bool drain(Ticket id) {
        if(!id || id!=active || pending()) return false;
        if(playing && !draining) {
            audio.stop(true);
            draining=true;
        }
        return audio.driverDrained();
    }
    // The fixture signals completion after draining the last block.
    void finished(Ticket id) {
        if (id && id == active) retire(true);
    }
};
}
