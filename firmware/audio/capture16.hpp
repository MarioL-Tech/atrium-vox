#pragma once
#include "dual16.hpp"

namespace vox {
enum class MicSlot { Left, Right, Invalid };

// Synchronous, non-reentrant fixture boundary. The receiver checks the
// current grant. No pointer to a block may outlive frame(). No retries.
struct CapturePort {
    virtual bool allowed() const=0;
    virtual bool begin()=0;
    virtual bool frame(uint32_t sequence,const CaptureBlock& pcm)=0;
    virtual bool finish(uint32_t frameCount)=0;
    virtual void abort()=0;
};

// One event loop, one physical press at a time. The epoch distinguishes
// delayed display / DMA callbacks. It is not a network credential.
class Capture16 {
    CapturePort& port;
    const MicSlot slot;
    Dual16* const pair;
    uint64_t serial=0,epoch=0;
    uint32_t next=0;
    bool started=false;
    // Independent of the press: releasing, muting or reconnecting must
    // not shorten a previous speaker's settling interval.
    bool settling=false,timing=false;
    uint32_t quietSince=0;

public:
    static constexpr uint32_t settleMs=120; // synthetic starting point only
    Capture16(CapturePort& target,MicSlot channel):port(target),slot(channel),pair(nullptr) {}
    // One exclusive processor for the lifetime of this gate. No global
    // stereo buffer or implicit pairing for existing single-slot callers.
    Capture16(CapturePort& target,Dual16& processor)
        :port(target),slot(processor.claimed ? MicSlot::Invalid : MicSlot::Left),
         pair(processor.claimed ? nullptr : &processor) { if(pair) pair->claimed=true; }
    Capture16(const Capture16&)=delete;
    ~Capture16() { if(pair) { pair->reset(); pair->claimed=false; } }
    uint64_t press() const { return epoch; }
    bool ready() const { return started && port.allowed(); }
private:
    friend class Vox;
    bool permitted() const { return port.allowed(); }
    void speakerUsed() {
        settling=true;
        timing=false;
    }
    void observeOutput(uint32_t now,bool drained) {
        if(!drained) speakerUsed();
        else if(settling) {
            if(!timing) { timing=true; quietSince=now; }
            if(now-quietSince>=settleMs) settling=false;
        }
    }
    void cancel() {
        const bool notify=started;
        epoch=0;
        next=0;
        started=false;
        if(pair) pair->reset();
        if(notify) port.abort();
    }
    bool prepare() {
        cancel();
        if(!port.allowed() || serial==UINT64_MAX || (pair && !pair->valid()) ||
           (slot!=MicSlot::Left && slot!=MicSlot::Right)) return false;
        // Only issue a display token once the output is quiet. A WAIT
        // frame's confirmation can never authorize a later listening frame.
        if(!settling) epoch=++serial;
        return true;
    }
    bool visible(uint64_t pressId) {
        if(!epoch || pressId!=epoch) return false;
        if(!port.allowed() || (!started && !port.begin())) {
            cancel();
            return false;
        }
        started=true;
        return true;
    }
    bool push(uint64_t pressId,uint32_t seq,const Stereo16Bus& input) {
        if(!epoch || pressId!=epoch || !started || seq<next) return false;
        if(!port.allowed() || seq!=next || next==UINT32_MAX) {
            cancel();
            return false;
        }
        CaptureBlock pcm;
        if(pair) {
            if(!pair->process(input,pcm)) { cancel(); return false; }
        } else for(unsigned i=0;i<input.size();++i) {
            auto value=uint16_t(slot16(input[i][unsigned(slot)]));
            pcm[2*i]=uint8_t(value);
            pcm[2*i+1]=uint8_t(value>>8);
        }
        bool accepted=port.allowed() && port.frame(next,pcm);
        volatile uint8_t* clear=pcm.data();
        for(unsigned i=0;i<pcm.size();++i) clear[i]=0;
        if(!accepted) { cancel(); return false; }
        ++next;
        return true;
    }
    bool release() {
        if(!ready() || !next || !port.finish(next)) {
            cancel();
            return false;
        }
        started=false;
        cancel();
        return true;
    }
};
}
