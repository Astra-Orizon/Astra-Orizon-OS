# Native HTTPS and network compatibility

Updated 2026-09-07. Production HTTPS uses BearSSL compiled into Astra, over
Astra's own TCP and NIC drivers. No Mac/Linux bridge is required.

## Implemented

- TLS 1.2 with ECDHE RSA/ECDSA, AES-GCM and ChaCha20-Poly1305; RSA AES-GCM
  and RSA AES-128-CBC/SHA-256 remain offered for compatibility.
- Certificate chain, DNS hostname, signature and validity checks. A stable UTC
  RTC snapshot provides time. Invalid certificates remain rejected.
- A compiled Mozilla CA bundle, including RSA and EC roots. The old custom
  RSA-2048 TLS implementation has been removed from the active kernel.
- DNS question/transaction matching, bounded compression decoding, CNAME
  follow-up (up to eight queries), literal IPv4 addresses, and TCP fallback
  for truncated or unanswered UDP queries. TCP DNS responses are bounded to 4094 bytes.
- Correct on-subnet routing, TCP write retransmission and buffered receipt.
- RTL8139 64 KiB receive-ring wrap handling. Crossing frames must be copied
  from both ends of the ring; the old tail-pad read corrupted larger downloads.
- HTTP origin ports, scheme-preserving network-path redirects, explicit identity
  encoding, bounded chunk decoding and response framing. Responses are limited
  to 2 MiB including headers; oversized/unsupported responses report an error.

Use `make run` on macOS. The launcher includes `-cpu max` so the emulated CPU
provides RDRAND. Machines without RDRAND currently cannot use HTTPS: Astra
fails with a specific error instead of inventing predictable key material.
This change is not a claim of support for physical 2008 MacBook Pro hardware.

## Remaining limitations

TLS 1.3-only sites, IPv6-only sites, HTTP/2/3-only services, compressed responses
that ignore `Accept-Encoding: identity`, and client-certificate authentication
are unsupported. There is no certificate revocation service, Firefox's extra
root-policy constraints, or automatic root-store update. This is an experimental
OS networking implementation, not a production-browser security assurance.

Astra still has a limited text-row renderer and JavaScript subset. Successful
HTTPS does not imply full rendering, sign-in, video, CAPTCHA, or web-app support.
The URL parser retains its 79-character host and 159-character path limits.
No claim of opening every website is made.

## Reproducible tests

- `make network-host-test`: bounded DNS/HTTP cases under ASan and UBSan.
- `make network-test`: actual i386 guest, local DNS/HTTP/TLS servers, RSA and
  ECDSA chains, wrong hostname, expired/untrusted certificates, large encrypted
  response crossing the NIC ring repeatedly, and chunked transfer.
- `python3 tests/run_live_network_guest.py`: optional internet smoke test using
  production roots against example.com, www.wikipedia.org and www.cloudflare.com.
  This checks native transport, not full page rendering.
- `make css-test`: existing renderer regression suite, including offline guest.

Test certificates and their private keys are generated under build/network-test;
only the dedicated test kernel includes the temporary test roots. Test ports
are loopback-only. Guest test logs are saved in that directory.

## Upstream and trust-store maintenance

BearSSL source: https://www.bearssl.org/git/BearSSL
Revision: 7bea48e5e850ab4cafbe68d3765cdaba13a86d6f (2026-04-06).
The MIT licence is preserved in upstream/bearssl/LICENSE.txt and source files.
Generated upstream C sources are retained for offline builds.

The public CA input is config/ca-bundle.pem from https://curl.se/ca/cacert.pem,
retrieved 2026-09-07 (bundle dated 2026-08-13), licensed under MPL 2.0.
After reviewing a replacement bundle, run `sh scripts/generate-bearssl-roots.sh`,
then the network tests and rebuild the image. It does not import private host
certificates or the test CA into production.

References:
- https://bearssl.org/api1.html
- https://bearssl.org/apidoc/bearssl__ssl_8h.html
- https://www.rfc-editor.org/rfc/rfc1035
- https://www.rfc-editor.org/rfc/rfc9112
- https://curl.se/docs/caextract.html
- https://github.com/qemu/qemu/blob/master/hw/net/rtl8139.c
