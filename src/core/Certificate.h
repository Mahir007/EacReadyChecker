// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QString>

namespace Certificate
{
QByteArray sha256(const QByteArray &der);

// "A3:B3:...:2E", the form openssl and the key list use.
QString fingerprint(const QByteArray &sha256);

// True if `data` is exactly one DER SEQUENCE, the outer shape of an X.509 certificate.
bool isDer(const QByteArray &data);

// For display only, never for matching. Empty if the certificate can't be parsed.
QString subject(const QByteArray &der);
} // namespace Certificate
