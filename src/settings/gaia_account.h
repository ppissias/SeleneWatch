#pragma once

#include <QtCore/QString>

// Feature-144: the observer's own account at the Gaia archive of ESA. It is optional: with it
// the archive often serves faster. The password is kept encrypted by Windows for the
// observer's own Windows account, and it never appears in a log, a report or an address.
struct GaiaAccount
{
    QString user, password;
    [[nodiscard]] bool complete() const { return !user.isEmpty() && !password.isEmpty(); }
    bool operator==(const GaiaAccount&) const = default;
};
[[nodiscard]] GaiaAccount savedGaiaAccount();
// Without a name, the account is forgotten. False when the password could not be kept.
bool saveGaiaAccount(const GaiaAccount& account);
