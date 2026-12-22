#pragma once
#include "lan.hpp"

namespace vox::setup::lan {
// USB or a paired administrator authorizes one redemption, never an ambient
// "first browser wins" window. Only keep the short-lived proof in RAM.
struct Invitation {
    char code[10]{};
    int64_t until=0;
    unsigned attempts=0;

    void clear() { wipe(code,sizeof code); until=0; attempts=0; }
    void arm(View random,int64_t now) {
        clear();
        if (random.size()!=32) return;
        for (char c:random) if (hex(c)<0) return;
        std::memcpy(code,random.data(),sizeof code);
        until=now+120000000;
        attempts=5;
    }
    bool redeem(View input,int64_t now) {
        if (!attempts || now>=until) { clear(); return false; }
        bool ok=input.size()==sizeof code && mbedtls_ct_memcmp(code,input.data(),sizeof code)==0;
        --attempts;
        if (ok || !attempts) clear();
        return ok;
    }
};

// Keep the full random value on the device. Only the ten-digit proof is
// displayed. The response is never persisted or included in a URL.
inline void randomHex(const unsigned char (&bytes)[16],char (&token)[33]) {
    constexpr char alphabet[]="0123456789abcdef";
    for (unsigned i=0;i<16;++i) {
        token[2*i]=alphabet[bytes[i]>>4];
        token[2*i+1]=alphabet[bytes[i]&15];
    }
    token[32]=0;
}

inline View cookieToken(View cookies) {
    constexpr View prefix="__Host-vox=";
    View token;
    while (!cookies.empty()) {
        auto sep=cookies.find(';');
        auto part=cookies.substr(0,sep);
        while (!part.empty() && (part.front()==' ' || part.front()=='\t')) part.remove_prefix(1);
        if (part.substr(0,prefix.size())==prefix) {
            if (!token.empty() || part.size()!=prefix.size()+32) return {};
            token=part.substr(prefix.size());
        }
        if (sep==View::npos) break;
        cookies.remove_prefix(sep+1);
    }
    return token;
}

// Never persist raw cookies. Bind the small ring to this LAN enrollment.
struct Browsers {
    static constexpr unsigned count=4;
    unsigned char binding[32]{},hashes[count][32]{};
    uint8_t next=0;
    bool matches(const Identity& id) const {
        return id.valid() && next<count && mbedtls_ct_memcmp(binding,id.verifier,32)==0;
    }
    int find(View cookies) const {
        unsigned char digest[32]{};
        if (!tokenHash(cookieToken(cookies),digest)) return -1;
        for (unsigned i=0;i<count;++i)
            if (mbedtls_ct_memcmp(hashes[i],digest,32)==0) return int(i);
        return -1;
    }
    bool add(const Identity& id,View token) {
        if (!id.valid()) return false;
        if (!matches(id)) *this={};
        if (!tokenHash(token,hashes[next])) return false;
        std::memcpy(binding,id.verifier,32);
        next=(next+1)%count;
        return true;
    }
    bool remove(View cookies) {
        int i=find(cookies);
        if (i<0) return false;
        wipe(hashes[i],32);
        return true;
    }
};
}
