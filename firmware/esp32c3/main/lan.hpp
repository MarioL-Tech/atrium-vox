#pragma once
#include "setup.hpp"
#include <cstdio>
extern "C" {
#include "mbedtls/constant_time.h"
}
#include "mbedtls/pk.h"
#include "mbedtls/sha256.h"
#include "mbedtls/x509_crt.h"

namespace vox::setup::lan {
constexpr View host="vox.local", origin="https://vox.local";
// Host byte order. Restrict Studio to a private IPv4 subnet on the station.
inline bool privateAddress(uint32_t ip) {
    return ip>>24==10 || ip>>20==0xac1 || ip>>16==0xc0a8;
}
inline bool localPeer(uint32_t board,uint32_t mask,uint32_t peer) {
    return mask && privateAddress(board) && privateAddress(peer) &&
           (board&mask)==(peer&mask);
}
inline void formatIp(uint32_t ip,char (&out)[16]) {
    std::snprintf(out,sizeof out,"%u.%u.%u.%u",unsigned(ip>>24),unsigned(ip>>16&255),
                  unsigned(ip>>8&255),unsigned(ip&255));
}
inline bool requestAllowed(View authority,View source,bool write,uint32_t ip=0) {
    if (authority.size()>4 && authority.substr(authority.size()-4)==":443")
        authority.remove_suffix(4);
    char current[16]{};
    formatIp(ip,current);
    if (authority!=host && (!privateAddress(ip) || authority!=current)) return false;
    return (!write && source.empty()) ||
           (source.substr(0,8)=="https://" && source.substr(8)==authority);
}

// One NVS record, independent of the Wi-Fi and Studio profile. Never served.
// Retain the old verifier field for NVS compatibility and enrollment binding only.
struct Identity {
    uint16_t certSize=0,keySize=0;
    unsigned char cert[640]{},key[160]{},verifier[32]{};
    bool valid() const {
        return certSize && certSize<=sizeof cert && keySize && keySize<=sizeof key;
    }
    void clear() { wipe(this,sizeof *this); }
};

inline bool fingerprint(const Identity& id,char (&out)[65]) {
    unsigned char digest[32];
    if (!id.valid() || mbedtls_sha256(id.cert,id.certSize,digest,0)) return false;
    constexpr char alphabet[]="0123456789ABCDEF";
    for (unsigned i=0;i<32;++i) {
        out[2*i]=alphabet[digest[i]>>4];
        out[2*i+1]=alphabet[digest[i]&15];
    }
    out[64]=0;
    return true;
}

inline bool tokenHash(View token,unsigned char (&digest)[32]) {
    if (token.size()!=32) return false;
    for (char c:token) if (hex(c)<0) return false;
    return mbedtls_sha256(reinterpret_cast<const unsigned char*>(token.data()),32,digest,0)==0;
}


// Only called on explicit USB provisioning. The platform supplies its secure
// random source while the Wi-Fi radio is running. Nothing is compiled in.
using Random=int(*)(void*,unsigned char*,size_t);
inline bool issue(Identity& id,View token,Random random,void* context,uint32_t ip) {
    id.clear();
    if (!privateAddress(ip)) return false;
    mbedtls_pk_context pk;
    mbedtls_pk_init(&pk);
    mbedtls_x509write_cert crt;
    mbedtls_x509write_crt_init(&crt);
    auto generate=[&]() {
        unsigned char serial[16];
        if (!random || !tokenHash(token,id.verifier) || random(context,serial,sizeof serial)) return false;
        serial[0]=(serial[0]&0x7f)|1;
        if (mbedtls_pk_setup(&pk,mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY)) ||
            mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_SECP256R1,mbedtls_pk_ec(pk),random,context)) return false;
        mbedtls_x509write_crt_set_version(&crt,MBEDTLS_X509_CRT_VERSION_3);
        mbedtls_x509write_crt_set_md_alg(&crt,MBEDTLS_MD_SHA256);
        mbedtls_x509write_crt_set_subject_key(&crt,&pk);
        mbedtls_x509write_crt_set_issuer_key(&crt,&pk);
        unsigned char name[]="vox.local";
        mbedtls_x509_san_list san{};
        san.node.type=MBEDTLS_X509_SAN_DNS_NAME;
        san.node.san.unstructured_name.p=name;
        san.node.san.unstructured_name.len=sizeof name-1;
        unsigned char bytes[]={uint8_t(ip>>24),uint8_t(ip>>16),uint8_t(ip>>8),uint8_t(ip)};
        mbedtls_x509_san_list address{};
        address.node.type=MBEDTLS_X509_SAN_IP_ADDRESS;
        address.node.san.unstructured_name.p=bytes;
        address.node.san.unstructured_name.len=sizeof bytes;
        san.next=&address;
        if (mbedtls_x509write_crt_set_serial_raw(&crt,serial,sizeof serial) ||
            mbedtls_x509write_crt_set_subject_name(&crt,"CN=vox.local") ||
            mbedtls_x509write_crt_set_issuer_name(&crt,"CN=vox.local") ||
            mbedtls_x509write_crt_set_subject_alternative_name(&crt,&san) ||
            mbedtls_x509write_crt_set_validity(&crt,"20250101000000","20350101000000") ||
            mbedtls_x509write_crt_set_basic_constraints(&crt,0,-1) ||
            mbedtls_x509write_crt_set_key_usage(&crt,MBEDTLS_X509_KU_DIGITAL_SIGNATURE)) return false;
        int n=mbedtls_x509write_crt_der(&crt,id.cert,sizeof id.cert,random,context);
        if (n<=0) return false;
        id.certSize=uint16_t(n);
        std::memmove(id.cert,id.cert+sizeof id.cert-n,n);
        wipe(id.cert+n,sizeof id.cert-n);
        n=mbedtls_pk_write_key_der(&pk,id.key,sizeof id.key);
        if (n<=0) return false;
        id.keySize=uint16_t(n);
        std::memmove(id.key,id.key+sizeof id.key-n,n);
        wipe(id.key+n,sizeof id.key-n);
        return true;
    };
    bool ok=generate();
    mbedtls_x509write_crt_free(&crt);
    mbedtls_pk_free(&pk);
    if (!ok) id.clear();
    return ok;
}
}
