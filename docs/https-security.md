# HTTPS security model

Astra Orizon Browser 2.3 enables HTTPS only for its deliberately small TLS 1.2
subset. A connection is displayed as certificate-valid only after Astra checks:

- every RSA-2048/SHA-256 certificate signature up to a compiled trust anchor;
- the leaf `subjectAltName` against the requested DNS hostname;
- certificate validity against the hardware RTC;
- CA `basicConstraints`, supported critical extensions, and relevant key usage;
- every AES-CBC record HMAC and the server Finished value; and
- availability of the CPU hardware random-number generator.

The implementation fails closed. TLS 1.3, ECDHE, ECDSA, RSA keys of other sizes,
SHA-1 certificate signatures, unknown critical X.509 extensions, and chains over
four certificates are currently rejected. This means many modern public sites
will report a validation/TLS error rather than load.

The compact trust store contains the RSA-2048 roots selected from the system CA
bundle when it was generated. Maintainers can intentionally refresh it with:

```sh
make trust-store
make audit
```
