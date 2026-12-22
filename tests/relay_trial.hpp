#pragma once
// One synthetic display test, never a network client. Separate inherited
// pipes, one generated V1 capture out and two projected T1 records back.
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <set>
#include <sys/stat.h>
#include <unistd.h>

namespace trial {
using namespace vox::sim;
inline std::string capture;
inline bool invalid=false;
inline void record(const Json& frame) {
    if(invalid) return;
    capture+=frame.dump()+'\n';
    if(capture.size()>256*1024) invalid=true;
}
inline bool setup() {
    for(int fd:{0,1}) {
        struct stat info{};
        int flags=fcntl(fd,F_GETFL);
        if(flags<0 || fstat(fd,&info) || !S_ISFIFO(info.st_mode) ||
           fcntl(fd,F_SETFL,flags|O_NONBLOCK)<0) return false;
    }
    return std::signal(SIGPIPE,SIG_IGN)!=SIG_ERR;
}
struct Exchange {
    std::string incoming;
    uint32_t started=0;
    size_t sent=0;
    bool sending=false,retired=false,draft=false;

    bool accept(VirtualVox& app,const std::string& line) {
        if(line.empty() || line.size()>2048 || line.find('\0')!=line.npos) return false;
        using Event=Json::parse_event_t;
        std::set<std::string> keys;
        auto event=Json::parse(line,[&](int depth,Event kind,Json& key) {
            if(depth>1 || (kind==Event::key && !keys.insert(key.get<std::string>()).second))
                throw std::invalid_argument("invalid projection");
            return true;
        });
        if(!draft) {
            if(event.at("type")!="turn.delta" || event.at("sequence")!=1) return false;
        } else {
            if(event.at("type")!="turn.snapshot" || event.at("state")!="succeeded" ||
               event.at("reply").get_ref<const std::string&>().find(app.text()->provisional())!=0)
                return false;
        }
        return app.receiveText(event);
    }
    bool advance(VirtualVox& app,uint32_t now) {
        if(invalid) return false;
        if(!sending && app.text()) {
            if(capture.empty() || !app.active()) return false;
            sending=true;
            started=now;
        }
        if(sending && now-started>=8000) return false;
        if(!sending || sent<capture.size()) {
            // Reject unsolicited data, including a reply queued before Start.
            char ch;
            if(read(0,&ch,1)!=-1 || errno!=EAGAIN) return false;
            if(!sending) return true;
            auto n=write(1,capture.data()+sent,capture.size()-sent);
            if(n<0) return errno==EAGAIN;
            sent+=size_t(n);
            if(sent==capture.size()) {
                close(1);
                capture.clear();
            }
            return true;
        }
        char data[4096];
        auto n=read(0,data,sizeof data);
        if(n<0) return errno==EAGAIN;
        incoming.append(data,size_t(n));
        if(incoming.size()>4098) return false;
        auto end=incoming.find('\n');
        if(end==incoming.npos) return n!=0;
        if(!draft) {
            if(!accept(app,incoming.substr(0,end))) return false;
            draft=true;
            incoming.erase(0,end+1);
            return true; // present the draft before even considering settlement
        }
        if(n) return true;
        if(end+1!=incoming.size() || !accept(app,incoming.substr(0,end))) return false;
        retired=true;
        return true;
    }
    void step(VirtualVox& app,uint32_t now) {
        if(retired) return;
        if(!sending && app.used() && !app.active() && !app.text()) {
            retired=true; // early Stop: no bytes, no submission
        } else {
            try { if(advance(app,now)) return; }
            catch(const std::exception&) {}
            app.failTrial();
            retired=true;
        }
        if(!sending || sent<capture.size()) close(1);
        capture.clear();
        close(0);
    }
};
}
