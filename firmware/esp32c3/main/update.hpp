#pragma once
#include <cstdint>
#include <cstring>
#include <cstdio>
#include "mbedtls/pk.h"
#include "mbedtls/sha256.h"

namespace vox::update {
constexpr size_t slot=0x1f0000, headerSize=128, prefixSize=112;
constexpr uint32_t maxRelease=999999999;
using Byte=unsigned char;

inline uint32_t little(const Byte* p) {
    return uint32_t(p[0]) | uint32_t(p[1])<<8 | uint32_t(p[2])<<16 | uint32_t(p[3])<<24;
}

inline bool verify(const Byte* header,size_t total,uint32_t current,
                   const Byte* publicKey,size_t keySize) {
    if (total<headerSize+prefixSize || total>slot+headerSize ||
        std::memcmp(header,"VOXOTA01",8)!=0 || little(header+8)!=total-headerSize ||
        little(header+12)<=current || little(header+12)>maxRelease) return false;
    const unsigned len=header[48];
    if (len<8 || len>72) return false;
    for (size_t i=49+len;i<headerSize;++i) if (header[i]) return false;
    mbedtls_pk_context pk;
    mbedtls_pk_init(&pk);
    Byte hash[32];
    const bool ok=mbedtls_sha256(header,48,hash,0)==0 &&
        mbedtls_pk_parse_public_key(&pk,publicKey,keySize)==0 &&
        mbedtls_pk_can_do(&pk,MBEDTLS_PK_ECDSA) && mbedtls_pk_get_bitlen(&pk)==256 &&
        mbedtls_pk_verify(&pk,MBEDTLS_MD_SHA256,hash,sizeof hash,header+49,len)==0;
    mbedtls_pk_free(&pk);
    return ok;
}

// IDF app descriptor directly follows the 24-byte image and 8-byte segment headers.
inline bool compatible(const Byte* image,uint32_t release) {
    char version[32]{},project[32]="vox_ota";
    std::snprintf(version,sizeof version,"%lu",static_cast<unsigned long>(release));
    return image[0]==0xe9 && image[12]==5 && !image[13] && image[23]==1 &&
        little(image+32)==0xabcd5432 && !std::memcmp(image+48,version,32) &&
        !std::memcmp(image+80,project,32);
}

enum class Result { Rejected, Interrupted, Storage, Staged };

// Authenticate the manifest before erasing anything. Stream only the IDF image,
// never the wrapper. finish() consumes the flash handle even when validation fails.
template<class Read,class Flash>
Result install(size_t total,uint32_t current,const Byte* key,size_t keySize,
               Read read,Flash& flash) {
    if (total<headerSize+prefixSize || total>slot+headerSize) return Result::Rejected;
    Byte header[headerSize],block[2048],digest[32];
    if (!read(header,sizeof header)) return Result::Interrupted;
    if (!verify(header,total,current,key,keySize)) return Result::Rejected;
    if (!read(block,prefixSize)) return Result::Interrupted;
    if (!compatible(block,little(header+12))) return Result::Rejected;
    size_t left=total-headerSize;
    if (!flash.begin(left)) return Result::Storage;
    mbedtls_sha256_context sha;
    mbedtls_sha256_init(&sha);
    auto stream=[&]() {
        if (mbedtls_sha256_starts(&sha,0)) return Result::Storage;
        size_t n=prefixSize;
        while (true) {
            if (mbedtls_sha256_update(&sha,block,n) || !flash.write(block,n))
                return Result::Storage;
            left-=n;
            if (!left) break;
            n=left<sizeof block ? left : sizeof block;
            if (!read(block,n)) return Result::Interrupted;
        }
        if (mbedtls_sha256_finish(&sha,digest) || std::memcmp(digest,header+16,32))
            return Result::Rejected;
        return Result::Staged;
    };
    Result result=stream();
    mbedtls_sha256_free(&sha);
    if (result!=Result::Staged) flash.abort();
    else if (!flash.finish() || !flash.select()) result=Result::Storage;
    return result;
}

struct Health {
    struct Link { bool online, interrupted; };

    // One consumer, also the sole owner of server start/stop. The first
    // observation consumes any latched loss, not the online bit.
    template<class Observe,class Running,class Clock>
    bool ready(Observe observe,Running running,Clock nowUs) {
        const Link first=observe(true);
        if (!first.online || !running()) return reset();
        const int64_t now=nowUs();
        if (now<0 || now<lastUs) return reset();
        lastUs=now;
        if (first.interrupted || sinceUs<0) sinceUs=now;
        if (now-sinceUs<15000000) return false;

        if (!running()) return reset();
        // Final non-consuming snapshot is admission, not flash completion.
        const Link last=observe(false);
        if (!last.online || last.interrupted) return reset();
        return true;
    }
private:
    int64_t sinceUs=-1,lastUs=-1;
    bool reset() { sinceUs=lastUs=-1; return false; }
};
}
