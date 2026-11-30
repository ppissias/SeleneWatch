#pragma once

// Asynchronous HTTP client for SkySolver's Moon plate-solving endpoint
// (https://skysolver.app/api/v1/solve/moon). Submits a natural-stretch stacked
// JPEG first and optionally falls back to an enhanced earthshine (CLAHE) JPEG
// when the first attempt does not return a scale-consistent solved view.
// Owns its QNetworkAccessManager unless a test supplies one that outlives it.

#include "display/lunar_atlas.h"

#include <QtCore/QObject>
#include <QtCore/QPointer>
#include <QtCore/QString>
#include <QtCore/QUrl>

#include <optional>

class QNetworkAccessManager;
class QNetworkReply;

// Asynchronous SkySolver /api/v1/solve/moon client with natural-to-CLAHE fallback.
class LunarAtlasClient : public QObject
{
    Q_OBJECT

public:
    explicit LunarAtlasClient(QObject* parent = nullptr, QNetworkAccessManager* network = nullptr);
    ~LunarAtlasClient() override;

    // Starts an asynchronous Moon plate solve on stack. Cancels any in-flight
    // request first. Expected optics scale (optional) is used to decide whether
    // to fall back from natural stretch to CLAHE.
    void solve(const MoonSolveStack& stack, std::optional<double> arcsecPerPixel = std::nullopt);

    // Aborts any active network request without emitting solveFinished.
    void cancel();

    [[nodiscard]] bool isBusy() const { return activeReply_ != nullptr; }
    [[nodiscard]] static QUrl solveMoonUrl();

signals:
    void solveStatusChanged(const QString& status);
    void solveFinished(const LunarView& view);

private:
    void submitAttempt(const QByteArray& jpegB64, const QString& variant);
    void onReplyFinished(QNetworkReply* reply, const QString& variant);

    QNetworkAccessManager* network_{nullptr};
    QPointer<QNetworkReply> activeReply_;
    MoonSolveStack pendingStack_;
    std::optional<double> pendingArcsecPerPx_;
    LunarView firstAttempt_;
    bool tryingFallback_{false};
};
