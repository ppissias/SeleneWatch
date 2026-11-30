#include "display/lunar_atlas.h"
#include "ui/lunar_atlas_client.h"
#include "ui/lunar_atlas_panel.h"
#include "ui/mainwindow.h"
#include "ui/preview_widget.h"

#include <QtCore/QByteArray>
#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QSettings>
#include <QtCore/QTemporaryDir>
#include <QtCore/QTimer>
#include <QtGui/QImage>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtTest/QtTest>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QToolButton>

#include <cmath>
#include <vector>

namespace
{
FramePtr makeTexturedFrame(int w, int h, int shiftX, int shiftY, uint64_t index)
{
    auto f = std::make_shared<Frame>();
    f->width = w;
    f->height = h;
    f->format = PixelFormat::Mono8;
    f->significantBits = 8;
    f->frameIndex = index;
    f->data.resize(static_cast<size_t>(w) * h);
    for (int y = 0; y < h; ++y)
    {
        for (int x = 0; x < w; ++x)
        {
            const double gx = x - shiftX;
            const double gy = y - shiftY;
            // Synthetic lunar-like multi-scale crater rings so phase correlation locks crisply.
            const double d1 = std::hypot(gx - w * 0.35, gy - h * 0.42);
            const double d2 = std::hypot(gx - w * 0.68, gy - h * 0.58);
            const double d3 = std::hypot(gx - w * 0.50, gy - h * 0.28);
            double v = 70.0 + 25.0 * std::sin(gx * 0.05) * std::cos(gy * 0.04);
            if (std::abs(d1 - 24.0) < 4.0) v += 95.0;
            if (std::abs(d2 - 16.0) < 3.0) v += 80.0;
            if (std::abs(d3 - 10.0) < 2.5) v -= 45.0;
            f->data[static_cast<size_t>(y) * w + x] = static_cast<uint8_t>(std::clamp(std::llround(v), 0LL, 255LL));
        }
    }
    return f;
}

class FakeReply : public QNetworkReply
{
public:
    FakeReply(QByteArray body, int httpStatus, QObject* parent)
        : QNetworkReply(parent)
        , body_(std::move(body))
    {
        setOpenMode(QIODevice::ReadOnly);
        setAttribute(QNetworkRequest::HttpStatusCodeAttribute, httpStatus);
        QTimer::singleShot(0, this, [this] {
            setFinished(true);
            emit readyRead();
            emit finished();
        });
    }

    void abort() override {}
    qint64 bytesAvailable() const override { return body_.size() - pos_ + QIODevice::bytesAvailable(); }

protected:
    qint64 readData(char* data, qint64 maxSize) override
    {
        const qint64 n = std::min<qint64>(maxSize, body_.size() - pos_);
        if (n > 0)
        {
            std::memcpy(data, body_.constData() + pos_, static_cast<size_t>(n));
            pos_ += n;
        }
        return n;
    }

private:
    QByteArray body_;
    qint64 pos_{0};
};

class FakeSkySolverNetwork : public QNetworkAccessManager
{
public:
    explicit FakeSkySolverNetwork(std::vector<QByteArray> responses, QObject* parent = nullptr)
        : QNetworkAccessManager(parent)
        , responses_(std::move(responses))
    {
    }

    int requests{0};

protected:
    QNetworkReply* createRequest(Operation op, const QNetworkRequest& req, QIODevice* outgoingData) override
    {
        Q_UNUSED(op);
        Q_UNUSED(req);
        if (outgoingData)
            (void)outgoingData->readAll();
        const QByteArray resp = requests < static_cast<int>(responses_.size())
            ? responses_[static_cast<size_t>(requests)]
            : QByteArray("{\"solved\":false,\"error\":\"none\"}");
        ++requests;
        return new FakeReply(resp, 200, this);
    }

private:
    std::vector<QByteArray> responses_;
};

const QByteArray kSolvedMoonJson = R"JSON({
  "api_version": "1.0",
  "solved": true,
  "verdict": "verified",
  "path": "disk",
  "confidence": 0.5235,
  "runner_up": 0.0027,
  "view": {
    "cx": -95.171,
    "cy": 623.085,
    "R": 1151.474,
    "rho": 161.1446,
    "par": -1,
    "lon0": 6.1731,
    "lat0": -6.1155
  },
  "scale_km_px": 1.50885,
  "sun": {"lon": -22.6, "lat": 0.0, "score": 0.85, "terminator": true},
  "phase": {"angle_deg": 29.36, "fraction": 0.9358, "waxing": false, "name": "waning gibbous"},
  "frame": {"center": {"lon": 39.1188, "lat": -14.6303}}
})JSON";

const QByteArray kUnsolvedMoonJson = R"JSON({
  "api_version": "1.0",
  "solved": false,
  "verdict": "unsure",
  "path": "none",
  "confidence": 0.0,
  "runner_up": 0.0,
  "view": null,
  "error": "no Moon found"
})JSON";
} // namespace

class LunarAtlasTest : public QObject
{
    Q_OBJECT

private slots:
    void parseAndRoundTripOrthographicProjection()
    {
        // Rescaling from 540x640 solve image back to 1080x1280 native frame doubles cx/cy/R and halves km/px.
        const LunarView v = parseSkySolverMoonResponse(kSolvedMoonJson, 540, 640, 1080, 1280, "natural");
        QVERIFY(v.valid);
        QVERIFY(v.solved);
        QCOMPARE(v.verdict, QString("verified"));
        QCOMPARE(v.path, QString("disk"));
        QCOMPARE(v.parity, -1);
        QVERIFY(std::abs(v.radiusPx - 2302.948) < 0.05);
        QVERIFY(std::abs(v.scaleKmPerPx - 0.754425) < 0.001);
        QVERIFY(v.hasSun);
        QCOMPARE(v.phaseName, QString("waning gibbous"));

        // Native 1:1 solve round-trip with live drift shift (+12.5, -7.25).
        const LunarView native = parseSkySolverMoonResponse(kSolvedMoonJson, 1080, 1280, 1080, 1280, "clahe");
        const auto c = native.unproject(540.0 + 12.5, 640.0 - 7.25, 12.5, -7.25);
        QVERIFY(c.has_value());
        QVERIFY(std::abs(c->lonDeg - 39.15) < 0.15);
        QVERIFY(std::abs(c->latDeg - (-14.61)) < 0.15);

        const auto back = native.project(c->lonDeg, c->latDeg, 12.5, -7.25);
        QVERIFY(back.has_value());
        QVERIFY(std::hypot(back->x() - 552.5, back->y() - 632.75) < 1e-4);

        // A pixel well outside the lunar radius returns nullopt (sky).
        QVERIFY(!native.unproject(2500.0, 640.0).has_value());

        // Solar elevation at sub-solar point is +90 deg; 90 deg away is 0 deg.
        const auto subSolarEl = native.solarElevationDeg(-22.6, 0.0);
        QVERIFY(subSolarEl && std::abs(*subSolarEl - 90.0) < 0.05);
        const auto termEl = native.solarElevationDeg(67.4, 0.0);
        QVERIFY(termEl && std::abs(*termEl) < 0.05);

        // Scale consistency catches false close-up scale mismatches.
        QString note;
        QVERIFY(native.scaleConsistentWith(0.80, &note));
        QVERIFY(note.contains("consistent"));
        QVERIFY(!native.scaleConsistentWith(0.20, &note));
        QVERIFY(note.contains("MISMATCH"));
    }

    void catalogProjectionDeclutteringAndHitTesting()
    {
        QVERIFY(lunarCatalog().size() >= 150);
        const LunarView v = parseSkySolverMoonResponse(kSolvedMoonJson, 1080, 1280, 1080, 1280, "clahe");
        LunarAtlasFilter filter;
        const auto features = projectVisibleLunarFeatures(v, 1080, 1280, filter, 0.0, 0.0, 30);
        QVERIFY(!features.empty());
        // Langrenus (61.04E, -8.86N) and Theophilus (26.28E, -11.45N) lie inside this frame.
        int langrenusIdx = -1;
        for (int i = 0; i < static_cast<int>(features.size()); ++i)
            if (QString::fromUtf8(features[static_cast<size_t>(i)].feature->name) == "Langrenus")
                langrenusIdx = i;
        QVERIFY(langrenusIdx >= 0);
        const auto& lang = features[static_cast<size_t>(langrenusIdx)];
        QVERIFY(lang.radiusPx > 30.0);
        QVERIFY(lang.angularDiameterArcsec > 50.0);
        QCOMPARE(hitTestLunarFeature(features, lang.position + QPointF(4.0, -3.0)), langrenusIdx);

        // Disabling craters removes craters from the projected list.
        filter.showCraters = false;
        const auto noCraters = projectVisibleLunarFeatures(v, 1080, 1280, filter);
        for (const auto& f : noCraters)
            QVERIFY(f.feature->kind != LunarFeatureKind::Crater);
    }

    void stackerAndTrackerDetectSlewSettleAndLiveDrift()
    {
        LunarAtlasTracker tracker;
        auto t = std::chrono::steady_clock::now();

        // 1. Rapid slew (> 14 px/s) -> Moving.
        auto f0 = makeTexturedFrame(192, 160, 0, 0, 0);
        auto f1 = makeTexturedFrame(192, 160, 12, 0, 1);
        (void)tracker.onFrame(f0, t);
        t += std::chrono::milliseconds(150);
        const auto moving = tracker.onFrame(f1, t);
        QCOMPARE(moving.state, AtlasTrackState::Moving);
        QVERIFY(!moving.shouldAutoSolve);

        // 2. Steady frames over > 1.2 s -> Settling -> ReadyToSolve.
        AtlasTrackUpdate settled;
        FramePtr steadyRef = makeTexturedFrame(192, 160, 12, 0, 2);
        for (int i = 0; i < 10; ++i)
        {
            t += std::chrono::milliseconds(180);
            settled = tracker.onFrame(steadyRef, t);
        }
        QCOMPARE(settled.state, AtlasTrackState::ReadyToSolve);
        QVERIFY(settled.shouldAutoSolve);
        QVERIFY(tracker.bufferedFrames().size() >= 4);

        // 3. Build aligned stack from buffered frames -> both natural and CLAHE JPEGs populated.
        const MoonSolveStack stack = buildMoonSolveStack(tracker.bufferedFrames(), *steadyRef, false, 20);
        QCOMPARE(stack.width, 192);
        QCOMPARE(stack.height, 160);
        QVERIFY(!QByteArray::fromBase64(stack.naturalJpegB64).isEmpty());
        QVERIFY(!QByteArray::fromBase64(stack.claheJpegB64).isEmpty());

        // 4. Anchor to solved frame -> Locked, then track a (+6, -4) px live drift directly.
        tracker.anchorToSolvedFrame(steadyRef);
        QCOMPARE(tracker.state(), AtlasTrackState::Locked);
        t += std::chrono::milliseconds(500);
        auto drifted = makeTexturedFrame(192, 160, 12 + 6, -4, 20);
        const auto tracked = tracker.onFrame(drifted, t);
        QCOMPARE(tracked.state, AtlasTrackState::Locked);
        QVERIFY2(std::abs(tracked.driftDx - 6.0) < 0.8, qPrintable(QString("dx=%1").arg(tracked.driftDx)));
        QVERIFY2(std::abs(tracked.driftDy - (-4.0)) < 0.8, qPrintable(QString("dy=%1").arg(tracked.driftDy)));
    }

    void clientFallsBackFromNaturalToClaheAndPaintsOverlay()
    {
        FakeSkySolverNetwork net({kUnsolvedMoonJson, kSolvedMoonJson});
        LunarAtlasClient client(nullptr, &net);
        LunarView finishedView;
        int doneCount = 0;
        connect(&client, &LunarAtlasClient::solveFinished, this, [&](const LunarView& v) {
            finishedView = v;
            ++doneCount;
        });

        MoonSolveStack stack;
        stack.width = stack.nativeWidth = 1080;
        stack.height = stack.nativeHeight = 1280;
        stack.naturalJpegB64 = "ZmFrZQ==";
        stack.claheJpegB64 = "ZmFrZTI=";
        client.solve(stack, 0.80);

        QTRY_COMPARE_WITH_TIMEOUT(doneCount, 1, 3000);
        QCOMPARE(net.requests, 2);
        QVERIFY(finishedView.valid && finishedView.solved);
        QCOMPARE(finishedView.variant, QString("clahe"));

        // Offscreen UI smoke test: panel + PreviewWidget painting overlay with zero crashes.
        LunarAtlasPanel panel;
        panel.setStreamRunning(true);
        panel.setSolution(finishedView, 0.80);
        const auto features = projectVisibleLunarFeatures(finishedView, 1080, 1280, panel.filter());
        panel.setVisibleFeatures(features, 0);
        if (!features.empty())
            panel.setSelectedFeature(features.front());

        PreviewWidget preview;
        preview.resize(400, 320);
        preview.setImage(QImage(1080, 1280, QImage::Format_RGB32));
        LunarAtlasOverlay overlay;
        overlay.view = finishedView;
        overlay.filter = panel.filter();
        overlay.features = features;
        overlay.selectedIndex = 0;
        preview.setLunarAtlasOverlay(overlay);
        const QPixmap shot = preview.grab();
        QVERIFY(!shot.isNull());
    }

    // Opt-in end-to-end check driving the real MainWindow in Lunar Atlas mode against
    // local lunar recordings and live SkySolver HTTPS. Skipped in normal offline CTest.
    void liveRealLunarVideosWhenEnabled()
    {
        if (qEnvironmentVariable("SELENEWATCH_LIVE_ATLAS_VIDEOS") != "1")
            QSKIP("Set SELENEWATCH_LIVE_ATLAS_VIDEOS=1 to run live SkySolver video verification.");

        QCoreApplication::setOrganizationName("SeleneWatchTests");
        QCoreApplication::setApplicationName("SeleneWatchLiveAtlasTest");
        QSettings().clear();

        const QString outDir = qEnvironmentVariable("SELENEWATCH_LIVE_ATLAS_SHOT_DIR");
        const QList<QPair<QString, QString>> videos = {
            {"Moon_171311_ser", QStringLiteral(SELENEWATCH_SOURCE_DIR "/test_data/Moon_171311.ser")},
            {"Moon_221449_avi", QStringLiteral(SELENEWATCH_SOURCE_DIR "/test_data/Moon_221449.avi")},
            {"NELIOTA_moon_1", QStringLiteral(SELENEWATCH_SOURCE_DIR "/test_data/neliota/FDS_moon_1.avi")},
        };

        QTemporaryDir tempOut;
        MainWindow win(nullptr, tempOut.path());
        win.resize(1360, 860);
        win.show();
        QTest::qWait(100);

        auto* atlasBtn = win.findChild<QToolButton*>("workspaceAtlasButton");
        auto* startBtn = win.findChild<QPushButton*>("startButton");
        auto* stopBtn = win.findChild<QPushButton*>("stopButton");
        auto* identifyBtn = win.findChild<QPushButton*>("atlasIdentifyButton");
        auto* statusLbl = win.findChild<QLabel*>("atlasStatusLabel");
        auto* solutionLbl = win.findChild<QLabel*>("atlasSolutionLabel");
        QVERIFY(atlasBtn && startBtn && stopBtn && identifyBtn && statusLbl && solutionLbl);

        atlasBtn->click();
        QTest::qWait(100);

        for (const auto& [tag, path] : videos)
        {
            if (!QFileInfo::exists(path))
                continue;
            win.selectRecording(path);
            QTRY_VERIFY_WITH_TIMEOUT(startBtn->isEnabled(), 15000);
            startBtn->click();
            // Let a short burst of frames stream into LunarAtlasTracker.
            QTest::qWait(900);
            QTRY_VERIFY_WITH_TIMEOUT(identifyBtn->isEnabled(), 5000);
            identifyBtn->click();
            QTRY_VERIFY2_WITH_TIMEOUT(solutionLbl->text().contains("Center:"),
                qPrintable(tag + " -> status=" + statusLbl->text() + " solution=" + solutionLbl->text()), 25000);
            QTest::qWait(300);
            if (!outDir.isEmpty())
            {
                QDir().mkpath(outDir);
                win.grab().save(outDir + "/" + tag + "_lunar_atlas.png");
            }
            qInfo().noquote() << "[LIVE ATLAS]" << tag << "=>" << statusLbl->text() << "|" << solutionLbl->text().replace('\n', " ; ");
            if (stopBtn->isEnabled())
                stopBtn->click();
            else if (auto* clearBtn = win.findChild<QPushButton*>("atlasClearButton"))
                clearBtn->click();
            QTest::qWait(200);
        }
    }
};

QTEST_MAIN(LunarAtlasTest)
#include "lunar_atlas_tests.moc"
