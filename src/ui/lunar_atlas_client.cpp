#include "ui/lunar_atlas_client.h"

#include "selenewatch_version.h"

#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>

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
}

void LunarAtlasClient::solve(const MoonSolveStack& stack, std::optional<double> arcsecPerPixel)
{
    cancel();
    pendingStack_ = stack;
    pendingArcsecPerPx_ = arcsecPerPixel;
    firstAttempt_ = {};
    tryingFallback_ = false;

    if (!stack.naturalJpegB64.isEmpty())
    {
        submitAttempt(stack.naturalJpegB64, QStringLiteral("natural"));
    }
    else if (!stack.claheJpegB64.isEmpty())
    {
        tryingFallback_ = true;
        submitAttempt(stack.claheJpegB64, QStringLiteral("clahe"));
    }
    else
    {
        LunarView failed;
        failed.error = QStringLiteral("No stacked image available to solve.");
        emit solveFinished(failed);
    }
}

void LunarAtlasClient::submitAttempt(const QByteArray& jpegB64, const QString& variant)
{
    emit solveStatusChanged(variant == QStringLiteral("natural")
        ? QStringLiteral("Querying SkySolver (stacked Moon)…")
        : QStringLiteral("Retrying SkySolver (enhanced earthshine)…"));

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
    const QByteArray body = reply->readAll();
    reply->deleteLater();
    if (!current)
        return;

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

    if (!tryingFallback_ && !strongSolve && !pendingStack_.claheJpegB64.isEmpty())
    {
        firstAttempt_ = result;
        tryingFallback_ = true;
        submitAttempt(pendingStack_.claheJpegB64, QStringLiteral("clahe"));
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
