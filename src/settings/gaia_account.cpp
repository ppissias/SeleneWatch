#include "settings/gaia_account.h"

#include <QtCore/QSettings>

#ifdef Q_OS_WIN
#include <windows.h>
#include <wincrypt.h>
#endif

namespace {

// Encrypts or decrypts with a key that Windows keeps for the user who is logged in. Empty when
// that is not possible: another user, another computer, or no Windows.
QByteArray byWindows([[maybe_unused]] QByteArray bytes, [[maybe_unused]] bool encrypt)
{
#ifdef Q_OS_WIN
    DATA_BLOB in{static_cast<DWORD>(bytes.size()), reinterpret_cast<BYTE*>(bytes.data())}, out{};
    const BOOL done = encrypt ? CryptProtectData(&in, L"SeleneWatch", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)
        : CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out);
    if (!done) return {};
    const QByteArray result(reinterpret_cast<const char*>(out.pbData), static_cast<qsizetype>(out.cbData));
    SecureZeroMemory(out.pbData, out.cbData);
    LocalFree(out.pbData);
    return result;
#else
    return {};
#endif
}

} // namespace

GaiaAccount savedGaiaAccount()
{
    QSettings saved;
    saved.beginGroup("gaiaArchive");
    const QByteArray kept = saved.value("password").toByteArray();
    return {saved.value("user").toString(), kept.isEmpty() ? QString() : QString::fromUtf8(byWindows(QByteArray::fromBase64(kept), false))};
}

bool saveGaiaAccount(const GaiaAccount& account)
{
    QSettings saved;
    saved.beginGroup("gaiaArchive");
    saved.remove("");
    if (account.user.isEmpty()) return true;
    saved.setValue("user", account.user);
    if (account.password.isEmpty()) return true;
    const QByteArray kept = byWindows(account.password.toUtf8(), true);
    if (kept.isEmpty()) return false;
    saved.setValue("password", kept.toBase64());
    return true;
}
