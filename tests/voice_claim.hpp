#pragma once
// L1 Linux fixture only. The supervisor provisions both identities in
// one private tmpfs. No client creation, fallback, discovery or repair.
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <linux/magic.h>
#include <string_view>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/vfs.h>
#include <unistd.h>

namespace fixture {
class Claim {
    static constexpr auto root="/tmp/atrium-runtime";
    static constexpr auto name="atrium-voice.lock";
    struct Descriptor {
        int fd=-1;
        Descriptor()=default;
        Descriptor(const Descriptor&)=delete;
        Descriptor& operator=(const Descriptor&)=delete;
        void reset() {
            if(fd>=0) close(fd);
            fd=-1;
        }
        ~Descriptor() { reset(); }
    } dir,file;
    struct Identity {
        unsigned long long device=0,inode=0;
        bool matches(const struct stat& s,mode_t mode) const {
            return s.st_dev==device && s.st_ino==inode && s.st_uid==geteuid() &&
                   s.st_mode==mode;
        }
        bool regular(const struct stat& s) const {
            return matches(s,S_IFREG|0600) && s.st_nlink==1 && s.st_size==0;
        }
    } directory,lock;
    bool attempted=false,held=false;

    bool pins() {
        auto path=std::getenv("XDG_RUNTIME_DIR"),input=std::getenv("ATRIUM_TEST_PINS");
        if(!path || std::string_view(path)!=root || !input || !geteuid() || getuid()!=geteuid())
            return false;
        const char* p=input;
        auto end=p+std::string_view(input).size();
        for(auto field:{&directory.device,&directory.inode,&lock.device,&lock.inode}) {
            if(field!=&directory.device && (p==end || *p++!=':')) return false;
            auto [next,ec]=std::from_chars(p,end,*field);
            if(ec!=std::errc{}) return false;
            p=next;
        }
        return p==end;
    }
    bool validDirectory() const {
        struct stat s{};
        struct statfs fs{};
        return !fstat(dir.fd,&s) && directory.matches(s,S_IFDIR|0700) &&
               !fstatfs(dir.fd,&fs) && fs.f_type==TMPFS_MAGIC &&
               !lstat(root,&s) && directory.matches(s,S_IFDIR|0700);
    }
    bool valid() const {
        struct stat s{};
        return validDirectory() && !fstat(file.fd,&s) && lock.regular(s) &&
               !fstatat(dir.fd,name,&s,AT_SYMLINK_NOFOLLOW) && lock.regular(s);
    }
    bool openPinned() {
        // Both components are fixed; never traverse a parent symlink.
        Descriptor tmp,entry;
        tmp.fd=open("/tmp",O_PATH|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
        if(tmp.fd<0) return false;
        dir.fd=openat(tmp.fd,"atrium-runtime",O_PATH|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
        if(!validDirectory()) return false;
        entry.fd=openat(dir.fd,name,O_PATH|O_NOFOLLOW|O_CLOEXEC);
        struct stat s{};
        if(fstat(entry.fd,&s) || !lock.regular(s) || s.st_dev!=directory.device) return false;
        // Reopen only this pinned regular inode, not a possibly swapped
        // directory entry. The fixture has its own procfs.
        char path[64];
        std::snprintf(path,sizeof path,"/proc/self/fd/%d",entry.fd);
        file.fd=open(path,O_RDWR|O_NONBLOCK|O_CLOEXEC);
        return valid();
    }
public:
    bool acquire() {
        if(attempted) return false;
        attempted=true;
        if(!pins() || !openPinned() || flock(file.fd,LOCK_EX|LOCK_NB) || !valid()) {
            release();
            return false;
        }
        return held=true;
    }
    bool current() const { return held && valid(); }
    void release() {
        held=false;
        file.reset(); // Last close only, never unlock a shared description.
        dir.reset();
    }
};
}
