#pragma once

#include "settings/gaia_account.h"
#include "sky/star_lookup.h"

#include <QtCore/QObject>
#include <QtCore/QPointer>
#include <QtCore/QTimer>

#include <filesystem>
#include <functional>
#include <thread>
#include <vector>

class QNetworkAccessManager;
class QNetworkReply;

// Feature-144: asks the star catalogues for one star, when the observer presses a button.
// First the name, then the stars of Gaia DR3 around its place. There are several copies of
// each catalogue. When one takes longer than some seconds, the next is asked as well, and
// the first useful answer counts. Only the name or the place of the star is sent. When no
// copy of Gaia answers, the star database of ASTAP on this computer helps out.
// It owns its network manager unless a test supplies one that outlives it.
class StarLookupClient : public QObject
{
    Q_OBJECT

public:
    explicit StarLookupClient(QObject* parent = nullptr, QNetworkAccessManager* network = nullptr);
    ~StarLookupClient() override;

    // Ends in found or failed, never before it returns. A look-up in hand is given up.
    void lookUp(const QString& written);
    void cancel();
    [[nodiscard]] bool busy() const { return busy_; }
    // The folder of ASTAP with its star database. Empty: none.
    void setDatabase(std::filesystem::path folder) { database_ = std::move(folder); }
    // With an account the Gaia archive of ESA is asked first, logged in, and logged out again
    // afterwards. The password goes to this archive only and is never shown or written.
    void setGaiaAccount(GaiaAccount account) { account_ = std::move(account); }
    // Logs in and out again. Ends in accountChecked.
    void checkAccount(const GaiaAccount& account);
    // Tests: until the next copy is asked, and until a question is given up.
    void setPatience(int nextMs, int giveUpMs);

signals:
    void progress(const QString& text);
    // remark: what could not be checked. Usually empty.
    void found(const KnownStar& star, const QString& remark);
    void failed(const QString& reason);
    void accountChecked(bool accepted, const QString& text);

private:
    using Answered = std::function<void(const std::vector<StarRow>& rows, const QString& who)>;
    void ask(std::vector<StarQuestion> questions, const QString& what, Answered answered, std::function<void()> nobody);
    void askNext();
    void send(const StarQuestion& question);
    [[nodiscard]] QNetworkReply* logIn(const GaiaAccount& account);
    void logOut();
    [[nodiscard]] std::vector<StarQuestion> withAccount(std::vector<StarQuestion> questions) const;
    void replied(QNetworkReply* reply, const QString& who);
    void closeQuestion();
    void askGaia(KnownStar star);
    void askDatabase(const KnownStar& star);
    void finish(const KnownStar& star, const QString& remark);
    void fail(const QString& reason);

    QNetworkAccessManager* network_;
    QTimer next_, giveUp_;
    int nextMs_{4000}, giveUpMs_{60000};
    bool busy_{false};
    unsigned run_{0}; // A late answer of the database belongs to an earlier look-up.
    std::filesystem::path database_;
    GaiaAccount account_;
    bool loggedIn_{false};
    QString accountProblem_; // Of this look-up.
    StarName name_;
    QString what_;
    std::vector<StarQuestion> questions_;
    size_t asked_{0};
    std::vector<QPointer<QNetworkReply>> replies_;
    Answered answered_;
    std::function<void()> nobody_;
    std::jthread reader_;
};
