#pragma once
#include <whisper.h>
#include <ggml-backend.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace synthetic {
// Optional test-only cancellation of a synchronous CPU decode. Never
// interpret an aborted result as an empty successful utterance.
struct DecodeWindow {
    using Clock=std::chrono::steady_clock;
    Clock::time_point deadline;
    unsigned checks=0;
    const std::atomic<bool>* cancelled=nullptr;
    bool expired() const { return (cancelled && cancelled->load()) || Clock::now()>=deadline; }
    static bool abort(void* data) {
        auto& self=*static_cast<DecodeWindow*>(data);
        ++self.checks;
        return self.expired();
    }
};
// Host-only. One context, sequential CPU decodes. Desktop sessions use
// baseline=true to avoid the synthetic German regression prompt.
// Do not cache prompts, append prior turns or print recognizer output.
class Recognizer {
    std::unique_ptr<whisper_context,decltype(&whisper_free)> ctx{nullptr,whisper_free};
    std::vector<whisper_token> germanTopics;
    // Soft preference for common German assistant vocabulary. Never force
    // a token, change recognized text or bypass the no-speech threshold.
    static void preferTopics(whisper_context*,whisper_state*,const whisper_token_data*,
                             int count,float* logits,void* data) {
        if(!count) return; // do not bias a leading name or form of address
        auto& self=*static_cast<Recognizer*>(data);
        for(auto id:self.germanTopics) logits[id]+=0.4f;
    }
public:
    explicit Recognizer(const char* path) {
        whisper_log_set([](ggml_log_level,const char*,void*){},nullptr);
        if(!ggml_backend_dev_by_type(GGML_BACKEND_DEVICE_TYPE_CPU))
            ggml_backend_load_all_from_path(VOX_GGML_LIBDIR);
        if(!ggml_backend_dev_by_type(GGML_BACKEND_DEVICE_TYPE_CPU))
            throw std::runtime_error("Missing ggml CPU backend");
        auto params=whisper_context_default_params();
        params.use_gpu=false;
        ctx.reset(whisper_init_from_file_with_params(path,params));
        if(!ctx || !whisper_is_multilingual(ctx.get()))
            throw std::runtime_error("Need a local multilingual whisper.cpp model");
        for(auto term:{" Wetter"," Temperatur"," Nachrichten"," Termine"," Kalender",
                       " Musik"," Timer"," Uhrzeit"," Verkehr"," Einkauf"," Zug",
                       " Licht"," Woche"," Abend"," Morgen"," Bus"," Bahnhof"," Regen"}) {
            whisper_token ids[16];
            if(whisper_tokenize(ctx.get(),term,ids,16)<=0) continue;
            auto id=ids[0];
            if(id<0 || id>=whisper_token_eot(ctx.get())) continue;
            std::string_view prefix=whisper_token_to_str(ctx.get(),id);
            if(prefix.size()>=4 && prefix.front()==' ' &&
               std::find(germanTopics.begin(),germanTopics.end(),id)==germanTopics.end())
                germanTopics.push_back(id);
        }
    }
    template<class Window=DecodeWindow>
    std::string decode(const std::vector<float>& audio,const char* lang,bool baseline=false,
                       Window* window=nullptr) {
        if(window && window->expired()) return {};
        if(audio.empty() || audio.size()>30*16000) return {};
        auto p=whisper_full_default_params(WHISPER_SAMPLING_GREEDY);
        p.n_threads=4;
        p.no_context=true;
        p.language=lang;
        p.translate=false;
        p.print_progress=p.print_realtime=p.print_special=p.print_timestamps=false;
        p.no_timestamps=true;
        p.temperature_inc=0;
        p.greedy.best_of=1;
        p.max_tokens=64;
        // Avoid pushing very short fragments toward complete questions.
        // The capture gate includes 800 ms of endpoint silence.
        if(!baseline && std::string_view(lang)=="de" && audio.size()>=2*16000) {
            p.initial_prompt="Wie geht es dir? Wie wird der Verkehr? Wann kommt der Zug? Was macht das Wetter?";
            p.logits_filter_callback=preferTopics;
            p.logits_filter_callback_user_data=this;
        }
        if(window) {
            p.abort_callback=Window::abort;
            p.abort_callback_user_data=window;
        }
        int status=whisper_full(ctx.get(),p,audio.data(),int(audio.size()));
        if(window && window->expired()) return {};
        if(status!=0)
            throw std::runtime_error("CPU transcription failed");
        std::string text;
        for(int i=0;i<whisper_full_n_segments(ctx.get());++i) {
            if(whisper_full_get_segment_no_speech_prob(ctx.get(),i)>=p.no_speech_thold) return {};
            text+=whisper_full_get_segment_text(ctx.get(),i);
        }
        return text;
    }
};
}
