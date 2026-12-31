#include "ui/star_lookup_client.h"

#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>

#include <algorithm>
#include <utility>

namespace {
constexpr qint64 kMaxAnswerBytes = 1024 * 1024;
// With the database of ASTAP at hand, nobody needs to wait longer for Gaia.
constexpr int kGaiaWaitMs = 20000;
constexpr const char* kEsaHost = "gea.esac.esa.int";

QNetworkRequest requestTo(const QUrl& url)
{
    QNetworkRequest request(url);
    request.setRawHeader("User-Agent", "SeleneWatch");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    return request;
}

int statusOf(const QNetworkReply* reply) { return reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(); }
}

StarLookupClient::StarLookupClient(QObject* parent, QNetworkAccessManager* network)
    : QObject(parent)
    , network_(network ? network : new QNetworkAccessManager(this))
{
    next_.setSingleShot(true);
    giveUp_.setSingleShot(true);
    connect(&next_, &QTimer::timeout, this, &StarLookupClient::askNext);
    connect(&giveUp_, &QTimer::timeout, this, [this] {
        const auto nobody = nobody_;
        closeQuestion();
        nobody();
    });
}

StarLookupClient::~StarLookupClient() { closeQuestion(); }

void StarLookupClient::setPatience(int nextMs, int giveUpMs)
{
    nextMs_ = nextMs;
    giveUpMs_ = giveUpMs;
}

void StarLookupClient::cancel()
{
    closeQuestion();
    logOut();
    busy_ = false;
}

void StarLookupClient::fail(const QString& reason)
{
    busy_ = false;
    logOut();
    emit failed(accountProblem_.isEmpty() ? reason : reason + " " + accountProblem_);
}

void StarLookupClient::lookUp(const QString& written)
{
    cancel();
    busy_ = true;
    ++run_;
    accountProblem_.clear();
    const auto name = readStarName(written);
    if (!name)
    {
        QTimer::singleShot(0, this, [this] {
            if (busy_) fail("This is neither the name of a star nor coordinates.");
        });
        return;
    }
    name_ = *name;
    if (name_.kind == StarName::Kind::Coordinates)
    {
        KnownStar star;
        star.name = name_.text.toStdString();
        star.raDeg = name_.place.raDeg;
        star.decDeg = name_.place.decDeg;
        askGaia(star);
        return;
    }
    const auto nobody = [this] {
        fail("No star catalogue answered. Check the internet connection, or enter the coordinates of the star from the prediction.");
    };
    const auto unknown = [this] {
        fail(QString("The catalogues do not know “%1”. Check the number, or enter the coordinates of the star from the prediction.").arg(name_.text));
    };
    const auto take = [this](const std::vector<StarRow>& rows, const QString& who) {
        auto star = namedStar(name_, rows);
        if (!star) return false;
        star->source = who.toStdString();
        askGaia(*star);
        return true;
    };
    ask(withAccount(nameQuestions(name_)), name_.text, [this, take, unknown, nobody](const auto& rows, const QString& who) {
        if (take(rows, who)) return;
        const auto second = secondNameQuestions(name_);
        if (second.empty()) return unknown();
        ask(second, name_.text, [take, unknown](const auto& found, const QString& from) { if (!take(found, from)) unknown(); }, nobody);
    }, nobody);
}

void StarLookupClient::askGaia(KnownStar star)
{
    const auto expected = placeOf(star, std::chrono::system_clock::time_point{std::chrono::seconds{1'451'606'400}}); // 2016, as in Gaia.
    ask(withAccount(gaiaQuestions(expected)), "the stars around it", [this, star](const auto& rows, const QString& who) {
        KnownStar better = withGaia(star, rows);
        const bool known = better.catalogue.starts_with("Gaia");
        if (known) better.source = who.toStdString();
        finish(better, known ? QString() : name_.kind == StarName::Kind::Coordinates
            ? "Gaia DR3 has no star within 3″ of these coordinates. Compare them with the prediction."
            : "Gaia DR3 does not have this star. That is usual for very bright stars.");
    }, [this, star] { askDatabase(star); });
    if (!database_.empty()) giveUp_.start(std::min(giveUpMs_, kGaiaWaitMs));
}

void StarLookupClient::askDatabase(const KnownStar& star)
{
    const QString alone = "Gaia DR3 could not be asked, so stars close to it are not known.";
    if (database_.empty()) return finish(star, alone);
    // The disk may be asleep, so the window does not wait for it.
    reader_ = std::jthread([this, star, alone, folder = database_, run = run_] {
        KnownStar better = star;
        QString remark = "Gaia DR3 could not be asked. The brightness and the stars close to it are from the star database of ASTAP.";
        try { better = withDatabase(star, StarCatalogue(folder).around(vectorTo({star.raDeg, star.decDeg}), 0.05)); }
        catch (const std::exception&) { remark = alone; }
        QMetaObject::invokeMethod(this, [this, better, remark, run] { if (busy_ && run == run_) finish(better, remark); });
    });
}

void StarLookupClient::finish(const KnownStar& star, const QString& remark)
{
    busy_ = false;
    logOut();
    emit found(star, accountProblem_.isEmpty() ? remark : (remark + " " + accountProblem_).trimmed());
}

void StarLookupClient::ask(std::vector<StarQuestion> questions, const QString& what, Answered answered, std::function<void()> nobody)
{
    closeQuestion();
    questions_ = std::move(questions);
    what_ = what;
    answered_ = std::move(answered);
    nobody_ = std::move(nobody);
    giveUp_.start(giveUpMs_);
    askNext();
}

void StarLookupClient::askNext()
{
    if (asked_ >= questions_.size()) return;
    const StarQuestion question = questions_[asked_++];
    if (asked_ < questions_.size()) next_.start(nextMs_);
    emit progress(QString("Asking %1 for %2…").arg(question.who, what_));
    if (question.url.host() != kEsaHost || !account_.complete() || loggedIn_ || !accountProblem_.isEmpty()) return send(question);
    // First the login. Without it the question is asked all the same.
    QNetworkReply* login = logIn(account_);
    replies_.push_back(login);
    connect(login, &QNetworkReply::finished, this, [this, login, question] {
        login->deleteLater();
        std::erase(replies_, login);
        loggedIn_ = login->error() == QNetworkReply::NoError && statusOf(login) == 200;
        if (const int status = statusOf(login); status == 401 || status == 403)
            accountProblem_ = "The Gaia archive of ESA did not accept your account. Check it in Settings → Gaia account….";
        send(question);
    });
}

// The page of ESA wants name and password as a form, and answers with a cookie for the questions.
QNetworkReply* StarLookupClient::logIn(const GaiaAccount& account)
{
    QNetworkRequest request = requestTo(QUrl(QString("https://%1/tap-server/login").arg(kEsaHost)));
    // Never on to another address.
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/x-www-form-urlencoded");
    request.setTransferTimeout(15000);
    return network_->post(request, "username=" + QUrl::toPercentEncoding(account.user) + "&password=" + QUrl::toPercentEncoding(account.password));
}

void StarLookupClient::logOut()
{
    if (!std::exchange(loggedIn_, false)) return;
    QNetworkRequest request = requestTo(QUrl(QString("https://%1/tap-server/logout").arg(kEsaHost)));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/x-www-form-urlencoded");
    request.setTransferTimeout(10000);
    QNetworkReply* reply = network_->post(request, QByteArray());
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
}

void StarLookupClient::checkAccount(const GaiaAccount& account)
{
    QNetworkReply* login = logIn(account);
    connect(login, &QNetworkReply::finished, this, [this, login] {
        login->deleteLater();
        const int status = statusOf(login);
        const bool accepted = login->error() == QNetworkReply::NoError && status == 200;
        if (accepted) { loggedIn_ = true; logOut(); }
        emit accountChecked(accepted, accepted ? "The Gaia archive accepted this account."
            : status == 401 || status == 403 ? "The Gaia archive did not accept this name and password."
            : "The Gaia archive did not answer as expected. Try again later.");
    });
}

std::vector<StarQuestion> StarLookupClient::withAccount(std::vector<StarQuestion> questions) const
{
    if (account_.complete()) std::ranges::stable_partition(questions, [](const StarQuestion& q) { return q.url.host() == kEsaHost; });
    return questions;
}

void StarLookupClient::send(const StarQuestion& question)
{
    QNetworkRequest request = requestTo(question.url);
    QNetworkReply* reply = nullptr;
    if (question.form.isEmpty()) reply = network_->get(request);
    else
    {
        request.setHeader(QNetworkRequest::ContentTypeHeader, "application/x-www-form-urlencoded");
        reply = network_->post(request, question.form);
    }
    replies_.push_back(reply);
    connect(reply, &QIODevice::readyRead, reply, [reply] {
        if (reply->bytesAvailable() > kMaxAnswerBytes) reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, who = question.who] { replied(reply, who); });
}

void StarLookupClient::replied(QNetworkReply* reply, const QString& who)
{
    reply->deleteLater();
    std::erase(replies_, reply);
    const bool good = reply->error() == QNetworkReply::NoError && statusOf(reply) == 200;
    if (const auto rows = good ? readStarTable(reply->readAll()) : std::nullopt)
    {
        const auto answered = answered_;
        closeQuestion();
        answered(*rows, who);
        return;
    }
    // This copy is out of order. The next one need not wait any longer.
    if (asked_ < questions_.size()) askNext();
    else if (replies_.empty())
    {
        const auto nobody = nobody_;
        closeQuestion();
        nobody();
    }
}

void StarLookupClient::closeQuestion()
{
    next_.stop();
    giveUp_.stop();
    for (const auto& reply : std::exchange(replies_, {}))
        if (reply)
        {
            reply->disconnect(this);
            reply->abort();
            reply->deleteLater();
        }
    questions_.clear();
    asked_ = 0;
    answered_ = {};
    nobody_ = {};
}
