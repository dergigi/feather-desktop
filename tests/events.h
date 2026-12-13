#pragma once
#include "nostr.h"
#include <QJsonArray>
#include <secp256k1_schnorrsig.h>

namespace Fixture {
// These deterministic keys exist only in the test binary.
inline QJsonObject event(int key, qint64 time, QString text, QJsonArray tags = {}, int kind = 1) {
    auto *ctx = secp256k1_context_create(SECP256K1_CONTEXT_NONE);
    unsigned char secret[32]{}, pub[32], sig[64];
    secret[31] = key;
    secp256k1_keypair pair;
    secp256k1_xonly_pubkey pk;
    if (!secp256k1_keypair_create(ctx, &pair, secret) || !secp256k1_keypair_xonly_pub(ctx, &pk, nullptr, &pair)
        || !secp256k1_xonly_pubkey_serialize(ctx, pub, &pk))
        qFatal("Test key creation failed");
    QJsonObject result{{"pubkey", QString::fromLatin1(QByteArray(reinterpret_cast<char *>(pub), 32).toHex())},
                       {"content", text}, {"tags", tags}, {"kind", kind}, {"created_at", time}};
    const auto digest = Nostr::digest(result);
    result["id"] = QString::fromLatin1(digest.toHex());
    if (!secp256k1_schnorrsig_sign32(ctx, sig, reinterpret_cast<const unsigned char *>(digest.constData()), &pair, nullptr))
        qFatal("Test signature failed");
    result["sig"] = QString::fromLatin1(QByteArray(reinterpret_cast<char *>(sig), 64).toHex());
    secp256k1_context_destroy(ctx);
    return result;
}
}
