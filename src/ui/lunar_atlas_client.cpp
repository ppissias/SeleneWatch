#include "ui/lunar_atlas_client.h"

#include "selenewatch_version.h"

#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>

#include <algorithm>
#include <cmath>

LunarAtlasClient::LunarAtlasClient(QObject* parent, QNetworkAccessManager* network)
    : QObject(parent)
    , network_(network ? network : new QNetworkAccessManager(this))
{
}

LunarAtlasClient::~LunarAtlasClient()
{
    cancel();
}

QUrl LunarAtlasClient::solveMoonUrl()
{
    return QUrl(QStringLiteral("https://skysolver.app/api/v1/solve/moon"));
}

void LunarAtlasClient::cancel()
{
    if (activeReply_)
    {
        QNetworkReply* reply = activeReply_;
        activeReply_.clear();
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
    tryingFallback_ = false;
    firstAttempt_ = {};
    fallbackJpegB64_.clear();
    fallbackVariant_.clear();
}

void LunarAtlasClient::solve(const MoonSolveStack& stack, std::optional<double> arcsecPerPixel,
    bool preferEarthshineFlat)
{
    cancel();
    pendingStack_ = stack;
    pendingArcsecPerPx_ = arcsecPerPixel;
    firstAttempt_ = {};
    tryingFallback_ = false;

    QByteArray primaryJpeg;
    QString primaryVariant;
    if (preferEarthshineFlat)
    {
        if (!stack.flatJpegB64.isEmpty())
        {
            primaryJpeg = stack.flatJpegB64;
            primaryVariant = QStringLiteral("flat");
            if (!stack.claheJpegB64.isEmpty())
            {
                fallbackJpegB64_ = stack.claheJpegB64;
                fallbackVariant_ = QStringLiteral("clahe");
            }
            else if (!stack.naturalJpegB64.isEmpty())
            {
                fallbackJpegB64_ = stack.naturalJpegB64;
                fallbackVariant_ = QStringLiteral("natural");
            }
        }
        else if (!stack.claheJpegB64.isEmpty())
        {
            primaryJpeg = stack.claheJpegB64;
            primaryVariant = QStringLiteral("clahe");
            if (!stack.naturalJpegB64.isEmpty())
            {
                fallbackJpegB64_ = stack.naturalJpegB64;
                fallbackVariant_ = QStringLiteral("natural");
            }
        }
        else if (!stack.naturalJpegB64.isEmpty())
        {
            primaryJpeg = stack.naturalJpegB64;
            primaryVariant = QStringLiteral("natural");
        }
    }
    else
    {
        if (!stack.naturalJpegB64.isEmpty())
        {
            primaryJpeg = stack.naturalJpegB64;
            primaryVariant = QStringLiteral("natural");
            if (!stack.claheJpegB64.isEmpty())
            {
                fallbackJpegB64_ = stack.claheJpegB64;
                fallbackVariant_ = QStringLiteral("clahe");
            }
        }
        else if (!stack.claheJpegB64.isEmpty())
        {
            primaryJpeg = stack.claheJpegB64;
            primaryVariant = QStringLiteral("clahe");
        }
    }

    if (!primaryJpeg.isEmpty())
    {
        submitAttempt(primaryJpeg, primaryVariant);
    }
    else
    {
        LunarView failed;
        failed.error = QStringLiteral("No stacked image available to solve.");
        emit solveFinished(failed);
    }
}

void LunarAtlasClient::setRateLimit(int maxRequests, std::chrono::milliseconds window)
{
    maxRequestsPerWindow_ = std::max(1, maxRequests);
    rateWindow_ = std::max(std::chrono::milliseconds(1), window);
    requestTimes_.clear();
    blockedUntil_ = {};
    consecutiveRateLimits_ = 0;
}

void LunarAtlasClient::pruneRequestTimes(std::chrono::steady_clock::time_point now) const
{
    while (!requestTimes_.empty() && (now - requestTimes_.front()) >= rateWindow_)
        requestTimes_.pop_front();
}

int LunarAtlasClient::rateLimitWaitSeconds() const
{
    const auto now = std::chrono::steady_clock::now();
    pruneRequestTimes(now);
    double waitSec = 0.0;
    if (blockedUntil_.time_since_epoch().count() != 0 && now < blockedUntil_)
        waitSec = std::max(waitSec, std::chrono::duration<double>(blockedUntil_ - now).count());
    if (static_cast<int>(requestTimes_.size()) >= maxRequestsPerWindow_)
    {
        const auto expires = requestTimes_.front() + rateWindow_;
        if (now < expires)
            waitSec = std::max(waitSec, std::chrono::duration<double>(expires - now).count());
    }
    return waitSec > 0.0 ? std::max(1, static_cast<int>(std::ceil(waitSec))) : 0;
}

void LunarAtlasClient::submitAttempt(const QByteArray& jpegB64, const QString& variant)
{
    const int waitSec = rateLimitWaitSeconds();
    if (waitSec > 0)
    {
        if (tryingFallback_ && firstAttempt_.valid)
        {
            emit solveFinished(firstAttempt_);
            return;
        }
        LunarView blocked;
        blocked.variant = variant;
        blocked.error = QStringLiteral("Rate limit protection active — wait %1 s before next SkySolver query.").arg(waitSec);
        emit solveFinished(blocked);
        return;
    }

    requestTimes_.push_back(std::chrono::steady_clock::now());

    QString statusMsg;
    if (variant == QStringLiteral("flat"))
        statusMsg = QStringLiteral("Querying SkySolver (glare-flattened earthshine)…");
    else if (variant == QStringLiteral("natural"))
        statusMsg = tryingFallback_
            ? QStringLiteral("Retrying SkySolver (stacked Moon)…")
            : QStringLiteral("Querying SkySolver (stacked Moon)…");
    else
        statusMsg = tryingFallback_
            ? QStringLiteral("Retrying SkySolver (enhanced earthshine)…")
            : QStringLiteral("Querying SkySolver (enhanced earthshine)…");
    emit solveStatusChanged(statusMsg);

    QNetworkRequest request(solveMoonUrl());
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("SeleneWatch/" SELENEWATCH_VERSION));
    request.setTransferTimeout(25000);

    const QByteArray payload = QJsonDocument(QJsonObject{
        {QStringLiteral("image"), QString::fromLatin1(jpegB64)}
    }).toJson(QJsonDocument::Compact);

    QNetworkReply* reply = network_->post(request, payload);
    activeReply_ = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, variant] {
        onReplyFinished(reply, variant);
    });
}

void LunarAtlasClient::onReplyFinished(QNetworkReply* reply, const QString& variant)
{
    if (!reply)
        return;
    const bool current = (activeReply_ == reply);
    if (current)
        activeReply_.clear();

    const QNetworkReply::NetworkError netErr = reply->error();
    const QString netErrText = reply->errorString();
    const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray retryAfterRaw = reply->rawHeader("Retry-After");
    const QByteArray body = reply->readAll();
    reply->deleteLater();
    if (!current)
        return;

    if (httpStatus == 429)
    {
        ++consecutiveRateLimits_;
        bool okInt = false;
        const int headerSec = QString::fromLatin1(retryAfterRaw).trimmed().toInt(&okInt);
        const int backoffSec = okInt && headerSec > 0
            ? std::clamp(headerSec, 5, 300)
            : std::min(120, 30 * (1 << std::min(consecutiveRateLimits_ - 1, 2)));
        blockedUntil_ = std::chrono::steady_clock::now() + std::chrono::seconds(backoffSec);

        LunarView limited;
        limited.variant = variant;
        limited.error = QStringLiteral("SkySolver rate limit (HTTP 429) — pausing requests for %1 s.").arg(backoffSec);
        emit solveFinished(limited);
        return;
    }

    if (httpStatus >= 200 && httpStatus < 300)
        consecutiveRateLimits_ = 0;

    LunarView result;
    if (netErr != QNetworkReply::NoError && body.isEmpty())
    {
        result.variant = variant;
        result.error = httpStatus > 0
            ? QString("SkySolver returned HTTP %1").arg(httpStatus)
            : QString("SkySolver request failed: %1").arg(netErrText);
    }
    else
    {
        result = parseSkySolverMoonResponse(body, pendingStack_.width, pendingStack_.height,
            pendingStack_.nativeWidth, pendingStack_.nativeHeight, variant);
        if (httpStatus >= 400 && result.error.isEmpty())
            result.error = QString("SkySolver returned HTTP %1").arg(httpStatus);
    }

    const bool scaleOk = result.scaleConsistentWith(pendingArcsecPerPx_);
    const bool strongSolve = result.valid && result.solved && scaleOk;

    if (!tryingFallback_ && !strongSolve && !fallbackJpegB64_.isEmpty())
    {
        firstAttempt_ = result;
        tryingFallback_ = true;
        submitAttempt(fallbackJpegB64_, fallbackVariant_);
        return;
    }

    if (tryingFallback_ && firstAttempt_.valid)
    {
        const auto score = [&](const LunarView& v) {
            if (!v.valid) return -10000.0;
            const double ratio = v.confidence / std::max(v.runnerUp, 0.002);
            const double scaleBonus = v.scaleConsistentWith(pendingArcsecPerPx_) ? 100.0 : -1000.0;
            return scaleBonus + (v.solved ? 50.0 : 0.0) + std::min(ratio, 40.0) + v.confidence * 10.0;
        };
        if (score(firstAttempt_) > score(result))
            result = firstAttempt_;
    }

    emit solveFinished(result);
}
