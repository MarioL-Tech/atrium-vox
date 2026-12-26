#pragma once
#include <atomic>
#include <charconv>
#include <chrono>
#include <string_view>
#include <time.h>

namespace vox::talk {
// One process, one desktop session. BOOTTIME includes Linux suspend.
// A failed sample poisons this session, including callbacks and workers.
struct Clock {
    using duration=std::chrono::nanoseconds;
    using time_point=std::chrono::time_point<Clock,duration>;
    using rep=duration::rep;
    using period=duration::period;
    static constexpr bool is_steady=true;
    static time_point now() noexcept {
        static std::atomic<bool> failed{false};
        if(failed.load()) return time_point::max();
#if defined(__linux__) && defined(CLOCK_BOOTTIME)
        timespec t{};
        // Leave headroom for every deadline, including the 300 s cap.
        if(clock_gettime(CLOCK_BOOTTIME,&t)==0 && t.tv_sec>=0 &&
           t.tv_sec<duration::max().count()/1000000000-301 &&
           t.tv_nsec>=0 && t.tv_nsec<1000000000 && !failed.load())
            return time_point(std::chrono::seconds(t.tv_sec)+duration(t.tv_nsec));
#endif
        failed=true;
        return time_point::max();
    }
};
using Time=Clock::time_point;

inline bool freshFrame(Time presented,Time now) {
    return now!=Time::max() && presented>Time{} && presented<=now &&
           now-presented<std::chrono::milliseconds(120);
}

// Private launcher argument, not Relay wire data. A nonnumeric prefix
// also rejects this epoch in old binaries using std::stoll.
inline bool readiness(std::string_view stamp,Time& ready) {
    constexpr std::string_view tag="boot1:";
    if(stamp.substr(0,tag.size())!=tag) return false;
    stamp.remove_prefix(tag.size());
    if(stamp.empty() || stamp.front()<'1' || stamp.front()>'9') return false;
    Clock::rep n{};
    const auto end=stamp.data()+stamp.size();
    auto parsed=std::from_chars(stamp.data(),end,n);
    if(parsed.ec!=std::errc{} || parsed.ptr!=end) return false;
    const auto now=Clock::now();
    ready=Time(Clock::duration(n));
    return now!=Time::max() && ready<=now && now-ready<std::chrono::seconds(30);
}
}
