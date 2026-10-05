import Foundation
import CryptoKit
import LocalAuthentication
import Network
import Security

// Prototype protocol: the host supplies a fresh nonce; the Mac signs
// nonce|timestamp|state. A captured "unlocked" packet cannot be replayed.
let host = CommandLine.arguments.count > 1 ? CommandLine.arguments[1] : "192.168.1.136"
let port = NWEndpoint.Port(rawValue: UInt16(CommandLine.arguments.count > 2 ? (Int(CommandLine.arguments[2]) ?? 18777) : 18777))!

// Keep the signing key in the macOS Keychain, never in a plaintext file.
// Production pairing should additionally use a Secure Enclave key protected
// by biometryCurrentSet.
let keyService = "org.astra.mac-companion"
let keyAccount = "signing-key"
func loadOrCreateKey() -> P256.Signing.PrivateKey {
    let query: [String: Any] = [
        kSecClass as String: kSecClassGenericPassword,
        kSecAttrService as String: keyService,
        kSecAttrAccount as String: keyAccount,
        kSecReturnData as String: true,
        kSecMatchLimit as String: kSecMatchLimitOne
    ]
    var item: CFTypeRef?
    if SecItemCopyMatching(query as CFDictionary, &item) == errSecSuccess,
       let data = item as? Data,
       let key = try? P256.Signing.PrivateKey(rawRepresentation: data) {
        return key
    }
    let key = P256.Signing.PrivateKey()
    let add: [String: Any] = [
        kSecClass as String: kSecClassGenericPassword,
        kSecAttrService as String: keyService,
        kSecAttrAccount as String: keyAccount,
        kSecAttrAccessible as String: kSecAttrAccessibleWhenUnlockedThisDeviceOnly,
        kSecValueData as String: key.rawRepresentation
    ]
    SecItemAdd(add as CFDictionary, nil)
    return key
}

let privateKey = loadOrCreateKey()
let publicKey = privateKey.publicKey.derRepresentation.base64EncodedString()
let fingerprint = SHA256.hash(data: privateKey.publicKey.derRepresentation).map { String(format: "%02x", $0) }.joined()
print("Astra companion public-key fingerprint: \(fingerprint)")
print("Astra companion public-key DER/base64: \(publicKey)")
print("Verify this fingerprint on Debian before trusting this Mac.")

func authenticate() async -> Bool {
    await withCheckedContinuation { continuation in
        let context = LAContext()
        var error: NSError?
        guard context.canEvaluatePolicy(.deviceOwnerAuthentication, error: &error) else {
            continuation.resume(returning: false); return
        }
        context.evaluatePolicy(.deviceOwnerAuthentication, localizedReason: "Unlock Astra project access") { ok, _ in
            continuation.resume(returning: ok)
        }
    }
}

func run() async {
    guard await authenticate() else { print("Astra companion: Mac authentication failed"); return }
    let connection = NWConnection(host: NWEndpoint.Host(host), port: port, using: .tcp)
    let queue = DispatchQueue(label: "org.astra.mac-companion")
    connection.start(queue: queue)
    connection.receive(minimumIncompleteLength: 1, maximumLength: 4096) { data, _, _, error in
        guard let data, error == nil, let challenge = String(data: data, encoding: .utf8), challenge.hasPrefix("CHALLENGE ") else {
            connection.cancel(); return
        }
        let nonce = challenge.dropFirst("CHALLENGE ".count).trimmingCharacters(in: .whitespacesAndNewlines)
        let timestamp = Int(Date().timeIntervalSince1970)
        let message = "\(nonce)|\(timestamp)|unlocked"
        guard let signature = try? privateKey.signature(for: Data(message.utf8)) else { connection.cancel(); return }
        let line = "{\"key\":\"\(publicKey)\",\"nonce\":\"\(nonce)\",\"timestamp\":\(timestamp),\"state\":\"unlocked\",\"signature\":\"\(signature.derRepresentation.base64EncodedString())\"}\n"
        connection.send(content: Data(line.utf8), completion: .contentProcessed { _ in connection.cancel() })
    }
}

Task { await run() }
dispatchMain()
