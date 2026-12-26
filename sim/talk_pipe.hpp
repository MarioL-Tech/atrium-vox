#pragma once
#include "local_voice.hpp"
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <poll.h>
#include <set>
#include <sys/random.h>
#include <sys/stat.h>
#include <unistd.h>

namespace vox::talk {
// One locally launched Relay session. stdin receives terminal events only;
// stdout carries final text candidates only. No shell, retries or reconnect.
class Channel {
    bool open=false;
    std::string id,buffer;
public:
    enum Result { Wait, Reply, Ignore, Failed, Lost };
    bool connect() {
        for(int fd:{0,1}) {
            struct stat s{};
            int flags=fcntl(fd,F_GETFL);
            if(flags<0 || fstat(fd,&s) || !S_ISFIFO(s.st_mode) ||
               fcntl(fd,F_SETFL,flags|O_NONBLOCK)<0) return false;
        }
        open=std::signal(SIGPIPE,SIG_IGN)!=SIG_ERR;
        return open;
    }
    void retire() {
        if(open) { close(1); close(0); }
        open=false;
        id.clear();
        buffer.clear();
    }
    ~Channel() { retire(); }
    bool submit(const std::string& text,Clock::time_point writeBy) {
        if(!open || !id.empty() || !plain(text,2048) || !sim::RelayTurn::validSubmission(text)) return false;
        unsigned char bytes[16];
        if(getrandom(bytes,sizeof bytes,GRND_NONBLOCK)!=sizeof bytes) return false;
        for(auto c:bytes) {
            constexpr char hex[]="0123456789abcdef";
            id+=hex[c>>4];
            id+=hex[c&15];
        }
        auto line=Json{{"v","atrium.draft1"},{"type","turn.submit"},
                       {"request_id",id},{"message",text}}.dump()+'\n';
        // ID generation and serialization also consume the remaining time.
        // Never retry a partial write or ambiguous submission.
        return line.size()<=4096 && Clock::now()<writeBy &&
               write(1,line.data(),line.size())==ssize_t(line.size());
    }
    Result receive(std::string& reply) try {
        if(!open) return Lost;
        char data[8192];
        auto n=read(0,data,sizeof data);
        if(n<0 && errno==EAGAIN) return Wait;
        if(n<=0 || id.empty()) return Lost;
        buffer.append(data,size_t(n));
        if(buffer.size()>65537 || buffer.find('\0')!=buffer.npos || buffer.find('\r')!=buffer.npos)
            return Lost;
        auto lf=buffer.find('\n');
        if(lf==buffer.npos) return Wait;
        if(lf+1!=buffer.size() || buffer.front()!='{' || buffer[lf-1]!='}') return Lost;
        using Event=Json::parse_event_t;
        std::set<std::string> keys;
        auto event=Json::parse(buffer,[&](int depth,Event type,Json& key) {
            if(depth>1 || (type==Event::key && !keys.insert(key.get<std::string>()).second))
                throw std::invalid_argument("projection");
            return true;
        });
        if(event.at("v")!="atrium.draft1" || event.at("request_id")!=id ||
           event.at("type")!="turn.snapshot") return Lost;
        buffer.clear();
        id.clear();
        const auto& state=event.at("state");
        if(event.size()==4 && state=="cancelled") return Ignore;
        if(event.size()==4 && state=="failed") return Failed;
        if(event.size()!=5 || state!="succeeded") return Lost;
        auto value=event.at("reply").get<std::string>();
        if(value.empty() || value.size()>8192 || value.find('\0')!=value.npos) return Lost;
        reply=std::move(value);
        return Reply;
    } catch(...) { return Lost; }
};
}
