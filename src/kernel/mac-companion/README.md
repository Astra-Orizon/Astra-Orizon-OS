# Astra Mac unlock companion

This companion is intentionally not enabled by the Debian host yet. Build and
run it on the paired Mac. It authenticates locally with Touch ID, keeps its
prototype signing key only in memory, and sends signed
challenge/response heartbeats to the Astra host.

The host must pin the public-key fingerprint out of band before trusting it.
Do not copy a private key or a gocryptfs passphrase into this repository.
The optional reference public key for this prototype lives beside this README
as `mac-public-key.txt`; it is not used by Astra's native build or kernel.

The current Astra host is `192.168.1.136` and the prototype port is `18777`.
The host-side verifier is deliberately a status-only prototype: it does not
mount or unmount the project until pairing and recovery procedures have been
tested.

Build on macOS:

```sh
swiftc -framework CryptoKit -framework LocalAuthentication -framework Network \
  -framework Security \
  MacCompanion.swift -o AstraMacCompanion
./AstraMacCompanion 192.168.1.136 18777
```

The first run prints a public-key fingerprint. Verify that fingerprint on the
Debian host before enabling any mount hook. The key is retained in the Mac
Keychain so restarts keep the same pairing. Do not use it as a finished
production lock until the key is moved to a biometry-protected Secure Enclave
item and lock-state notifications are tested on the actual Mac.
