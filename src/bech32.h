#pragma once
#include <QByteArray>

// NIP-19 and BOLT 11 use the original Bech32 checksum.
namespace Bech32 {
inline constexpr char alphabet[] = "qpzry9x8gf2tvdw0s3jn54khce6mua7l";
inline quint32 step(quint32 sum, quint8 value) {
    constexpr quint32 generators[] = {0x3b6a57b2, 0x26508e6d, 0x1ea119fa, 0x3d4233dd, 0x2a1462b3};
    auto next = ((sum & 0x1ffffff) << 5) ^ value;
    for (int i = 0; i < 5; ++i)
        if ((sum >> (25 + i)) & 1)
            next ^= generators[i];
    return next;
}
inline quint32 prefix(const QByteArray &hrp) {
    quint32 sum = 1;
    for (char c : hrp)
        sum = step(sum, c >> 5);
    sum = step(sum, 0);
    for (char c : hrp)
        sum = step(sum, c & 31);
    return sum;
}
}
