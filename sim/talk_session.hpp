#pragma once
#include "talk_audio.hpp"
#include "talk_pipe.hpp"
#include <cctype>

namespace vox::talk {
using Time=Clock::time_point;
enum class Stage { Setup, Listening, Decoding, Waiting, Synthesis, Speaking, Quiet, Closed };

// Explicitly public sessions only. Conservative local vetoes are not a
// classifier or proof that a conversation contains no private information.
inline bool publicPhrase(std::string value) {
    for(char& c:value) {
        if(c>='A' && c<='Z') c+='a'-'A';
        if(c=='\n' || c=='\r' || c=='\t') c=' ';
    }
    if(!plain(value,1200)) return false;
    for(auto marker:{"private","privat","password","passwort","code","token","secret","geheim",
                     "konto","account","bank","adresse","address","credit","card","karte",
                     "patient","diagnos","phone","telefon","email","mail","pin ","@","http",
                     "credential","confidential","vertraulich","key ","schlüssel","schluessel",
                     "://","[[","<",">","unsure","uncertain","nicht sicher","unklar"})
        if(value.find(marker)!=value.npos) return false;
    unsigned digits=0;
    for(auto c:value) if(c>='0' && c<='9' && ++digits>=4) return false;
    return true;
}

template<class Voice,class Link,class Handler,class Timer=Clock>
class SessionCore {
    Voice& voice;
    Link& relay;
    Handler handler;
    Sound sound;
    Endpoint endpoint;
    Speech blocks;
    size_t pos=0;
    Time cap,idle,sent{},quiet{},decodeBy{};
    unsigned attempts=0;
    bool loud=false,closing=false;
    void finishStop(bool wait) {
        if(closing && voice.discard(wait)) {
            handler.release();
            closing=false;
        }
    }
    bool current() {
        if(handler.current()) return true;
        stop("Voice ownership lost. Mic off. No retry.");
        return false;
    }
    bool timely(Time now) {
        if(now<decodeBy) return true;
        stop(de ? "Erkennung abgelaufen. Diesmal nichts gesendet. Für eine neue Sitzung neu starten." :
                  "Recognition timed out. Nothing sent this time. Relaunch for a new session.");
        return false;
    }
    void listen() {
        if(!current()) return;
        if(!endpoint.arm()) { stop("Capture gate unavailable."); return; }
        if(!withheld) notice="Speak now. Pause to send. Stop ends the session.";
        stage=Stage::Listening;
    }
    void pause(Time now) {
        stage=Stage::Quiet;
        quiet=now+500ms; // no capture while the output driver settles
        blocks.clear();
    }
public:
    bool de=true,consent=false,publicOutput=false,ignored=false;
    bool withheld=false; // Local recognition miss, not a Relay decision.
    Stage stage=Stage::Setup;
    std::string heard,reply;
    const char* notice="Mic off. Review the session before you start.";
    const char* safetyDetail=nullptr;
    SessionCore(Voice& v,Link& c,Time ready)
        :voice(v),relay(c),cap(ready+300s),idle(ready+30s) {}
    ~SessionCore() { stop("Closed"); finishStop(true); }
    bool running() const { return stage!=Stage::Setup && stage!=Stage::Closed; }
    const std::string& output() const { return sound.output(); }
    void choose() {
        if(stage==Stage::Setup) {
            publicOutput=false;
            if(!sound.choose()) {
                notice="No playback device. Check system sound or continue with text.";
                return;
            }
            notice=output().empty() ? "Text only. No output selected." :
                "Check the selected device. Speech needs a separate public-session opt-in.";
        }
    }
    void stop(const char* why) {
        if(stage==Stage::Closed) return;
        stage=Stage::Closed;
        voice.cancel();
        relay.retire();
        sound.stop();
        endpoint.reset();
        blocks.clear();
        consent=publicOutput=loud=false;
        withheld=false;
        notice=why;
        closing=true;
        finishStop(false);
    }
    // At a safety cutoff, report only what is already known. A complete
    // write clears reply; a validated answer fills it before Waiting ends.
    void stopSafety(const char* why) {
        if(stage==Stage::Closed) return;
        if(heard.empty())
            safetyDetail=de ? "Kein Text an Relay gesendet." : "No text sent to Relay.";
        else if(stage==Stage::Waiting && reply.empty())
            safetyDetail=de ? "Text an Relay abgeschickt. Ausgang unklar. Nicht zurückholbar." :
                              "Text sent to Relay. Outcome unknown. It cannot be recalled.";
        else if(stage==Stage::Decoding || withheld)
            safetyDetail=de ? "Diesmal nichts gesendet. Frühere Texte sind nicht zurückholbar." :
                              "Nothing sent this time. Earlier text cannot be recalled.";
        else
            safetyDetail=de ? "Bereits gesendete Texte lassen sich nicht zurückholen." :
                              "Previously sent text cannot be recalled.";
        stop(why);
    }
    // Use the state before teardown. Waiting proves a complete local
    // write, not that anyone read it. Never poll for a result on Stop.
    void stopLocal() {
        if(stage==Stage::Waiting)
            stop(de ? "Lokal gestoppt. Text an Relay abgeschickt. Nicht zurückholbar. Ausgang unklar." :
                      "Stopped locally. Text sent to Relay. Stop cannot recall it. Outcome unknown.");
        else if(heard.empty())
            stop(de ? "Lokal gestoppt. Kein Text an Relay gesendet." :
                      "Stopped locally. No text sent to Relay.");
        else if(stage==Stage::Decoding || withheld)
            stop(de ? "Lokal gestoppt. Diesmal nichts gesendet. Frühere Texte sind nicht zurückholbar." :
                      "Stopped locally. Nothing sent this time. Earlier text cannot be recalled.");
        else
            stop(de ? "Lokal gestoppt. Bereits gesendete Texte lassen sich nicht zurückholen." :
                      "Stopped locally. Previously sent text cannot be recalled.");
    }
    void deviceLost(const SDL_AudioDeviceEvent& e) {
        if(sound.removed(e)) stop("Device lost. No fallback or replay.");
    }
    Time limit() const {
        // Waiting for a result cannot grant listening time. A successful
        // response renews only from send, never from receipt or playback.
        return std::min(cap,stage==Stage::Waiting ? sent+30s : idle);
    }
    int seconds(Time now) const {
        return std::max<int>(0,std::chrono::ceil<std::chrono::seconds>(limit()-now).count());
    }
    bool begin(Time now) {
        if(!consent || stage!=Stage::Setup || now>=limit()) return false;
        if(!handler.acquire()) {
            stop("Voice busy or unavailable. Mic off. Relaunch for a new session.");
            return false;
        }
        loud=publicOutput && !output().empty();
        if(loud && !sound.bindOutput()) { stop("Output unavailable. Check system sound or relaunch in text mode."); return false; }
        listen();
        return stage==Stage::Listening;
    }
    // Called after rendering, never in the same frame that arms a follow-up.
    void advance(Time presented,Stage shown) {
        if(stage==Stage::Closed) { finishStop(false); return; }
        if(running() && !current()) return;
        auto now=Timer::now();
        if(now>=limit()) {
            stopSafety(de ? "Sitzung abgelaufen. Mikrofon aus. Für eine neue Sitzung neu starten." :
                            "Session expired. Mic off. Relaunch for a new session.");
            return;
        }
        if(loud && !sound.bound()) { stop("Output unavailable. Mic off."); return; }
        auto result=relay.receive(reply);
        if(result==Channel::Lost) {
            if(stage==Stage::Waiting)
                stop(de ? "Relay-Verbindung verloren. Zustellung unklar. Kein neuer Versuch." :
                          "Relay connection lost. Delivery unknown. No retry.");
            else
                stop(de ? "Relay-Verbindung verloren. Kein neuer Versuch." :
                          "Relay connection lost. No retry.");
            return;
        }
        if(result!=Channel::Wait) {
            if(stage!=Stage::Waiting || result==Channel::Failed) { stop("Relay failed. No retry."); return; }
            if(result==Channel::Ignore) {
                ignored=true;
                notice="No reply. Listening resumes within the original time limit.";
                pause(now);
                return;
            }
            idle=sent+30s;
            if(now>=limit()) {
                stopSafety(de ? "Sitzung abgelaufen. Mikrofon aus. Antwort nur als Text." :
                                "Session expired. Mic off. Text reply only.");
                return;
            }
            if(loud && publicPhrase(heard) && publicPhrase(reply)) {
                std::string line=reply;
                for(auto& c:line) if(c=='\n' || c=='\r' || c=='\t') c=' ';
                if(!current()) return;
                voice.say(std::move(line),de);
                stage=Stage::Synthesis;
                notice="Preparing local speech. Mic off.";
            } else {
                if(loud) { stop("Text only. Speech withheld for privacy or length."); return; }
                notice="Reply received. Follow up when Listening returns.";
                pause(now);
            }
            return;
        }
        if(shown!=stage) return;
        switch(stage) {
        case Stage::Listening: {
            auto until=std::min(limit(),presented+120ms);
            if(!current()) return;
            if(now>=until || !sound.listen(de,until)) {
                stop(sound.openedMic() ? "Mic start stalled. Check system audio and display load." :
                     "Cannot open mic. Check default input and microphone permission.");
                return;
            }
            for(int i=0;i<6;++i) {
                CaptureBlock frame{};
                int status=sound.read(frame);
                if(status<0) { stop("Mic overrun. Nothing retried."); return; }
                if(!status) break;
                auto state=endpoint.push(frame);
                if(state==Endpoint::Reject) { stop("Input interrupted or too long."); return; }
                if(state==Endpoint::Ready) {
                    sound.closeMic();
                    if(!current()) return;
                    ignored=withheld=false; // Retire the last hint at the next decode.
                    stage=Stage::Decoding;
                    notice="Recognizing locally. Mic off.";
                    decodeBy=voice.decode(endpoint.take(),de);
                    break;
                }
            }
            break;
        }
        case Stage::Decoding: {
            if(!timely(now)) return;
            std::string final;
            try {
                if(!voice.decoded(final)) break;
            } catch(const std::runtime_error&) {
                // A worker can expire between the clock check and get().
                if(!timely(Timer::now())) return;
                throw;
            }
            if(!timely(Timer::now())) return;
            if(!plain(final,2048) || final.find_first_of("[]<>")!=final.npos) {
                withheld=true;
                if(final.empty())
                    notice=de ? "Vox · Nichts erkannt. Diesmal nichts gesendet. Bei „Listening“ die ganze Frage stellen." :
                                "Vox · No speech recognized. Nothing sent this time. Ask the full question when Listening.";
                else
                    notice=de ? "Vox · Sprache unklar. Diesmal nichts gesendet. Bei „Listening“ die ganze Frage stellen." :
                                "Vox · Unclear speech. Nothing sent this time. Ask the full question when Listening.";
                pause(now);
                break;
            }
            if(!current()) return;
            const auto writeBy=std::min({decodeBy,limit(),presented+120ms});
            sent=Timer::now();
            if(sent>=writeBy || ++attempts>30) {
                stop(de ? "Limit erreicht. Diesmal nichts gesendet. Kein neuer Versuch." :
                          "Limit reached. Nothing sent this time. No retry.");
                break;
            }
            if(!relay.submit(final,writeBy)) {
                stop(de ? "Senden nicht bestätigt. Zustellung unklar. Kein neuer Versuch." :
                          "Write not confirmed. Delivery unknown. No retry.");
                break;
            }
            heard=std::move(final);
            reply.clear();
            stage=Stage::Waiting;
            notice=de ? "Text an Relay abgeschickt. Stopp holt ihn nicht zurück. Mikrofon aus." :
                        "Text sent to Relay. Stop cannot recall it. Mic off.";
            break;
        }
        case Stage::Synthesis:
            if(voice.spoken(blocks)) {
                if(blocks.empty()) { stop("Local voice unavailable. Text only."); break; }
                pos=0;
                stage=Stage::Speaking;
                notice="Mic off. Stop interrupts playback and ends the session.";
            }
            break;
        case Stage::Speaking: {
            if(!current()) return;
            int state=sound.play(blocks,pos);
            if(state<0) { stop("Output interrupted. No fallback."); break; }
            if(state>0) { notice="Waiting for quiet before listening."; pause(now); }
            break;
        }
        case Stage::Quiet:
            if(now>=quiet) {
                if(attempts>=30) stop("Session complete.");
                else listen();
            }
            break;
        default: break;
        }
    }
};

// The ordinary desktop has no trusted shared provisioning yet.
struct Independent {
    bool acquire() const { return true; }
    bool current() const { return true; }
    void release() {}
};
using Session=SessionCore<LocalVoice,Channel,Independent>;
}
