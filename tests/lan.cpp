#include "../firmware/esp32c3/main/lan.hpp"
#include "mbedtls/entropy.h"
#include <cassert>
#include <cstdio>
#include <string>

int main() {
    using namespace vox::setup::lan;
    mbedtls_entropy_context entropy;
    mbedtls_entropy_init(&entropy);
    Identity a,b;
    unsigned char bytes[16];
    assert(mbedtls_entropy_func(&entropy,bytes,sizeof bytes)==0);
    std::string token;
    for (auto v:bytes) {
        token+="0123456789abcdef"[v>>4];
        token+="0123456789abcdef"[v&15];
    }
    assert(!issue(a,"short",mbedtls_entropy_func,&entropy) && !a.valid());
    assert(issue(a,token,mbedtls_entropy_func,&entropy));
    assert(issue(b,token,mbedtls_entropy_func,&entropy));
    char first[65],second[65];
    assert(fingerprint(a,first) && fingerprint(b,second) && std::strcmp(first,second));
    assert(!authorized(a,token) && authorized(a,"Bearer "+token));
    assert(!authorized(a,"Bearer "+token+"0"));
    token[0]=token[0]=='0'?'1':'0';
    assert(!authorized(a,"Bearer "+token));
    assert(requestAllowed("vox.local","",false));
    assert(requestAllowed("vox.local:443","https://vox.local",true));
    assert(!requestAllowed("vox.local","",true));
    assert(!requestAllowed("vox.local","http://vox.local",true));
    assert(!requestAllowed("vox.local","null",false));
    assert(!requestAllowed("vox.local.example","https://vox.local",true));
    assert(localPeer(0xc0a80111,0xffffff00,0xc0a80112));
    assert(!localPeer(0xc0a80111,0xffffff00,0xc0a80212));
    assert(!localPeer(0xc0a80111,0,0xc0a80112));
    assert(!localPeer(0x08080808,0xffffff00,0x08080807));
    assert(privateAddress(0xac100001) && !privateAddress(0xac200001));
    mbedtls_x509_crt cert;
    mbedtls_x509_crt_init(&cert);
    assert(mbedtls_x509_crt_parse_der(&cert,a.cert,a.certSize)==0);
    mbedtls_pk_context pk;
    mbedtls_pk_init(&pk);
    assert(mbedtls_pk_parse_key(&pk,a.key,a.keySize,nullptr,0,mbedtls_entropy_func,&entropy)==0);
    assert(mbedtls_pk_check_pair(&cert.pk,&pk,mbedtls_entropy_func,&entropy)==0);
    uint32_t flags=0;
    assert(mbedtls_x509_crt_verify(&cert,&cert,nullptr,"vox.local",&flags,nullptr,nullptr)==0);
    assert(mbedtls_x509_crt_verify(&cert,&cert,nullptr,"other.local",&flags,nullptr,nullptr)!=0);
    mbedtls_pk_free(&pk);
    mbedtls_x509_crt_free(&cert);
    mbedtls_entropy_free(&entropy);
    a.clear(); b.clear();
    assert(!a.valid() && !fingerprint(a,first));
    std::puts("PASS: generated LAN certificate, matching key, hostname, owner token and origin");
}
