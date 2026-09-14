#ifndef ASTRA_TLS_H
#define ASTRA_TLS_H
#include "bearssl.h"
/* No sockets, allocator, host clock or host RNG. All I/O stays in Astra. */
static void astra_tls_init(br_ssl_client_context *sc,br_x509_minimal_context *xc,
    const br_x509_trust_anchor *roots,size_t count,void *buffer,size_t size,
    const unsigned char seed[32],uint32_t days,uint32_t seconds) {
    static const uint16_t suites[]={
        BR_TLS_ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256,
        BR_TLS_ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256,
        BR_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256,
        BR_TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256,
        BR_TLS_ECDHE_ECDSA_WITH_AES_256_GCM_SHA384,
        BR_TLS_ECDHE_RSA_WITH_AES_256_GCM_SHA384,
        BR_TLS_RSA_WITH_AES_128_GCM_SHA256,
        BR_TLS_RSA_WITH_AES_256_GCM_SHA384,
        BR_TLS_RSA_WITH_AES_128_CBC_SHA256
    };
    br_ssl_client_init_full(sc,xc,roots,count);
    br_ssl_engine_set_versions(&sc->eng,BR_TLS12,BR_TLS12);
    br_ssl_engine_set_suites(&sc->eng,suites,sizeof(suites)/sizeof(suites[0]));
    br_ssl_engine_set_buffer(&sc->eng,buffer,size,1);
    br_ssl_engine_inject_entropy(&sc->eng,seed,32);
    br_x509_minimal_set_time(xc,days,seconds);
}
#endif
