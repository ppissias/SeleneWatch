#include "display/local_lunar_solver.h"
#include "display/lunar_atlas.h"
#include "recording/event_writer.h"
#include "recording/flash_photometry.h"
#include "recording/recording_reader.h"
#include "recording/ser_writer.h"
#include "timelapse/fits_io.h"
#include "ui/lunar_atlas_client.h"
#include "ui/lunar_atlas_panel.h"
#include "ui/mainwindow.h"
#include "ui/preview_widget.h"

#include <QtCore/QByteArray>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QMimeData>
#include <QtCore/QSettings>
#include <QtCore/QTemporaryDir>
#include <QtCore/QTimer>
#include <QtGui/QDragEnterEvent>
#include <QtGui/QDropEvent>
#include <QtGui/QImage>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtTest/QtTest>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QFileDialog>
#include <QtWidgets/QLabel>
#include <QtWidgets/QListWidget>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QSpinBox>
#include <QtWidgets/QToolButton>

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

#include <random>
#include <cmath>
#include <vector>

namespace
{
void dropAtlasImage(PreviewWidget* preview, const QString& path)
{
    QMimeData mime;
    mime.setUrls({QUrl::fromLocalFile(path)});
    QDragEnterEvent enter(QPointF(10, 10), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(preview, &enter);
    QVERIFY(enter.isAccepted());
    QDropEvent event(QPointF(10, 10), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(preview, &event);
    QVERIFY(event.isAccepted());
}

FramePtr makeTexturedFrame(int w, int h, double shiftX, double shiftY, uint64_t index,
    std::chrono::system_clock::time_point ts = std::chrono::system_clock::now())
{
    auto f = std::make_shared<Frame>();
    f->width = w;
    f->height = h;
    f->format = PixelFormat::Mono8;
    f->significantBits = 8;
    f->frameIndex = index;
    f->timestamp = ts;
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
    FakeReply(QByteArray body, int httpStatus, QObject* parent, QByteArray retryAfter = {})
        : QNetworkReply(parent)
        , body_(std::move(body))
    {
        setOpenMode(QIODevice::ReadOnly);
        setAttribute(QNetworkRequest::HttpStatusCodeAttribute, httpStatus);
        if (!retryAfter.isEmpty())
            setRawHeader("Retry-After", retryAfter);
        if (httpStatus >= 400)
            setError(QNetworkReply::ProtocolFailure, QString("HTTP %1").arg(httpStatus));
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
    struct Response
    {
        QByteArray body;
        int status{200};
        QByteArray retryAfter;
    };

    explicit FakeSkySolverNetwork(std::vector<QByteArray> responses, QObject* parent = nullptr)
        : QNetworkAccessManager(parent)
    {
        for (auto& b : responses)
            responses_.push_back({std::move(b), 200, {}});
    }

    explicit FakeSkySolverNetwork(std::vector<Response> responses, QObject* parent = nullptr)
        : QNetworkAccessManager(parent)
        , responses_(std::move(responses))
    {
    }

    int requests{0};
    QString lastUserAgent;
    std::vector<QByteArray> requestBodies;

protected:
    QNetworkReply* createRequest(Operation op, const QNetworkRequest& req, QIODevice* outgoingData) override
    {
        Q_UNUSED(op);
        lastUserAgent = req.header(QNetworkRequest::UserAgentHeader).toString();
        if (outgoingData)
            requestBodies.push_back(outgoingData->readAll());
        const Response resp = requests < static_cast<int>(responses_.size())
            ? responses_[static_cast<size_t>(requests)]
            : Response{QByteArray("{\"solved\":false,\"error\":\"none\"}"), 200, {}};
        ++requests;
        return new FakeReply(resp.body, resp.status, this, resp.retryAfter);
    }

private:
    std::vector<Response> responses_;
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
    void referenceMapsLoadFromUnicodePaths()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QDir source(defaultLunarMapDirectory());
        const QDir copy(tmp.filePath(QStringLiteral("Σελήνη-月")));
        QVERIFY(QDir().mkpath(copy.path()));
        QString error;
        LocalLunarSolver solver;
        QVERIFY(!solver.loadMaps(copy.path(), &error));
        for (const QString& name : {QString("lunar_albedo.jpg"), QString("lunar_dem.png")})
            QVERIFY(QFile::copy(source.filePath(name), copy.filePath(name)));
        QVERIFY2(solver.loadMaps(copy.path(), &error), qPrintable(error));
        QVERIFY(solver.isReady());
        LocalLunarSolver corrupt;
        QFile dem(copy.filePath("lunar_dem.png"));
        QVERIFY(dem.open(QIODevice::WriteOnly | QIODevice::Truncate));
        dem.write("invalid");
        dem.close();
        QVERIFY(!corrupt.loadMaps(copy.path(), &error));
    }

    void stillImageOpensSolvesAndYieldsToPreview()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const auto utc = std::chrono::system_clock::time_point{
            std::chrono::milliseconds{QDateTime::fromString("2018-07-27T20:14:49Z", Qt::ISODate).toMSecsSinceEpoch()}};
        LocalLunarSolver solver;
        const QByteArray jpeg = QByteArray::fromBase64(
            solver.renderSyntheticMoonJpeg(computeLunarEphemeris(utc), 220.0, 640, 640, false, 15.0, 1));
        QVERIFY(!jpeg.isEmpty());
        const QImage moon = QImage::fromData(jpeg);
        QImage large = moon.scaled(2560, 2560, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
            .convertToFormat(QImage::Format_Grayscale16);
        large.setText("DATE-OBS", "2018-07-27T23:14:49+03:00");
        const QString png = tmp.filePath("dated.png");
        const QString jpg = tmp.filePath("undated.jpg");
        const QString bad = tmp.filePath("invalid.png");
        QVERIFY(large.save(png));
        QVERIFY(moon.save(jpg));
        QFile badFile(bad);
        QVERIFY(badFile.open(QIODevice::WriteOnly));
        QVERIFY(badFile.write("invalid image") > 0);
        badFile.close();

        const MoonSolveStack stack = buildMoonSolveImage(large);
        QCOMPARE(stack.stackedFrames, 1);
        QCOMPARE(QSize(stack.width, stack.height), QSize(1280, 1280));
        QCOMPARE(QSize(stack.nativeWidth, stack.nativeHeight), large.size());

        QCoreApplication::setOrganizationName("SeleneWatchTests");
        QCoreApplication::setApplicationName("SeleneWatchStillAtlasTest");
        QSettings().clear();
        QSettings().setValue("testing/tools", true);
        // Deliberately configure a wrong Site optics scale (0.10″/px vs ~1.1″/px
        // on the 2560 px synthetic full disk): Design-7 treats Site as a hint only
        // for still images so blind search must still recover without mismatch warning.
        QSettings().setValue("site/focalLength", 4000.0);
        QSettings().setValue("site/pixelSize", 2.0);
        MainWindow win(nullptr, tmp.path());
        auto* atlas = win.findChild<QToolButton*>("workspaceAtlasButton");
        auto* preview = win.findChild<PreviewWidget*>("previewWidget");
        auto* open = win.findChild<QPushButton*>("toolbarAtlasOpenImageButton");
        auto* identify = win.findChild<QPushButton*>("toolbarAtlasIdentifyButton");
        auto* source = win.findChild<QComboBox*>("sourceComboBox");
        auto* start = win.findChild<QPushButton*>("startButton");
        auto* stop = win.findChild<QPushButton*>("stopButton");
        auto* status = win.findChild<QLabel*>("atlasStatusLabel");
        auto* solution = win.findChild<QLabel*>("atlasSolutionLabel");
        auto* features = win.findChild<QListWidget*>("atlasFeatureList");
        QVERIFY(atlas && preview && open && identify && source && start && stop && status && solution && features);
        QVERIFY(open->isHidden());
        atlas->click();
        QVERIFY(preview->acceptDrops());
        QVERIFY(!open->isHidden());
        QVERIFY(!identify->isEnabled());

        QTimer::singleShot(0, &win, [&] {
            if (auto* dialog = qobject_cast<QFileDialog*>(QApplication::activeModalWidget()))
            {
                dialog->selectFile(png);
                QMetaObject::invokeMethod(dialog, "accept");
            }
        });
        open->click();
        QTRY_COMPARE_WITH_TIMEOUT(preview->image().size(), large.size(), 5000);
        QCOMPARE(preview->image().format(), QImage::Format_Grayscale16);
        QVERIFY(identify->isEnabled());
        identify->click();
        QTRY_VERIFY2_WITH_TIMEOUT(status->text() == "Image solved", qPrintable(solution->text()), 25000);
        QVERIFY(solution->text().contains("Center:"));
        QVERIFY(!solution->text().contains("no UTC"));
        QVERIFY(features->count() > 0);

        dropAtlasImage(preview, bad);
        QTRY_COMPARE_WITH_TIMEOUT(status->text(), QString("Could not open image"), 5000);
        QCOMPARE(preview->image().size(), large.size());
        QVERIFY(solution->text().contains("Center:"));

        identify->click();
        dropAtlasImage(preview, jpg);
        QTRY_COMPARE_WITH_TIMEOUT(preview->image().size(), moon.size(), 5000);
        QCOMPARE(status->text(), QString("Image ready"));
        QVERIFY(solution->text().isEmpty());
        QVERIFY(identify->isEnabled());

        const int synthetic = source->findData("synthetic");
        QVERIFY(synthetic >= 0);
        source->setCurrentIndex(synthetic);
        QVERIFY(start->isEnabled());
        identify->click();
        start->click();
        QTRY_VERIFY_WITH_TIMEOUT(!preview->image().isNull() && preview->image().size() != moon.size(), 5000);
        QVERIFY(open->isHidden());
        QVERIFY(!preview->acceptDrops());
        QVERIFY(solution->text().isEmpty());
        stop->click();
        QVERIFY(preview->image().isNull());
        QVERIFY(preview->acceptDrops());
    }

    void tiffAndFitsOpenAtNativeSizeAndSolve()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const auto utc = std::chrono::system_clock::time_point{
            std::chrono::milliseconds{QDateTime::fromString("2018-07-27T20:14:49Z", Qt::ISODate).toMSecsSinceEpoch()}};
        LocalLunarSolver solver;
        const QByteArray jpeg = QByteArray::fromBase64(
            solver.renderSyntheticMoonJpeg(computeLunarEphemeris(utc), 220.0, 640, 640, false, 15.0, 1));
        QVERIFY(!jpeg.isEmpty());
        const QImage moon = QImage::fromData(jpeg).convertToFormat(QImage::Format_Grayscale8);
        const QImage deep = moon.convertToFormat(QImage::Format_Grayscale16);
        const QString tiffPath = tmp.filePath("Moon–16.tiff");
        const QString multiPath = tmp.filePath("pages.tif");
        const QString fitsPath = tmp.filePath("Moon–float.fts");

        cv::Mat plane(deep.height(), deep.width(), CV_16UC1, const_cast<uchar*>(deep.constBits()),
            static_cast<size_t>(deep.bytesPerLine()));
        std::vector<uchar> encoded;
        QVERIFY(cv::imencode(".tiff", plane, encoded));
        const auto saveTiff = [&](const QString& path) {
            QFile file(path);
            return file.open(QIODevice::WriteOnly)
                && file.write(reinterpret_cast<const char*>(encoded.data()), encoded.size()) == qint64(encoded.size());
        };
        QVERIFY(saveTiff(tiffPath));
        QVERIFY(cv::imencodemulti(".tiff", std::vector<cv::Mat>{plane, plane}, encoded));
        QVERIFY(saveTiff(multiPath));

        FitsImage image;
        image.width = moon.width();
        image.height = moon.height();
        image.meta.dateAvg = utc;
        image.meta.dateObs = utc - std::chrono::minutes(1);
        for (int y = 0; y < moon.height(); ++y)
        {
            const uchar* row = moon.constScanLine(y);
            for (int x = 0; x < moon.width(); ++x)
                image.pixels.push_back(-10000.0f + 300.0f * row[x]);
        }
        QString error;
        QVERIFY2(writeFitsFloat(fitsPath, image, error), qPrintable(error));
        FitsImage readback;
        std::optional<std::chrono::system_clock::time_point> capturedAt;
        QVERIFY2(readFitsStill(fitsPath, readback, capturedAt, error), qPrintable(error));
        QVERIFY(readback.pixels == image.pixels);
        QVERIFY(capturedAt.has_value());
        QVERIFY(*capturedAt == utc);

        QCoreApplication::setOrganizationName("SeleneWatchTests");
        QCoreApplication::setApplicationName("SeleneWatchAtlasAdditionalFormatsTest");
        QSettings().clear();
        MainWindow win(nullptr, tmp.path());
        auto* atlas = win.findChild<QToolButton*>("workspaceAtlasButton");
        auto* preview = win.findChild<PreviewWidget*>("previewWidget");
        auto* identify = win.findChild<QPushButton*>("toolbarAtlasIdentifyButton");
        auto* status = win.findChild<QLabel*>("atlasStatusLabel");
        auto* solution = win.findChild<QLabel*>("atlasSolutionLabel");
        QVERIFY(atlas && preview && identify && status && solution);
        atlas->click();

        dropAtlasImage(preview, tiffPath);
        QTRY_COMPARE_WITH_TIMEOUT(status->text(), QString("Image ready"), 5000);
        QCOMPARE(preview->image(), deep);
        QVERIFY(identify->isEnabled());
        identify->click();
        QTRY_VERIFY2_WITH_TIMEOUT(status->text() == "Image solved", qPrintable(solution->text()), 25000);
        QVERIFY(solution->text().contains("estimated (no UTC)"));

        dropAtlasImage(preview, multiPath);
        QTRY_COMPARE_WITH_TIMEOUT(status->text(), QString("Could not open image"), 5000);
        QCOMPARE(preview->image(), deep);
        QVERIFY(solution->text().contains("Center:"));

        dropAtlasImage(preview, fitsPath);
        QTRY_COMPARE_WITH_TIMEOUT(status->text(), QString("Image ready"), 5000);
        QCOMPARE(preview->image().size(), moon.size());
        QCOMPARE(preview->image().format(), QImage::Format_Grayscale16);
        QVERIFY(solution->text().isEmpty());
        identify->click();
        QTRY_VERIFY2_WITH_TIMEOUT(status->text() == "Image solved", qPrintable(solution->text()), 25000);
        QVERIFY(solution->text().contains("Center:"));
        QVERIFY(!solution->text().contains("no UTC"));
    }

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

        // 1. Sustained rapid slew (3 moving samples) -> Moving, canIdentify false.
        auto f0 = makeTexturedFrame(192, 160, 0, 0, 0);
        auto f1 = makeTexturedFrame(192, 160, 14, 0, 1);
        auto f2 = makeTexturedFrame(192, 160, 28, 0, 2);
        auto f3 = makeTexturedFrame(192, 160, 42, 0, 3);
        (void)tracker.onFrame(f0, t);
        t += std::chrono::milliseconds(150);
        (void)tracker.onFrame(f1, t);
        t += std::chrono::milliseconds(150);
        (void)tracker.onFrame(f2, t);
        t += std::chrono::milliseconds(150);
        const auto moving = tracker.onFrame(f3, t);
        QCOMPARE(moving.state, AtlasTrackState::Moving);
        QVERIFY(!moving.canIdentify);
        QVERIFY(!moving.shouldAutoSolve);

        // 2. Steady frames over 2.5 s -> Settling (with steadySeconds progress) -> ReadyToSolve.
        //    Manual canIdentify enables once 4 steady frames are buffered while shouldAutoSolve
        //    waits for kSettleDurationSec. A brief seeing wobble midway must NOT reset the countdown.
        AtlasTrackUpdate settled;
        FramePtr steadyRef = makeTexturedFrame(192, 160, 42, 0, 4);
        FramePtr wobble = makeTexturedFrame(192, 160, 42 + 6, -4, 5);
        for (int i = 0; i < 24; ++i)
        {
            t += std::chrono::milliseconds(140);
            const FramePtr& cur = (i == 10) ? wobble : steadyRef;
            settled = tracker.onFrame(cur, t);
            if (i == 1)
            {
                QCOMPARE(settled.state, AtlasTrackState::Settling);
                QVERIFY(!settled.canIdentify);
                QVERIFY(!settled.shouldAutoSolve);
            }
            if (i == 8)
            {
                QCOMPARE(settled.state, AtlasTrackState::Settling);
                QVERIFY(settled.canIdentify);
                QVERIFY(!settled.shouldAutoSolve);
                QVERIFY(settled.steadySeconds >= 0.8 && settled.steadySeconds < LunarAtlasTracker::kSettleDurationSec);
            }
        }
        QCOMPARE(settled.state, AtlasTrackState::ReadyToSolve);
        QVERIFY(settled.canIdentify);
        QVERIFY(settled.shouldAutoSolve);
        QVERIFY(tracker.bufferedFrames().size() >= 4);

        // 3. Build aligned stack from buffered frames -> both natural and CLAHE JPEGs populated,
        //    even at 192x160 (an exact optimal DFT size where in-place phaseCorrelate would corrupt).
        const MoonSolveStack stack = buildMoonSolveStack(tracker.bufferedFrames(), *steadyRef, false, 20);
        QCOMPARE(stack.width, 192);
        QCOMPARE(stack.height, 160);
        QVERIFY(!QByteArray::fromBase64(stack.naturalJpegB64).isEmpty());
        QVERIFY(!QByteArray::fromBase64(stack.claheJpegB64).isEmpty());

        // 4. Anchor to solved frame (matched against drifted live frame) -> Locked with immediate live drift.
        auto drifted = makeTexturedFrame(192, 160, 42 + 6, -4, 20);
        const AtlasAnchorMatch liveMatch = tracker.anchorToSolvedFrame(steadyRef, drifted);
        QVERIFY(liveMatch.matched);
        QCOMPARE(tracker.state(), AtlasTrackState::Locked);
        QVERIFY2(std::abs(liveMatch.driftDx - 6.0) < 0.8, qPrintable(QString("dx=%1").arg(liveMatch.driftDx)));
        QVERIFY2(std::abs(liveMatch.driftDy - (-4.0)) < 0.8, qPrintable(QString("dy=%1").arg(liveMatch.driftDy)));

        // 5. Repeatedly compare at optimal DFT size (384x288 via 1280x960, or 192x160 directly):
        //    reference must stay immutable and correlation must remain high over 100 comparisons.
        AtlasTrackUpdate tracked;
        for (int i = 0; i < 100; ++i)
        {
            t += std::chrono::milliseconds(140);
            tracked = tracker.onFrame(drifted, t);
            QCOMPARE(tracked.state, AtlasTrackState::Locked);
            QVERIFY(tracked.overlayVisible);
            QVERIFY2(tracked.correlation > 0.70, qPrintable(QString("iter %1 corr=%2").arg(i).arg(tracked.correlation)));
            QVERIFY2(std::abs(tracked.driftDx - 6.0) < 0.8, qPrintable(QString("dx=%1").arg(tracked.driftDx)));
            QVERIFY2(std::abs(tracked.driftDy - (-4.0)) < 0.8, qPrintable(QString("dy=%1").arg(tracked.driftDy)));
        }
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
        QVERIFY(net.lastUserAgent.startsWith("SeleneWatch/"));
        QVERIFY(finishedView.valid && finishedView.solved);
        QCOMPARE(finishedView.variant, QString("clahe"));

        // Verify preferEarthshineFlat sends flatJpegB64 first, then falls back to claheJpegB64.
        FakeSkySolverNetwork flatNet({kUnsolvedMoonJson, kSolvedMoonJson});
        LunarAtlasClient flatClient(nullptr, &flatNet);
        LunarView flatView;
        int flatDone = 0;
        connect(&flatClient, &LunarAtlasClient::solveFinished, this, [&](const LunarView& v) {
            flatView = v;
            ++flatDone;
        });
        MoonSolveStack flatStack;
        flatStack.width = flatStack.nativeWidth = 1080;
        flatStack.height = flatStack.nativeHeight = 1280;
        flatStack.naturalJpegB64 = "TkFUVVJBTA==";
        flatStack.claheJpegB64 = "Q0xBSEU=";
        flatStack.flatJpegB64 = "RkxBVA==";
        flatClient.solve(flatStack, std::nullopt, /*preferEarthshineFlat=*/true);
        QTRY_COMPARE_WITH_TIMEOUT(flatDone, 1, 3000);
        QCOMPARE(flatNet.requests, 2);
        QVERIFY(flatNet.requestBodies.size() == 2);
        QVERIFY(flatNet.requestBodies[0].contains("RkxBVA=="));
        QVERIFY(flatNet.requestBodies[1].contains("Q0xBSEU="));
        QVERIFY(flatView.valid && flatView.solved);
        QCOMPARE(flatView.variant, QString("clahe"));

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

    void recordingWriterExportsOverlayPngTextAndJson()
    {
        const LunarView view = parseSkySolverMoonResponse(kSolvedMoonJson, 1080, 1280, 1080, 1280, "clahe");
        QVERIFY(view.valid);

        QImage base(1080, 1280, QImage::Format_RGB32);
        base.fill(QColor(22, 24, 28));

        LunarAtlasFilter filter;
        filter.showMaria = false; // PNG honors UI filter while txt/json still catalog every feature in frame.
        LunarAtlasRecordingSnapshot snap;
        snap.baseImage = base;
        snap.overlay.view = view;
        snap.overlay.shiftDx = 2.5;
        snap.overlay.shiftDy = -1.5;
        snap.overlay.filter = filter;
        snap.overlay.features = projectVisibleLunarFeatures(view, base.width(), base.height(), filter, 2.5, -1.5, 30);
        snap.arcsecPerPixel = 0.80;
        snap.capturedAt = std::chrono::system_clock::now();

        // Direct render helper check.
        const QImage rendered = renderLunarAtlasOverlayImage(base, snap.overlay, "SeleneWatch test caption");
        QVERIFY(!rendered.isNull());
        QCOMPARE(rendered.width(), base.width());
        QVERIFY(rendered.height() > base.height()); // Caption footer added below frame without obscuring image pixels.
        QVERIFY(rendered.copy(0, 0, base.width(), base.height()) != base);

        // RecordingWriter exports lunar_atlas_overlay.png, lunar_atlas.txt, and lunar_atlas.json beside recording.ser.
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        RecordingWriter::Status endedStatus;
        RecordingWriter writer([&](const RecordingWriter::Status& st) { endedStatus = st; });

        RecordingWriter::Start start;
        start.folder = temp.path();
        start.stream.camera = "TestCamera";
        start.sessionMode = "preview";
        start.startedBy = "the observer";
        start.queueBytes = 32 * 1024 * 1024;
        start.lunarAtlas = snap;

        const auto t0 = std::chrono::system_clock::now();
        auto f0 = makeTexturedFrame(192, 160, 0, 0, 1, t0);
        auto f1 = makeTexturedFrame(192, 160, 0, 0, 2, t0 + std::chrono::milliseconds(33));

        QVERIFY(writer.start(start, f0));
        QVERIFY(writer.push(f1));
        QVERIFY(writer.stop("stopped by the observer"));
        writer.waitIdle();

        QVERIFY(endedStatus.lunarAtlasSaved);
        QVERIFY(!endedStatus.name.isEmpty());
        const QDir recDir(QDir(temp.path()).filePath(endedStatus.name));
        QVERIFY(QFileInfo::exists(recDir.filePath("recording.ser")));
        QVERIFY(QFileInfo::exists(recDir.filePath("recording.txt")));
        QVERIFY(QFileInfo::exists(recDir.filePath("lunar_atlas_overlay.png")));
        QVERIFY(QFileInfo::exists(recDir.filePath("lunar_atlas.txt")));
        QVERIFY(QFileInfo::exists(recDir.filePath("lunar_atlas.json")));

        // Verify PNG loads cleanly.
        const QImage savedPng(recDir.filePath("lunar_atlas_overlay.png"));
        QVERIFY(!savedPng.isNull());
        QCOMPARE(savedPng.width(), base.width());
        QVERIFY(savedPng.height() > base.height());

        // Verify recording.txt references the atlas files and completed cleanly.
        QFile recNote(recDir.filePath("recording.txt"));
        QVERIFY(recNote.open(QIODevice::ReadOnly));
        const QString recNoteText = QString::fromUtf8(recNote.readAll());
        QVERIFY(recNoteText.contains("lunar_atlas_files: lunar_atlas_overlay.png, lunar_atlas.txt, lunar_atlas.json"));
        QVERIFY(recNoteText.contains("complete: yes"));

        // Verify lunar_atlas.txt header and catalog rows (including features hidden on PNG filter like maria).
        QFile txtFile(recDir.filePath("lunar_atlas.txt"));
        QVERIFY(txtFile.open(QIODevice::ReadOnly));
        const QString txt = QString::fromUtf8(txtFile.readAll());
        QVERIFY(txt.contains("software: SeleneWatch "));
        QVERIFY(txt.contains("solver: SkySolver"));
        QVERIFY(txt.contains("Langrenus"));
        QVERIFY(txt.contains("Theophilus"));
        QVERIFY(txt.contains("Mare Fecunditatis"));
        QVERIFY(txt.contains("features_in_frame:"));

        // Verify lunar_atlas.json parses cleanly with solution geometry and feature entries.
        QFile jsonFile(recDir.filePath("lunar_atlas.json"));
        QVERIFY(jsonFile.open(QIODevice::ReadOnly));
        QJsonParseError parseErr{};
        const QJsonDocument doc = QJsonDocument::fromJson(jsonFile.readAll(), &parseErr);
        QCOMPARE(parseErr.error, QJsonParseError::NoError);
        QVERIFY(doc.isObject());
        const QJsonObject root = doc.object();
        QVERIFY(root.value("software").toString().startsWith("SeleneWatch "));
        QCOMPARE(root.value("frame_size").toObject().value("width").toInt(), 1080);
        QVERIFY(root.value("solution").toObject().value("scale_km_per_px").toDouble() > 1.0);
        const QJsonArray arr = root.value("features").toArray();
        QVERIFY(arr.size() >= 10);
        bool sawLangrenus = false;
        bool sawMareUnlabeled = false;
        for (const QJsonValue& v : arr)
        {
            const QJsonObject o = v.toObject();
            if (o.value("name").toString() == "Langrenus")
            {
                sawLangrenus = true;
                QVERIFY(o.value("diameter_km").toDouble() > 100.0);
                QVERIFY(o.value("frame_x").toDouble() > 0.0);
            }
            if (o.value("kind").toString() == lunarFeatureKindName(LunarFeatureKind::Mare))
                sawMareUnlabeled = sawMareUnlabeled || !o.value("labeled_on_png").toBool();
        }
        QVERIFY(sawLangrenus);
        QVERIFY(sawMareUnlabeled);

        // Recording without a Lunar Atlas snapshot must not create any lunar_atlas* files.
        RecordingWriter::Status plainStatus;
        RecordingWriter plainWriter([&](const RecordingWriter::Status& st) { plainStatus = st; });
        start.lunarAtlas.reset();
        auto fPlain = makeTexturedFrame(192, 160, 0, 0, 3, t0 + std::chrono::seconds(2));
        QVERIFY(plainWriter.start(start, fPlain));
        QVERIFY(plainWriter.stop("stopped by the observer"));
        plainWriter.waitIdle();
        QVERIFY(!plainStatus.lunarAtlasSaved);
        const QDir plainDir(QDir(temp.path()).filePath(plainStatus.name));
        QVERIFY(!QFileInfo::exists(plainDir.filePath("lunar_atlas_overlay.png")));
        QVERIFY(!QFileInfo::exists(plainDir.filePath("lunar_atlas.txt")));
        QVERIFY(!QFileInfo::exists(plainDir.filePath("lunar_atlas.json")));

        // Mid-recording solve attachment via setLunarAtlas() also exports cleanly on finish.
        RecordingWriter::Status lateStatus;
        RecordingWriter lateWriter([&](const RecordingWriter::Status& st) { lateStatus = st; });
        start.lunarAtlas.reset();
        auto fLate0 = makeTexturedFrame(192, 160, 0, 0, 4, t0 + std::chrono::seconds(4));
        auto fLate1 = makeTexturedFrame(192, 160, 0, 0, 5, t0 + std::chrono::seconds(4) + std::chrono::milliseconds(33));
        QVERIFY(lateWriter.start(start, fLate0));
        lateWriter.setLunarAtlas(snap);
        QVERIFY(lateWriter.push(fLate1));
        QVERIFY(lateWriter.stop("stopped by the observer"));
        lateWriter.waitIdle();
        QVERIFY(lateStatus.lunarAtlasSaved);
        const QDir lateDir(QDir(temp.path()).filePath(lateStatus.name));
        QVERIFY(QFileInfo::exists(lateDir.filePath("lunar_atlas_overlay.png")));
        QVERIFY(QFileInfo::exists(lateDir.filePath("lunar_atlas.txt")));
        QVERIFY(QFileInfo::exists(lateDir.filePath("lunar_atlas.json")));

        // Verify the LunarAtlasPanel options default cleanly and toggle/persist.
        QCoreApplication::setOrganizationName("SeleneWatchTests");
        QCoreApplication::setApplicationName("SeleneWatchLunarAtlasPanelOptTest");
        QSettings().clear();
        LunarAtlasPanel panel;
        QVERIFY(panel.saveWithRecording());
        panel.setSaveWithRecording(false);
        QVERIFY(!panel.saveWithRecording());
        QCOMPARE(panel.solverMode(), LunarAtlasSolverMode::LocalOffline);
        panel.setSolverMode(LunarAtlasSolverMode::LocalWithSkySolverFallback);
        QCOMPARE(panel.solverMode(), LunarAtlasSolverMode::LocalWithSkySolverFallback);
        LunarAtlasPanel reloadedPanel;
        QCOMPARE(reloadedPanel.solverMode(), LunarAtlasSolverMode::LocalWithSkySolverFallback);

        // Moving during a recording cancels the Lunar Atlas export (and blocks later re-attach).
        RecordingWriter::Status movedStatus;
        RecordingWriter movedWriter([&](const RecordingWriter::Status& st) { movedStatus = st; });
        start.lunarAtlas = snap;
        auto fMove0 = makeTexturedFrame(192, 160, 0, 0, 6, t0 + std::chrono::seconds(6));
        auto fMove1 = makeTexturedFrame(192, 160, 0, 0, 7, t0 + std::chrono::seconds(6) + std::chrono::milliseconds(33));
        QVERIFY(movedWriter.start(start, fMove0));
        movedWriter.clearLunarAtlas("telescope moved during recording");
        movedWriter.setLunarAtlas(snap); // Must stay ignored once invalidated.
        QVERIFY(movedWriter.push(fMove1));
        QVERIFY(movedWriter.stop("stopped by the observer"));
        movedWriter.waitIdle();
        QVERIFY(!movedStatus.lunarAtlasSaved);
        QCOMPARE(QString::fromStdString(movedStatus.lunarAtlasSkipReason),
            QString("telescope moved during recording"));
        const QDir movedDir(QDir(temp.path()).filePath(movedStatus.name));
        QVERIFY(!QFileInfo::exists(movedDir.filePath("lunar_atlas_overlay.png")));
        QVERIFY(!QFileInfo::exists(movedDir.filePath("lunar_atlas.txt")));
        QVERIFY(!QFileInfo::exists(movedDir.filePath("lunar_atlas.json")));
        QFile movedNote(movedDir.filePath("recording.txt"));
        QVERIFY(movedNote.open(QIODevice::ReadOnly));
        const QString movedNoteText = QString::fromUtf8(movedNote.readAll());
        QVERIFY(movedNoteText.contains("lunar_atlas_export: skipped (telescope moved during recording)"));
        QVERIFY(movedNoteText.contains("complete: yes"));
    }

    void trackerReacquiresAnchorAndLimitsAutoSolveRetries()
    {
        LunarAtlasTracker tracker;
        auto t = std::chrono::steady_clock::now();

        // 1. Settle on a static scene for kSettleDurationSec (2.5 s) -> ReadyToSolve with shouldAutoSolve == true.
        FramePtr steady = makeTexturedFrame(384, 288, 0, 0, 1);
        AtlasTrackUpdate upd;
        for (int i = 0; i < 24; ++i)
        {
            t += std::chrono::milliseconds(140);
            upd = tracker.onFrame(steady, t);
        }
        QCOMPARE(upd.state, AtlasTrackState::ReadyToSolve);
        QVERIFY(upd.canIdentify);
        QVERIFY(upd.shouldAutoSolve);

        // 2. After one auto-solve attempt (e.g. failed on clouds), do NOT retry the same static view.
        tracker.markAutoSolveAttempted();
        t += std::chrono::milliseconds(150);
        upd = tracker.onFrame(steady, t);
        QCOMPARE(upd.state, AtlasTrackState::ReadyToSolve);
        QVERIFY(!upd.shouldAutoSolve);

        // 3. A real slew (kConfirmMotionSamples moving samples) resets the single-attempt guard and settles again.
        for (int s = 1; s <= 4; ++s)
        {
            t += std::chrono::milliseconds(140);
            upd = tracker.onFrame(makeTexturedFrame(384, 288, s * 22, 0, 10 + s), t);
        }
        QCOMPARE(upd.state, AtlasTrackState::Moving);
        QVERIFY(!upd.canIdentify);

        FramePtr slewed = makeTexturedFrame(384, 288, 88, 0, 20);
        for (int i = 0; i < 24; ++i)
        {
            t += std::chrono::milliseconds(140);
            upd = tracker.onFrame(slewed, t);
        }
        QCOMPARE(upd.state, AtlasTrackState::ReadyToSolve);
        QVERIFY(upd.canIdentify);
        QVERIFY(upd.shouldAutoSolve);

        // 4. Anchor to solved frame: small seeing jump stays Locked without flicker!
        QVERIFY(tracker.anchorToSolvedFrame(slewed).matched);
        QCOMPARE(tracker.state(), AtlasTrackState::Locked);
        t += std::chrono::milliseconds(140);
        auto seeingJump = makeTexturedFrame(384, 288, 88 + 12, -8, 21);
        upd = tracker.onFrame(seeingJump, t);
        QCOMPARE(upd.state, AtlasTrackState::Locked);
        QVERIFY(upd.overlayVisible);
        QVERIFY(std::abs(upd.driftDx - 12.0) < 1.0);

        // 5. Sustained loss of match (e.g. passing cloud: uniform dark frames) hides stale overlay,
        //    then returning to the original field restores Locked automatically with zero re-solve.
        auto cloud = std::make_shared<Frame>();
        cloud->width = 384;
        cloud->height = 288;
        cloud->format = PixelFormat::Mono8;
        cloud->significantBits = 8;
        cloud->data.assign(384 * 288, 12);
        for (int i = 0; i < 4; ++i)
        {
            t += std::chrono::milliseconds(140);
            upd = tracker.onFrame(cloud, t);
        }
        QVERIFY(upd.state != AtlasTrackState::Locked);
        QVERIFY(!upd.overlayVisible);
        QVERIFY(!upd.canIdentify);

        // Cloud clears on the same field -> 2 credible samples restore Locked immediately.
        auto backNearAnchor = makeTexturedFrame(384, 288, 88 + 6, -4, 30);
        t += std::chrono::milliseconds(140);
        (void)tracker.onFrame(backNearAnchor, t);
        t += std::chrono::milliseconds(140);
        upd = tracker.onFrame(backNearAnchor, t);
        QCOMPARE(upd.state, AtlasTrackState::Locked);
        QVERIFY(upd.overlayVisible);
        QVERIFY(!upd.shouldAutoSolve);
        QVERIFY(std::abs(upd.driftDx - 6.0) < 1.0);
        QVERIFY(std::abs(upd.driftDy - (-4.0)) < 1.0);

        // 6. Sustained pan > 30% of width (384 * 0.30 = 115.2 px) hides overlay and gates auto-solve for 2.5 s.
        //    Build a fresh frame shifted by 135 px (~35% W) on X.
        auto panned = makeTexturedFrame(384, 288, 88 + 135, 0, 40);
        for (int i = 0; i < 4; ++i)
        {
            t += std::chrono::milliseconds(140);
            upd = tracker.onFrame(panned, t);
        }
        QVERIFY(upd.state != AtlasTrackState::Locked);
        QVERIFY(!upd.overlayVisible);
        QVERIFY(!upd.canIdentify);

        // Auto-solve stays gated before 2.5 s while manual identify enables once 4 steady frames buffer.
        for (int i = 0; i < 10; ++i)
        {
            t += std::chrono::milliseconds(140);
            upd = tracker.onFrame(panned, t);
        }
        QCOMPARE(upd.state, AtlasTrackState::Settling);
        QVERIFY(upd.canIdentify);
        QVERIFY(!upd.shouldAutoSolve);
        for (int i = 0; i < 12; ++i)
        {
            t += std::chrono::milliseconds(140);
            upd = tracker.onFrame(panned, t);
        }
        QCOMPARE(upd.state, AtlasTrackState::ReadyToSolve);
        QVERIFY(upd.canIdentify);
        QVERIFY(upd.shouldAutoSolve);

        // 7. If the telescope moved away while a solve was in flight, anchorToSolvedFrame refuses to lock.
        const AtlasAnchorMatch staleMatch = tracker.anchorToSolvedFrame(slewed, cloud);
        QVERIFY(!staleMatch.matched);
        QVERIFY(tracker.state() != AtlasTrackState::Locked);

        // 8. Feature-57 review P2: mismatched frame dimensions in anchorToSolvedFrame must be rejected.
        auto differentSize = makeTexturedFrame(256, 160, 0, 0, 50);
        const AtlasAnchorMatch dimMismatch = tracker.anchorToSolvedFrame(makeTexturedFrame(192, 160, 0, 0, 51), differentSize);
        QVERIFY(!dimMismatch.matched);
        QVERIFY(tracker.state() != AtlasTrackState::Locked);

        // 9. Feature-57 review P2: a pan starting right on the 2.5 s settling boundary must NOT
        //    enter ReadyToSolve or request auto-solve; kConfirmMotionSamples (3) pan samples enter Moving.
        tracker.reset();
        FramePtr base = makeTexturedFrame(384, 288, 0, 0, 60);
        for (int i = 0; i < 17; ++i)
        {
            t += std::chrono::milliseconds(140);
            upd = tracker.onFrame(base, t);
        }
        QCOMPARE(upd.state, AtlasTrackState::Settling);
        QVERIFY(upd.steadySeconds >= 2.1 && upd.steadySeconds < LunarAtlasTracker::kSettleDurationSec);
        // First pan jump right at >= 2.5 s: preserves elapsed timer, must NOT trigger ReadyToSolve or allow identify!
        t += std::chrono::milliseconds(300);
        upd = tracker.onFrame(makeTexturedFrame(384, 288, 28, 0, 61), t);
        QCOMPARE(upd.state, AtlasTrackState::Settling);
        QVERIFY(!upd.canIdentify);
        QVERIFY(!upd.shouldAutoSolve);
        // Second pan jump: still inside kConfirmMotionSamples (3) tolerance, identify remains blocked.
        t += std::chrono::milliseconds(140);
        upd = tracker.onFrame(makeTexturedFrame(384, 288, 56, 0, 62), t);
        QCOMPARE(upd.state, AtlasTrackState::Settling);
        QVERIFY(!upd.canIdentify);
        QVERIFY(!upd.shouldAutoSolve);
        // Third consecutive pan jump confirms slew and transitions to Moving.
        t += std::chrono::milliseconds(140);
        upd = tracker.onFrame(makeTexturedFrame(384, 288, 84, 0, 63), t);
        QCOMPARE(upd.state, AtlasTrackState::Moving);
        QVERIFY(!upd.canIdentify);
        QVERIFY(!upd.shouldAutoSolve);

        // 10. Hysteresis: moderate drift between steadySpeedLimit (22 px/s) and slewSpeedLimit (38 px/s)
        //     must NOT wipe an active settle countdown back to Moving.
        tracker.reset();
        FramePtr hystBase = makeTexturedFrame(384, 288, 0, 0, 70);
        for (int i = 0; i < 10; ++i)
        {
            t += std::chrono::milliseconds(140);
            upd = tracker.onFrame(hystBase, t);
        }
        QCOMPARE(upd.state, AtlasTrackState::Settling);
        const double elapsedBeforeDrift = upd.steadySeconds;
        QVERIFY(elapsedBeforeDrift >= 1.1);
        // ~28.6 px/s drift (4 px / 0.14 s) for 5 samples stays inside the (22, 38] hysteresis band.
        for (int s = 1; s <= 5; ++s)
        {
            t += std::chrono::milliseconds(140);
            upd = tracker.onFrame(makeTexturedFrame(384, 288, s * 4, 0, 70 + s), t);
            QCOMPARE(upd.state, AtlasTrackState::Settling);
            QVERIFY(upd.steadySeconds >= elapsedBeforeDrift);
        }
        // Resuming steady frames finishes settling immediately without restarting from 0 s.
        FramePtr hystEnd = makeTexturedFrame(384, 288, 20, 0, 80);
        for (int i = 0; i < 6; ++i)
        {
            t += std::chrono::milliseconds(140);
            upd = tracker.onFrame(hystEnd, t);
        }
        QCOMPARE(upd.state, AtlasTrackState::ReadyToSolve);
        QVERIFY(upd.shouldAutoSolve);
    }

    void realLunarPingPongReplayStaysLockedWithoutFlicker()
    {
        const QString serPath = QStringLiteral(SELENEWATCH_SOURCE_DIR "/test_data/Moon_171311.ser");
        if (!QFileInfo::exists(serPath))
            QSKIP("test_data/Moon_171311.ser not present.");

        QFile f(serPath);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray hdr = f.read(178);
        QCOMPARE(hdr.size(), 178);
        auto readI32 = [&](int off) {
            int32_t v = 0;
            std::memcpy(&v, hdr.constData() + off, 4);
            return v;
        };
        const int w = readI32(26);
        const int h = readI32(30);
        const int nFrames = std::min(readI32(38), 450);
        QVERIFY(w >= 640 && h >= 480 && nFrames >= 100);

        std::vector<FramePtr> frames;
        frames.reserve(static_cast<size_t>(nFrames));
        for (int i = 0; i < nFrames; ++i)
        {
            auto fr = std::make_shared<Frame>();
            fr->width = w;
            fr->height = h;
            fr->format = PixelFormat::Mono8;
            fr->significantBits = 8;
            fr->frameIndex = static_cast<uint64_t>(i);
            const QByteArray raw = f.read(static_cast<qint64>(w) * h);
            QCOMPARE(raw.size(), static_cast<qint64>(w) * h);
            fr->data.assign(reinterpret_cast<const uint8_t*>(raw.constData()),
                reinterpret_cast<const uint8_t*>(raw.constData()) + raw.size());
            frames.push_back(std::move(fr));
        }

        // Continuous forward + backward ping-pong sampled at ~7.5 Hz (every 2nd frame at 15-18 fps).
        std::vector<int> seq;
        for (int i = 0; i < nFrames; ++i) seq.push_back(i);
        for (int i = nFrames - 2; i > 0; --i) seq.push_back(i);

        // 1. Initial settle through real lunar seeing must reach ReadyToSolve within ~6 s.
        LunarAtlasTracker tracker;
        auto t = std::chrono::steady_clock::now();
        bool reachedReady = false;
        for (size_t k = 0; k < seq.size(); k += 2)
        {
            t += std::chrono::milliseconds(133);
            const auto upd = tracker.onFrame(frames[static_cast<size_t>(seq[k])], t);
            if (upd.state == AtlasTrackState::ReadyToSolve)
            {
                reachedReady = true;
                break;
            }
        }
        QVERIFY2(reachedReady, "Real lunar seeing stream failed to settle to ReadyToSolve");

        // 2. Simulate accepted solves at 3 different anchor points and verify zero lock losses
        //    across full forward+backward ping-pong loops (including both playback reversals).
        for (int anchorIdx : {0, nFrames / 3, (2 * nFrames) / 3})
        {
            tracker.reset();
            QVERIFY(tracker.anchorToSolvedFrame(frames[static_cast<size_t>(anchorIdx)]).matched);
            int lockLosses = 0;
            double minCorr = 1.0;
            double maxDrift = 0.0;
            for (int loop = 0; loop < 2; ++loop)
            {
                for (size_t k = 0; k < seq.size(); k += 2)
                {
                    t += std::chrono::milliseconds(133);
                    const auto upd = tracker.onFrame(frames[static_cast<size_t>(seq[k])], t);
                    if (upd.state != AtlasTrackState::Locked || !upd.overlayVisible)
                        ++lockLosses;
                    minCorr = std::min(minCorr, upd.correlation);
                    maxDrift = std::max(maxDrift, std::hypot(upd.driftDx, upd.driftDy));
                }
            }
            QCOMPARE(lockLosses, 0);
            QVERIFY2(minCorr >= 0.70, qPrintable(QString("anchor=%1 minCorr=%2").arg(anchorIdx).arg(minCorr)));
            QVERIFY(maxDrift < 60.0);
        }
    }

    void clientEnforcesRateLimitAnd429Backoff()
    {
        FakeSkySolverNetwork net(std::vector<FakeSkySolverNetwork::Response>{
            {kSolvedMoonJson, 200, {}},
            {kSolvedMoonJson, 200, {}},
            {QByteArray("{\"error\":\"too many requests\"}"), 429, QByteArray("5")},
            {kSolvedMoonJson, 200, {}}
        });
        LunarAtlasClient client(nullptr, &net);
        client.setRateLimit(2, std::chrono::milliseconds(400));

        MoonSolveStack stack;
        stack.width = stack.nativeWidth = 1080;
        stack.height = stack.nativeHeight = 1280;
        stack.naturalJpegB64 = "ZmFrZQ==";
        stack.claheJpegB64 = "ZmFrZTI=";

        LunarView lastView;
        int doneCount = 0;
        connect(&client, &LunarAtlasClient::solveFinished, this, [&](const LunarView& v) {
            lastView = v;
            ++doneCount;
        });

        // Two requests within the window succeed.
        client.solve(stack, 0.80);
        QTRY_COMPARE_WITH_TIMEOUT(doneCount, 1, 2000);
        client.solve(stack, 0.80);
        QTRY_COMPARE_WITH_TIMEOUT(doneCount, 2, 2000);
        QCOMPARE(net.requests, 2);

        // Third request inside the window is blocked locally without hitting SkySolver.
        QVERIFY(client.rateLimitWaitSeconds() > 0);
        client.solve(stack, 0.80);
        QCOMPARE(doneCount, 3);
        QCOMPARE(net.requests, 2);
        QVERIFY(!lastView.valid);
        QVERIFY(lastView.error.contains("Rate limit protection"));

        // After the window expires, HTTP 429 triggers backoff and suppresses CLAHE fallback.
        QTest::qWait(450);
        QCOMPARE(client.rateLimitWaitSeconds(), 0);
        client.solve(stack, 0.80);
        QTRY_COMPARE_WITH_TIMEOUT(doneCount, 4, 2000);
        QCOMPARE(net.requests, 3); // No CLAHE retry after 429!
        QVERIFY(!lastView.valid);
        QVERIFY(lastView.error.contains("429"));
        QVERIFY(client.rateLimitWaitSeconds() >= 4);

        // Another immediate solve while in 429 backoff is blocked locally.
        client.solve(stack, 0.80);
        QCOMPARE(doneCount, 5);
        QCOMPARE(net.requests, 3);
    }

    void localEphemerisAndOfflineSolverSolveRealFootage()
    {
        // 1. Verify Meeus Ch. 47/53 ephemeris on known historical epochs:
        //    2018-07-27 20:14:49 UTC (Total Lunar Eclipse = Full Moon near apogee ~406,100 km)
        auto makeUtc = [](int y, int mo, int d, int h, int mi, int s) {
            std::tm tm{};
            tm.tm_year = y - 1900;
            tm.tm_mon = mo - 1;
            tm.tm_mday = d;
            tm.tm_hour = h;
            tm.tm_min = mi;
            tm.tm_sec = s;
#if defined(_WIN32)
            return std::chrono::system_clock::from_time_t(_mkgmtime(&tm));
#else
            return std::chrono::system_clock::from_time_t(timegm(&tm));
#endif
        };

        const LunarEphemeris eclipse = computeLunarEphemeris(makeUtc(2018, 7, 27, 20, 14, 49));
        QVERIFY2(eclipse.phaseFraction > 0.995, qPrintable(QString("frac=%1").arg(eclipse.phaseFraction)));
        QVERIFY2(eclipse.distanceKm > 404000.0 && eclipse.distanceKm < 408000.0,
            qPrintable(QString("dist=%1").arg(eclipse.distanceKm)));
        QCOMPARE(eclipse.phaseName, QString("full moon"));

        // 2015-12-21 16:13:25 UTC (waxing gibbous ~82% lit, near perigee ~368,500 km)
        const auto t2015 = makeUtc(2015, 12, 21, 16, 13, 25);
        const LunarEphemeris gibbous = computeLunarEphemeris(t2015);
        QVERIFY(gibbous.waxing);
        QVERIFY(gibbous.phaseFraction > 0.78 && gibbous.phaseFraction < 0.86);
        QVERIFY(gibbous.distanceKm > 365000.0 && gibbous.distanceKm < 372000.0);
        // Topocentric parallax shifts libration slightly (~0.1-1.0 deg) without corrupting it.
        const LunarEphemeris topo = computeLunarEphemeris(t2015, 38.0, 23.7);
        QVERIFY(std::abs(topo.lon0Deg - gibbous.lon0Deg) < 1.2);
        QVERIFY(std::abs(topo.lat0Deg - gibbous.lat0Deg) < 1.2);
        QVERIFY(std::hypot(topo.lon0Deg - gibbous.lon0Deg, topo.lat0Deg - gibbous.lat0Deg) > 0.05);

        // 2. Load bundled public-domain NASA LROC/LOLA nearside maps.
        const QString mapDir = defaultLunarMapDirectory();
        QVERIFY2(!mapDir.isEmpty(), "Bundled data/lunar_atlas maps not found");
        LocalLunarSolver solver;
        QString err;
        QVERIFY2(solver.loadMaps(mapDir, &err), qPrintable(err));
        QVERIFY(solver.isReady());

        // 3. Offline high-res close-up solve on test_data/Moon_171311.ser (0.34 km/px, blind optics scale).
        const QString serPath = QStringLiteral(SELENEWATCH_SOURCE_DIR "/test_data/Moon_171311.ser");
        if (QFileInfo::exists(serPath))
        {
            QFile f(serPath);
            QVERIFY(f.open(QIODevice::ReadOnly));
            const QByteArray hdr = f.read(178);
            QCOMPARE(hdr.size(), 178);
            auto readI32 = [&](int off) {
                int32_t v = 0;
                std::memcpy(&v, hdr.constData() + off, 4);
                return v;
            };
            const int w = readI32(26);
            const int h = readI32(30);
            std::vector<FramePtr> burst;
            for (int i = 0; i < 12; ++i)
            {
                auto fr = std::make_shared<Frame>();
                fr->width = w;
                fr->height = h;
                fr->format = PixelFormat::Mono8;
                fr->significantBits = 8;
                fr->frameIndex = static_cast<uint64_t>(i);
                fr->timestamp = t2015;
                const QByteArray raw = f.read(static_cast<qint64>(w) * h);
                QCOMPARE(raw.size(), static_cast<qint64>(w) * h);
                fr->data.assign(reinterpret_cast<const uint8_t*>(raw.constData()),
                    reinterpret_cast<const uint8_t*>(raw.constData()) + raw.size());
                burst.push_back(std::move(fr));
            }
            const MoonSolveStack stack = buildMoonSolveStack(burst, *burst.back(), false, 12);
            LocalLunarSolveOptions opts;
            opts.utc = t2015;
            opts.timestampReliable = true;
            const LunarView view = solver.solve(stack, opts);
            QVERIFY2(view.valid && view.solved, qPrintable("Local solve failed: " + view.error));
            QCOMPARE(view.path, QString("local-shaded"));
            QVERIFY2(view.confidence >= 0.70, qPrintable(QString("ncc=%1").arg(view.confidence)));
            QVERIFY2(std::abs(view.scaleKmPerPx - 0.341) < 0.02, qPrintable(QString("scale=%1").arg(view.scaleKmPerPx)));
            QCOMPARE(view.parity, 1);

            // Confirm Aristoteles & Eudoxus project cleanly inside the frame with accurate separation.
            const auto features = projectVisibleLunarFeatures(view, w, h, LunarAtlasFilter{}, 0.0, 0.0, 30);
            std::optional<QPointF> pAristoteles, pEudoxus;
            for (const auto& pf : features)
            {
                if (!pf.feature)
                    continue;
                const QString name = QString::fromUtf8(pf.feature->name);
                if (name == "Aristoteles")
                    pAristoteles = pf.position;
                else if (name == "Eudoxus")
                    pEudoxus = pf.position;
            }
            QVERIFY2(pAristoteles.has_value(), "Expected Aristoteles inside Moon_171311.ser field");
            QVERIFY2(pEudoxus.has_value(), "Expected Eudoxus inside Moon_171311.ser field");
            // True selenographic chord between Aristoteles (50.24N, 17.32E) and Eudoxus (44.27N, 16.23E)
            // is ~182 km, foreshortened slightly at 50N; projected pixel spacing must match solved scale.
            const double sepPx = std::hypot(pAristoteles->x() - pEudoxus->x(), pAristoteles->y() - pEudoxus->y());
            QVERIFY2(sepPx > 250.0 && sepPx < 600.0, qPrintable(QString("Aristoteles-Eudoxus sep=%1 px").arg(sepPx)));

            // Confirm local solver attribution appears in text & JSON exports.
            LunarAtlasRecordingSnapshot snap;
            snap.baseImage = QImage(w, h, QImage::Format_RGB32);
            snap.overlay.view = view;
            snap.overlay.features = features;
            const QString txt = formatLunarAtlasText(snap, "test", "rec", "2015-12-21T16:13:25Z");
            QVERIFY(txt.contains("SeleneWatch Local Offline Solver"));
            const QByteArray json = formatLunarAtlasJson(snap, "test", "rec", "2015-12-21T16:13:25Z");
            QVERIFY(json.contains("SeleneWatch Local Offline Solver"));
        }

        // 4. Offline blind-date earthshine albedo solve on test_data/neliota/FDS_moon_1.avi.
        const QString aviPath = QStringLiteral(SELENEWATCH_SOURCE_DIR "/test_data/neliota/FDS_moon_1.avi");
        if (QFileInfo::exists(aviPath))
        {
            std::string aviErr;
            auto reader = openRecordingReader(std::filesystem::path(aviPath.toStdWString()), 30.0, aviErr);
            QVERIFY2(reader != nullptr, aviErr.c_str());
            std::vector<FramePtr> burst;
            const int n = std::min(reader->frameCount(), 12);
            for (int i = 0; i < n; ++i)
            {
                auto fr = std::make_shared<Frame>();
                fr->data.resize(reader->frameBytes());
                QVERIFY2(reader->readFrame(i, *fr, aviErr), aviErr.c_str());
                burst.push_back(std::move(fr));
            }
            const MoonSolveStack stack = buildMoonSolveStack(burst, *burst.back(), false, 12);
            LocalLunarSolveOptions opts;
            opts.timestampReliable = false;
            const LunarView view = solver.solve(stack, opts);
            QVERIFY2(view.valid && view.solved, qPrintable("Earthshine local solve failed: " + view.error));
            QCOMPARE(view.path, QString("local-albedo"));
            QCOMPARE(view.parity, -1);
            QVERIFY2(std::abs(view.scaleKmPerPx - 1.50) < 0.08, qPrintable(QString("scale=%1").arg(view.scaleKmPerPx)));
            QVERIFY2(std::abs(std::abs(view.rhoDeg) - 161.0) < 3.0, qPrintable(QString("rho=%1").arg(view.rhoDeg)));

            // 5. Verify lunar impact flash report (flash-1.html) automatically embeds offline local_solve
            //    with undated_estimate flagged (AVI has no capture UTC), and test async PendingFlashSolve too.
            QTemporaryDir flashDir;
            QVERIFY(flashDir.isValid());
            EventClip clip;
            clip.captureSettings.target = Target::Moon;
            clip.frames = burst;
            ClipTrigger tp;
            tp.kind = TriggerKind::Automatic;
            tp.change = ChangeKind::Rise;
            tp.onsetFrameIndex = burst[4]->frameIndex;
            tp.triggerFrameIndex = burst[5]->frameIndex;
            tp.triggerTime = burst[5]->timestamp;
            tp.peakX = burst[5]->width / 2;
            tp.peakY = burst[5]->height / 2;
            tp.boxX = tp.peakX - 4;
            tp.boxY = tp.peakY - 4;
            tp.boxWidth = 9;
            tp.boxHeight = 9;
            clip.triggers.push_back(tp);
            PendingFlashSolve pending;
            const QString photNote = writeFlashPhotometry(QDir(flashDir.path()), clip, nullptr, &pending);
            QVERIFY2(photNote.contains("1 flash analysis"), qPrintable(photNote));
            QVERIFY(!pending.htmlPaths.isEmpty());
            QVERIFY(applyOfflineFlashSolve(pending, solver));
            QFile htmlFile(QDir(flashDir.path()).filePath("flash-1.html"));
            QVERIFY(htmlFile.open(QIODevice::ReadOnly));
            const QString html = QString::fromUtf8(htmlFile.readAll());
            QVERIFY2(html.contains("\"local_solve\""), "Expected offline local_solve embedded in flash-1.html");
            QVERIFY(html.contains("local-offline (NASA LRO/LOLA)"));
            QVERIFY2(html.contains("\"undated_estimate\":true"), "Undated AVI flash solve must be flagged as estimated");
            QVERIFY2(html.contains("\"trigger_stack_registered\":true"), "Registered trigger must be marked true");
        }
    }

    void reviewRegressionTestsSmallDiskCacheUndatedAndMultiTrigger()
    {
        auto makeUtc = [](int y, int mo, int d, int h, int mi, int s) {
            std::tm tm{};
            tm.tm_year = y - 1900;
            tm.tm_mon = mo - 1;
            tm.tm_mday = d;
            tm.tm_hour = h;
            tm.tm_min = mi;
            tm.tm_sec = s;
#if defined(_WIN32)
            return std::chrono::system_clock::from_time_t(_mkgmtime(&tm));
#else
            return std::chrono::system_clock::from_time_t(timegm(&tm));
#endif
        };

        // 1. Unified acceptance check rejects ambiguous runner-up ties even if solved == true.
        LunarView ambig;
        ambig.valid = true;
        ambig.solved = true;
        ambig.path = "local-shaded";
        ambig.radiusPx = 500.0;
        ambig.confidence = 0.52;
        ambig.runnerUp = 0.49;
        QVERIFY(!isAcceptableLunarSolution(ambig));
        ambig.runnerUp = 0.30;
        QVERIFY(isAcceptableLunarSolution(ambig));

        const QString mapDir = defaultLunarMapDirectory();
        QVERIFY(!mapDir.isEmpty());
        LocalLunarSolver solver;
        QVERIFY(solver.loadMaps(mapDir));

        // 2. Small near-full disk (290 px diameter, R = 145 px, >99% lit) solves both with
        //    optics scale and blind, and measures landmark placement accuracy across the disk.
        const auto fullUtc = makeUtc(2018, 7, 27, 20, 14, 49);
        const LunarEphemeris fullEph = computeLunarEphemeris(fullUtc);
        QVERIFY(fullEph.phaseFraction > 0.99);
        MoonSolveStack smallDisk;
        smallDisk.width = smallDisk.nativeWidth = 640;
        smallDisk.height = smallDisk.nativeHeight = 640;
        smallDisk.stackedFrames = 1;
        smallDisk.naturalJpegB64 = solver.renderSyntheticMoonJpeg(fullEph, 145.0, 640, 640, false, 24.0, 1);
        QVERIFY(!smallDisk.naturalJpegB64.isEmpty());

        LocalLunarSolveOptions smallOpts;
        smallOpts.utc = fullUtc;
        smallOpts.timestampReliable = true;
        smallOpts.arcsecPerPixel = (1737.4 / 145.0) / fullEph.kmPerArcsec;
        const LunarView smallWithOpt = solver.solve(smallDisk, smallOpts);
        QVERIFY2(isAcceptableLunarSolution(smallWithOpt), qPrintable("Small 290px disk with optics failed: " + smallWithOpt.error));
        QVERIFY2(std::abs(smallWithOpt.radiusPx - 145.0) < 3.0, qPrintable(QString("R=%1").arg(smallWithOpt.radiusPx)));

        smallOpts.arcsecPerPixel.reset();
        const LunarView smallBlind = solver.solve(smallDisk, smallOpts);
        QVERIFY2(isAcceptableLunarSolution(smallBlind), qPrintable("Small 290px disk blind failed: " + smallBlind.error));

        // Measure landmark placement residuals against ground-truth geometry at center, mid-disk, and near-limb.
        LunarView truth;
        truth.valid = true;
        truth.cx = 320.0;
        truth.cy = 320.0;
        truth.radiusPx = 145.0;
        truth.rhoDeg = 24.0;
        truth.parity = 1;
        truth.lon0Deg = fullEph.lon0Deg;
        truth.lat0Deg = fullEph.lat0Deg;
        for (const auto& [lon, lat] : std::vector<std::pair<double, double>>{
                 {-1.84, -9.16},   // Ptolemaeus (center)
                 {-20.08, 9.62},   // Copernicus (mid-disk)
                 {-11.22, -43.30}, // Tycho (mid-south)
                 {61.04, -8.86}})  // Langrenus (near eastern limb)
        {
            const auto pTrue = truth.project(lon, lat);
            const auto pFit = smallWithOpt.project(lon, lat);
            QVERIFY(pTrue && pFit);
            const double errPx = std::hypot(pTrue->x() - pFit->x(), pTrue->y() - pFit->y());
            QVERIFY2(errPx < 2.5, qPrintable(QString("Landmark (%1,%2) err=%3 px").arg(lon).arg(lat).arg(errPx)));
        }

        // 3. Undated solve provenance: must set undatedEstimate, cap verdict, and omit fabricated Sun angle.
        LocalLunarSolveOptions undatedOpts;
        undatedOpts.timestampReliable = false;
        const LunarView undatedView = solver.solve(smallDisk, undatedOpts);
        QVERIFY(isAcceptableLunarSolution(undatedView));
        QVERIFY(undatedView.undatedEstimate);
        QCOMPARE(undatedView.verdict, QString("estimated (no UTC)"));
        QVERIFY(!undatedView.hasSun);
        LunarAtlasRecordingSnapshot undatedSnap;
        undatedSnap.baseImage = QImage(640, 640, QImage::Format_RGB32);
        undatedSnap.overlay.view = undatedView;
        QVERIFY(formatLunarAtlasText(undatedSnap, "test", "rec", "").contains(
            undatedView.librationFitted ? "libration_fitted: yes" : "libration_assumed: yes"));
        QVERIFY(formatLunarAtlasJson(undatedSnap, "test", "rec", "").contains("\"undated_estimate\": true"));

        // 4. Cold vs warm template cache consistency: warm cache at nearby epoch must report the
        //    actual matched template orientation and match cold-cache landmark positions within < 2 px.
        const auto gibbUtc = makeUtc(2015, 12, 21, 16, 13, 25);
        const LunarEphemeris gibbEph = computeLunarEphemeris(gibbUtc);
        MoonSolveStack gibbDisk;
        gibbDisk.width = gibbDisk.nativeWidth = 640;
        gibbDisk.height = gibbDisk.nativeHeight = 640;
        gibbDisk.stackedFrames = 1;
        gibbDisk.naturalJpegB64 = solver.renderSyntheticMoonJpeg(gibbEph, 240.0, 640, 640, true, 12.0, 1);

        LocalLunarSolver coldSolver;
        QVERIFY(coldSolver.loadMaps(mapDir));
        LocalLunarSolveOptions gibbOpts;
        gibbOpts.utc = gibbUtc;
        gibbOpts.timestampReliable = true;
        const LunarView coldView = coldSolver.solve(gibbDisk, gibbOpts);
        QVERIFY(isAcceptableLunarSolution(coldView));

        // Warm another solver with an epoch 20 minutes earlier (within 0.10 deg cache tolerance), then solve gibbUtc.
        LocalLunarSolver warmSolver;
        QVERIFY(warmSolver.loadMaps(mapDir));
        LocalLunarSolveOptions earlierOpts = gibbOpts;
        earlierOpts.utc = gibbUtc - std::chrono::minutes(20);
        (void)warmSolver.solve(gibbDisk, earlierOpts);
        const LunarView warmView = warmSolver.solve(gibbDisk, gibbOpts);
        QVERIFY(isAcceptableLunarSolution(warmView));
        const auto pCold = coldView.project(17.32, 50.24); // Aristoteles
        const auto pWarm = warmView.project(17.32, 50.24);
        QVERIFY(pCold && pWarm);
        QVERIFY2(std::hypot(pCold->x() - pWarm->x(), pCold->y() - pWarm->y()) < 2.0,
            qPrintable(QString("Cold/warm mismatch: %1 px").arg(std::hypot(pCold->x() - pWarm->x(), pCold->y() - pWarm->y()))));

        // 4b. Seeing-softened high-magnification terminator close-up (Plato region on 2015-12-19):
        //     crop around Plato from a 600 px radius synthetic shaded disk, upscale 4x with smooth
        //     blur to emulate Barlowed seeing (~0.72 km/px -> ~0.18-0.25 km/px), and verify blind solve.
        {
            const auto termUtc = makeUtc(2015, 12, 19, 17, 24, 25);
            const LunarEphemeris termEph = computeLunarEphemeris(termUtc);
            const QByteArray fullSynB64 = solver.renderSyntheticMoonJpeg(termEph, 600.0, 1240, 1240, true, 0.0, 1);
            QImage fullSyn;
            QVERIFY(fullSyn.loadFromData(QByteArray::fromBase64(fullSynB64), "JPG"));
            LunarView synView;
            synView.valid = synView.solved = true;
            synView.cx = 620.0; synView.cy = 620.0; synView.radiusPx = 600.0;
            synView.lon0Deg = termEph.lon0Deg; synView.lat0Deg = termEph.lat0Deg;
            const auto platoInSyn = synView.project(-9.3, 51.6);
            QVERIFY(platoInSyn.has_value());
            const QRect cropRect(static_cast<int>(std::lround(platoInSyn->x())) - 110,
                static_cast<int>(std::lround(platoInSyn->y())) - 85, 220, 170);
            // Smooth downsample then 4x upscale emulates ground-based seeing softening micro-relief.
            const QImage softened = fullSyn.copy(cropRect)
                .scaled(110, 85, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                .scaled(880, 680, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            QByteArray jpgBytes;
            QBuffer buf(&jpgBytes);
            QVERIFY(buf.open(QIODevice::WriteOnly));
            QVERIFY(softened.save(&buf, "JPG", 90));

            MoonSolveStack softStack;
            softStack.width = softStack.nativeWidth = softened.width();
            softStack.height = softStack.nativeHeight = softened.height();
            softStack.stackedFrames = 1;
            softStack.naturalJpegB64 = jpgBytes.toBase64();

            LocalLunarSolveOptions softOpts;
            softOpts.utc = termUtc;
            softOpts.timestampReliable = true;
            const LunarView softView = solver.solve(softStack, softOpts);
            QVERIFY2(isAcceptableLunarSolution(softView), qPrintable("Soft terminator solve failed: " + softView.error));
            QCOMPARE(softView.path, QString("local-shaded"));
            const auto platoFit = softView.project(-9.3, 51.6);
            QVERIFY(platoFit.has_value());
            QVERIFY2(std::hypot(platoFit->x() - softened.width() * 0.5, platoFit->y() - softened.height() * 0.5) < 35.0,
                qPrintable(QString("Plato fit=(%1,%2)").arg(platoFit->x()).arg(platoFit->y())));
        }

        // 5. Multi-trigger flash registration (P1 fix): two triggers on the exact same feature with
        //    a (+32, -16) px frame shift between them must register to the same stack coordinate,
        //    and an unregistrable trigger frame must mark trigger_stack_registered = false.
        auto fTrig1 = makeTexturedFrame(384, 288, 0, 0, 10);
        auto fTrig2 = makeTexturedFrame(384, 288, 32, -16, 11);
        auto fBlank = std::make_shared<Frame>();
        fBlank->width = 384;
        fBlank->height = 288;
        fBlank->format = PixelFormat::Mono8;
        fBlank->significantBits = 8;
        fBlank->frameIndex = 12;
        fBlank->data.assign(384 * 288, 10);

        double dx2 = 0.0, dy2 = 0.0, corr2 = 0.0;
        QVERIFY(measureFrameShiftToReference(*fTrig1, *fTrig2, dx2, dy2, corr2));
        QVERIFY2(std::abs(dx2 - 32.0) < 1.0 && std::abs(dy2 - (-16.0)) < 1.0,
            qPrintable(QString("dx=%1 dy=%2").arg(dx2).arg(dy2)));
        double dxB = 0.0, dyB = 0.0, corrB = 0.0;
        QVERIFY(!measureFrameShiftToReference(*fTrig1, *fBlank, dxB, dyB, corrB));

        // A faint Moon in strong noise: two single frames do not match, but
        // the frames around them do.
        std::mt19937 noiseRandom(97);
        std::normal_distribution<double> strongNoise(0, 25);
        std::vector<FramePtr> faint;
        for (int i = 0; i < 40; ++i)
        {
            auto f = std::make_shared<Frame>(*(i < 20 ? fTrig1 : makeTexturedFrame(384, 288, 6, -4, 11)));
            for (auto& pixel : f->data)
                pixel = static_cast<uint8_t>(std::clamp(std::round(80 + 0.15 * pixel + strongNoise(noiseRandom)), 0.0, 255.0));
            faint.push_back(f);
        }
        QVERIFY(!measureFrameShiftToReference(*faint[8], *faint[31], dxB, dyB, corrB) || std::abs(dxB - 6) > 5);
        QVERIFY2(measureClipShiftToReference(faint, *faint[8], *faint[31], {}, dxB, dyB, corrB), qPrintable(QString::number(corrB)));
        QVERIFY2(std::abs(dxB - 6) < 1 && std::abs(dyB + 4) < 1, qPrintable(QString("dx=%1 dy=%2").arg(dxB).arg(dyB)));

        // Two bright flashes at different places are no detail of the Moon. On a dim one, a
        // group watch once gave the second flash the place of the first (30 December 2026).
        std::normal_distribution<double> weakNoise(0, 1.5);
        for (int i = 0; i < 40; ++i)
        {
            auto f = std::make_shared<Frame>(*(i < 20 ? fTrig1 : makeTexturedFrame(384, 288, 6, -4, 11)));
            for (auto& pixel : f->data)
                pixel = static_cast<uint8_t>(std::clamp(std::round(38 + 0.03 * pixel + weakNoise(noiseRandom)), 0.0, 255.0));
            faint[i] = f;
        }
        const auto drawFlash = [&](int from, int cx, int cy) {
            for (int i = from; i < from + 3; ++i)
            {
                auto lit = std::make_shared<Frame>(*faint[i]);
                for (int y = cy - 6; y <= cy + 6; ++y)
                    for (int x = cx - 6; x <= cx + 6; ++x)
                    {
                        auto& pixel = lit->data[size_t(y) * lit->width + x];
                        pixel = static_cast<uint8_t>(std::min(255.0, pixel + 900 * std::exp(-((x - cx) * (x - cx) + (y - cy) * (y - cy)) / 5.0)));
                    }
                faint[i] = lit;
            }
        };
        drawFlash(8, 230, 170);
        drawFlash(31, 187, 95);
        const std::vector<QRect> flashes{{226, 166, 9, 9}, {183, 91, 9, 9}};
        QVERIFY(measureClipShiftToReference(faint, *faint[8], *faint[31], {}, dxB, dyB, corrB) && std::abs(dxB + 43) < 1 && std::abs(dyB + 75) < 1);
        QVERIFY2(measureClipShiftToReference(faint, *faint[8], *faint[31], flashes, dxB, dyB, corrB), qPrintable(QString::number(corrB)));
        QVERIFY2(std::abs(dxB - 6) < 1 && std::abs(dyB + 4) < 1, qPrintable(QString("dx=%1 dy=%2").arg(dxB).arg(dyB)));

        QTemporaryDir multiDir;
        QVERIFY(multiDir.isValid());
        EventClip multiClip;
        multiClip.captureSettings.target = Target::Moon;
        multiClip.frames = {fTrig1, fTrig2, fBlank};
        auto makeTrig = [](uint64_t idx, int x, int y) {
            ClipTrigger t;
            t.kind = TriggerKind::Automatic;
            t.change = ChangeKind::Rise;
            t.onsetFrameIndex = idx;
            t.triggerFrameIndex = idx;
            t.peakX = x;
            t.peakY = y;
            t.boxX = x - 3;
            t.boxY = y - 3;
            t.boxWidth = 7;
            t.boxHeight = 7;
            return t;
        };
        multiClip.triggers = {
            makeTrig(10, 180, 140),
            makeTrig(11, 180 + 32, 140 - 16),
            makeTrig(12, 180, 140),
            makeTrig(9999, 180, 140), // Missing trigger frame must NEVER register via substitute frame
        };
        const QString multiNote = writeFlashPhotometry(QDir(multiDir.path()), multiClip, &solver);
        QVERIFY2(multiNote.contains("4 flash analyses"), qPrintable(multiNote));

        auto extractScriptJson = [](const QString& path, const QByteArray& id) -> QJsonObject {
            QFile f(path);
            if (!f.open(QIODevice::ReadOnly)) return {};
            const QByteArray raw = f.readAll();
            const QByteArray tag = "<script id=\"" + id + "\" type=\"application/json\">";
            const qsizetype s = raw.indexOf(tag);
            const qsizetype e = raw.indexOf("</script>", s + tag.size());
            if (s < 0 || e < 0) return {};
            return QJsonDocument::fromJson(raw.mid(s + tag.size(), e - s - tag.size())).object();
        };
        const QJsonObject d1 = extractScriptJson(QDir(multiDir.path()).filePath("flash-1.html"), "data");
        const QJsonObject d2 = extractScriptJson(QDir(multiDir.path()).filePath("flash-2.html"), "data");
        const QJsonObject d3 = extractScriptJson(QDir(multiDir.path()).filePath("flash-3.html"), "data");
        const QJsonObject d4 = extractScriptJson(QDir(multiDir.path()).filePath("flash-4.html"), "data");
        QVERIFY(d1.value("trigger_stack_registered").toBool());
        QVERIFY(d1.value("trigger_frame_present").toBool());
        QVERIFY(d2.value("trigger_stack_registered").toBool());
        QVERIFY(d2.value("trigger_frame_present").toBool());
        QVERIFY(!d3.value("trigger_stack_registered").toBool());
        QVERIFY(d3.value("trigger_frame_present").toBool());
        QVERIFY(!d4.value("trigger_stack_registered").toBool());
        QVERIFY(!d4.value("trigger_frame_present").toBool());
        const double mappedX1 = d1.value("x").toDouble() - d1.value("trigger_stack_dx").toDouble();
        const double mappedY1 = d1.value("y").toDouble() - d1.value("trigger_stack_dy").toDouble();
        const double mappedX2 = d2.value("x").toDouble() - d2.value("trigger_stack_dx").toDouble();
        const double mappedY2 = d2.value("y").toDouble() - d2.value("trigger_stack_dy").toDouble();
        QVERIFY2(std::hypot(mappedX1 - mappedX2, mappedY1 - mappedY2) < 1.0,
            qPrintable(QString("Multi-trigger mapped delta = (%1, %2) px").arg(mappedX2 - mappedX1).arg(mappedY2 - mappedY1)));

        // 6. Bundled map verification helper used by packaging/check_package.ps1 succeeds.
        QString bundleErr;
        QVERIFY2(MainWindow::verifyBundledLunarSolver(&bundleErr), qPrintable(bundleErr));
    }

    // An undated close-up of a thin crescent's sunlit limb (FireCapture AVIs carry no
    // capture time): the solver must find the Sun's longitude well outside the old
    // +/-65 deg sweep and fit the libration from the image, so the limb zone lands where
    // a dated solve puts it. Geometry of 2015-03-24 19:50 UTC: 25% lit, Sun at ~127 deg E,
    // libration (5.5 deg lat, 7.0 deg lon).
    void undatedCrescentLimbFitsSunAndLibration()
    {
        std::tm tm{};
        tm.tm_year = 2015 - 1900;
        tm.tm_mon = 2;
        tm.tm_mday = 24;
        tm.tm_hour = 19;
        tm.tm_min = 50;
#if defined(_WIN32)
        const auto utc = std::chrono::system_clock::from_time_t(_mkgmtime(&tm));
#else
        const auto utc = std::chrono::system_clock::from_time_t(timegm(&tm));
#endif
        const LunarEphemeris eph = computeLunarEphemeris(utc);
        QVERIFY2(eph.sunLonDeg > 110.0 && eph.lat0Deg > 4.0 && eph.lon0Deg > 5.0,
            qPrintable(QString("sun %1, lib (%2, %3)").arg(eph.sunLonDeg).arg(eph.lat0Deg).arg(eph.lon0Deg)));

        LocalLunarSolver solver;
        const QByteArray fullB64 = solver.renderSyntheticMoonJpeg(eph, 600.0, 1240, 1240, true, 0.0, 1);
        QImage full;
        QVERIFY(full.loadFromData(QByteArray::fromBase64(fullB64), "JPG"));
        LunarView truth;
        truth.valid = truth.solved = true;
        truth.cx = 620.0;
        truth.cy = 620.0;
        truth.radiusPx = 600.0;
        truth.lon0Deg = eph.lon0Deg;
        truth.lat0Deg = eph.lat0Deg;
        // Mare Crisium and the sunlit east limb beside it.
        const auto crisium = truth.project(59.1, 17.0);
        QVERIFY(crisium.has_value());
        const QRect crop(static_cast<int>(std::lround(crisium->x())) - 300,
            static_cast<int>(std::lround(crisium->y())) - 240, 480, 480);
        const QImage closeUp = full.copy(crop);
        QByteArray jpg;
        QBuffer buffer(&jpg);
        QVERIFY(buffer.open(QIODevice::WriteOnly));
        QVERIFY(closeUp.save(&buffer, "JPG", 92));

        MoonSolveStack stack;
        stack.width = stack.nativeWidth = closeUp.width();
        stack.height = stack.nativeHeight = closeUp.height();
        stack.stackedFrames = 1;
        stack.naturalJpegB64 = jpg.toBase64();

        LocalLunarSolveOptions undated;
        undated.timestampReliable = false;
        const LunarView view = solver.solve(stack, undated);
        QVERIFY2(isAcceptableLunarSolution(view), qPrintable("Undated crescent solve failed: " + view.error));
        QVERIFY(view.undatedEstimate);
        QVERIFY(!view.hasSun);
        QVERIFY2(view.librationFitted && std::abs(view.lat0Deg - eph.lat0Deg) < 2.5
                && std::abs(view.lon0Deg - eph.lon0Deg) < 2.5,
            qPrintable(QString("fitted libration (%1, %2)").arg(view.lat0Deg).arg(view.lon0Deg)));

        // Landmarks across the frame, out to the limb zone, land within a few pixels of the truth.
        for (const auto& [lon, lat] : std::vector<std::pair<double, double>>{
                 {59.1, 17.0},  // Mare Crisium
                 {61.0, -8.9},  // Langrenus
                 {80.0, 15.0}}) // limb zone east of Crisium
        {
            const auto pTrue = truth.project(lon, lat);
            const auto pFit = view.project(lon, lat);
            QVERIFY(pTrue && pFit);
            const double err = std::hypot(pTrue->x() - crop.x() - pFit->x(), pTrue->y() - crop.y() - pFit->y());
            QVERIFY2(err < 6.0, qPrintable(QString("(%1, %2) off by %3 px").arg(lon).arg(lat).arg(err)));
        }
    }

    // A dated close-up one day before Full Moon, beside the western terminator
    // (test_data/Moon_203806.avi with its FireCapture log, 2015-10-26 19:38 UT, 99% lit).
    // Above 97% lit only the albedo pass runs, and its flat render scores the crater
    // shadows the camera recorded as a mismatch (0.34); the match must be verified against
    // the shaded render of the capture time. A synthetic render cannot stand in: at 99% lit
    // it draws too little shadow to fail the flat render.
    void datedNearFullCloseUpByTerminatorSolves()
    {
        const QString aviPath = QStringLiteral(SELENEWATCH_SOURCE_DIR "/test_data/Moon_203806.avi");
        if (!QFileInfo::exists(aviPath))
            QSKIP("test_data/Moon_203806.avi not present.");
        std::string err;
        auto reader = openRecordingReader(std::filesystem::path(aviPath.toStdWString()), 30.0, err);
        QVERIFY2(reader != nullptr, err.c_str());
        QVERIFY2(reader->hasAbsoluteTime(), "Expected the capture time from Moon_203806.txt");
        std::vector<FramePtr> burst;
        for (int i = 0; i < std::min(reader->frameCount(), 30); ++i)
        {
            auto fr = std::make_shared<Frame>();
            fr->data.resize(reader->frameBytes());
            QVERIFY2(reader->readFrame(i, *fr, err), err.c_str());
            fr->frameIndex = static_cast<uint64_t>(i);
            fr->timestamp = reader->frameTime(i);
            fr->timestampKnown = true;
            burst.push_back(std::move(fr));
        }
        const MoonSolveStack stack = buildMoonSolveStack(burst, *burst.front(), false, 30);

        LocalLunarSolver solver;
        LocalLunarSolveOptions dated;
        dated.utc = burst.front()->timestamp;
        dated.timestampReliable = true;
        const LunarView view = solver.solve(stack, dated);
        QVERIFY2(isAcceptableLunarSolution(view), qPrintable("Dated near-full close-up failed: " + view.error));
        QVERIFY(!view.undatedEstimate);
        QVERIFY(view.hasSun);
        QVERIFY2(view.confidence >= 0.70, qPrintable(QString("confidence=%1").arg(view.confidence)));

        // Aristarchus (23.7N, 47.4W), 63 px across here, is the bright crater measured at
        // native (845, 289); the solve must put it inside the crater.
        const auto aristarchus = view.project(-47.4, 23.7);
        QVERIFY(aristarchus.has_value());
        const double offPx = std::hypot(aristarchus->x() - 845.0, aristarchus->y() - 289.0);
        QVERIFY2(offPx < 25.0, qPrintable(QString("Aristarchus at (%1, %2), %3 px off")
                                         .arg(aristarchus->x()).arg(aristarchus->y()).arg(offPx)));
    }

    void shortClipRemainsDisabledAndSubpixelDriftAccumulates()
    {
        // 1. Subpixel drift accumulation: 0.2 px per sample over 25 samples reaches ~5 px total drift.
        //    Tracker stays Locked and cumulative rendered-drift gating updates regularly so rendered
        //    overlay stays within 0.35 px of live drift.
        LunarAtlasTracker tracker;
        const auto t0 = std::chrono::steady_clock::now();
        auto f0 = makeTexturedFrame(384, 288, 0.0, 0.0, 1);
        (void)tracker.onFrame(f0, t0);
        const auto anchor = tracker.anchorToSolvedFrame(f0, f0);
        QVERIFY(anchor.matched);
        QCOMPARE(tracker.state(), AtlasTrackState::Locked);

        double renderedDx = 0.0;
        double renderedDy = 0.0;
        int redraws = 0;
        AtlasTrackUpdate lastUpd;
        for (int i = 1; i <= 25; ++i)
        {
            auto fi = makeTexturedFrame(384, 288, 0.2 * i, 0.0, static_cast<uint64_t>(i + 1));
            lastUpd = tracker.onFrame(fi, t0 + std::chrono::milliseconds(100 + i * 200));
            QCOMPARE(lastUpd.state, AtlasTrackState::Locked);
            if (std::hypot(lastUpd.driftDx - renderedDx, lastUpd.driftDy - renderedDy) >= 0.35)
            {
                renderedDx = lastUpd.driftDx;
                renderedDy = lastUpd.driftDy;
                ++redraws;
            }
        }
        QVERIFY2(std::abs(lastUpd.driftDx - 5.0) < 0.8, qPrintable(QString("driftDx=%1").arg(lastUpd.driftDx)));
        QVERIFY2(redraws >= 8, qPrintable(QString("Expected regular subpixel redraws, got %1").arg(redraws)));
        QVERIFY2(std::hypot(lastUpd.driftDx - renderedDx, lastUpd.driftDy - renderedDy) < 0.35,
            "Rendered drift must stay within 0.35 px of live drift");

        // 2. Short clip (< 5 s): natural playback end leaves Identify Moon disabled.
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QString serPath = QDir(tmp.path()).filePath("short_moon.ser");
        {
            QFile serFile(serPath);
            QVERIFY(serFile.open(QIODevice::WriteOnly));
            SerWriter writer(serFile);
            QString err;
            const auto baseUtc = std::chrono::system_clock::now();
            auto first = makeTexturedFrame(384, 288, 0.0, 0.0, 0, baseUtc);
            QVERIFY2(writer.start(*first, "TestCam", err, true), qPrintable(err));
            for (int i = 0; i < 12; ++i)
            {
                auto fr = makeTexturedFrame(384, 288, 0.0, 0.0, static_cast<uint64_t>(i),
                    baseUtc + std::chrono::milliseconds(i * 40));
                QVERIFY2(writer.append(*fr, err), qPrintable(err));
            }
            QVERIFY2(writer.finish(err), qPrintable(err));
        }

        QCoreApplication::setOrganizationName("SeleneWatchTests");
        QCoreApplication::setApplicationName("SeleneWatchShortClipAtlasTest");
        QSettings().clear();

        MainWindow win(nullptr, tmp.path());
        auto* atlasBtn = win.findChild<QToolButton*>("workspaceAtlasButton");
        auto* startBtn = win.findChild<QPushButton*>("startButton");
        auto* stopBtn = win.findChild<QPushButton*>("stopButton");
        auto* identifyBtn = win.findChild<QPushButton*>("atlasIdentifyButton");
        QVERIFY(atlasBtn && startBtn && stopBtn && identifyBtn);

        atlasBtn->click();
        win.selectRecording(serPath);
        QTRY_VERIFY_WITH_TIMEOUT(startBtn->isEnabled(), 5000);
        startBtn->click();
        // Wait for the short (~0.5 s) clip to finish naturally.
        QTRY_VERIFY_WITH_TIMEOUT(!stopBtn->isEnabled() && startBtn->isEnabled(), 6000);
        QVERIFY2(!identifyBtn->isEnabled(), "Clips shorter than 5 s must keep Identify Moon disabled");
    }

    void followUpFixesSourceBoundaryStatusOnlineProvenanceAndCancellation()
    {
        auto makeUtc = [](int y, int mo, int d, int h, int mi, int s) {
            std::tm tm{};
            tm.tm_year = y - 1900;
            tm.tm_mon = mo - 1;
            tm.tm_mday = d;
            tm.tm_hour = h;
            tm.tm_min = mi;
            tm.tm_sec = s;
#if defined(_WIN32)
            return std::chrono::system_clock::from_time_t(_mkgmtime(&tm));
#else
            return std::chrono::system_clock::from_time_t(timegm(&tm));
#endif
        };

        const QString mapDir = defaultLunarMapDirectory();
        QVERIFY(!mapDir.isEmpty());
        auto sharedSolver = std::make_shared<LocalLunarSolver>();
        QVERIFY(sharedSolver->loadMaps(mapDir));

        const auto fullUtc = makeUtc(2018, 7, 27, 20, 14, 49);
        const LunarEphemeris fullEph = computeLunarEphemeris(fullUtc);
        const QByteArray moonB64 = sharedSolver->renderSyntheticMoonJpeg(fullEph, 220.0, 640, 640, false, 15.0, 1);
        QVERIFY(!moonB64.isEmpty());
        QImage moonImg;
        QVERIFY(moonImg.loadFromData(QByteArray::fromBase64(moonB64), "JPEG"));
        moonImg = moonImg.convertToFormat(QImage::Format_Grayscale8);
        QCOMPARE(moonImg.width(), 640);
        QCOMPARE(moonImg.height(), 640);
        QImage mirroredImg = moonImg.flipped(Qt::Horizontal);

        auto imageToFrame = [](const QImage& img, uint64_t idx, std::chrono::system_clock::time_point ts) {
            auto fr = std::make_shared<Frame>();
            fr->width = img.width();
            fr->height = img.height();
            fr->format = PixelFormat::Mono8;
            fr->significantBits = 8;
            fr->frameIndex = idx;
            fr->timestamp = ts;
            fr->testSource = false;
            fr->data.resize(static_cast<size_t>(fr->width) * fr->height);
            for (int y = 0; y < fr->height; ++y)
                std::memcpy(fr->data.data() + static_cast<size_t>(y) * fr->width, img.constScanLine(y), static_cast<size_t>(fr->width));
            return fr;
        };

        // 1. Same-window two-recording source boundary (Feature-57 P2):
        //    Recording 1 (~6.4 s) solves and keeps its overlay at natural EOF.
        //    Opening and starting a second same-size 0.75 s mirrored recording in the SAME window
        //    must clear the old solve/lock immediately and keep Identify Moon disabled through EOF.
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QString ser1 = QDir(tmp.path()).filePath("moon_long.ser");
        const QString ser2 = QDir(tmp.path()).filePath("moon_short_mirrored.ser");
        auto writeSer = [&](const QString& path, const QImage& img, int framesCount) {
            QFile f(path);
            QVERIFY(f.open(QIODevice::WriteOnly));
            SerWriter w(f);
            QString err;
            auto first = imageToFrame(img, 0, fullUtc);
            QVERIFY2(w.start(*first, "TestCam", err, false), qPrintable(err));
            for (int i = 0; i < framesCount; ++i)
            {
                auto fr = imageToFrame(img, static_cast<uint64_t>(i), fullUtc + std::chrono::milliseconds(i * 66));
                QVERIFY2(w.append(*fr, err), qPrintable(err));
            }
            QVERIFY2(w.finish(err), qPrintable(err));
        };
        writeSer(ser1, moonImg, 96);     // ~6.4 s @ 15 fps
        writeSer(ser2, mirroredImg, 4);  // ~0.26 s @ 15 fps (< 4 sampled steady frames)

        QCoreApplication::setOrganizationName("SeleneWatchTests");
        QCoreApplication::setApplicationName("SeleneWatchSourceBoundaryTest");
        QSettings().clear();
        {
            MainWindow win(nullptr, tmp.path());
            auto* atlasBtn = win.findChild<QToolButton*>("workspaceAtlasButton");
            auto* startBtn = win.findChild<QPushButton*>("startButton");
            auto* stopBtn = win.findChild<QPushButton*>("stopButton");
            auto* identifyBtn = win.findChild<QPushButton*>("atlasIdentifyButton");
            auto* solutionLbl = win.findChild<QLabel*>("atlasSolutionLabel");
            auto* statusLbl = win.findChild<QLabel*>("atlasStatusLabel");
            QVERIFY(atlasBtn && startBtn && stopBtn && identifyBtn && solutionLbl && statusLbl);

            atlasBtn->click();
            win.selectRecording(ser1);
            QTRY_VERIFY_WITH_TIMEOUT(startBtn->isEnabled(), 5000);
            startBtn->click();
            // Wait for 5 s settling and trigger Identify Moon during playback.
            QTRY_VERIFY_WITH_TIMEOUT(identifyBtn->isEnabled(), 9000);
            identifyBtn->click();
            QTRY_VERIFY2_WITH_TIMEOUT(solutionLbl->text().contains("Center:"),
                qPrintable("status=" + statusLbl->text() + " sol=" + solutionLbl->text()), 15000);
            // Let Recording 1 reach natural EOF and confirm overlay is retained for inspection.
            QTRY_VERIFY_WITH_TIMEOUT(!stopBtn->isEnabled() && startBtn->isEnabled(), 10000);
            QVERIFY2(solutionLbl->text().contains("Center:"), "Natural EOF must preserve solved overlay");

            // Now open and start Recording 2 (0.26 s mirrored, same 640x640 dimensions) in the SAME window.
            win.selectRecording(ser2);
            QTRY_VERIFY_WITH_TIMEOUT(startBtn->isEnabled() && win.findChild<QLabel*>("fileLabel")->text().contains(" frames, "), 5000);
            startBtn->click();
            QVERIFY2(!solutionLbl->text().contains("Center:"), "Starting a new recording must clear prior solve");
            QVERIFY2(!identifyBtn->isEnabled(), "Starting a new recording must disable Identify Moon immediately");
            QTest::qWait(150);
            QVERIFY2(!identifyBtn->isEnabled(), "Mirrored short recording must not inherit prior lock");
            QTRY_VERIFY_WITH_TIMEOUT(!stopBtn->isEnabled() && startBtn->isEnabled(), 6000);
            QVERIFY2(!identifyBtn->isEnabled(), "Very short recording (< 4 steady samples) must keep Identify Moon disabled at EOF");
            QVERIFY2(!statusLbl->text().contains("Locked"), qPrintable("Unexpected status: " + statusLbl->text()));
        }

        // 2. Back-to-back flash clips under constrained EventWriter memory budget (16 MiB) +
        //    explicit worksheet local_solve_status + fast immediate exit on shutdown +
        //    online SkySolver provenance check.
        QTemporaryDir evDir;
        QVERIFY(evDir.isValid());
        std::vector<QString> finishedFolders;
        EventWriter writer(this, evDir.path(), 16u * 1024u * 1024u, [&](const ClipWriteResult& res) {
            if (!res.folder.isEmpty())
                finishedFolders.push_back(res.folder);
        });
        writer.setLocalLunarSolver(sharedSolver);

        std::vector<FramePtr> clipFrames;
        for (int i = 0; i < 6; ++i)
            clipFrames.push_back(imageToFrame(moonImg, static_cast<uint64_t>(100 + i), fullUtc + std::chrono::milliseconds(i * 40)));

        for (int c = 0; c < 6; ++c)
        {
            EventClip clip;
            clip.captureSettings.target = Target::Moon;
            clip.frames = clipFrames;
            ClipTrigger tp;
            tp.kind = TriggerKind::Automatic;
            tp.change = ChangeKind::Rise;
            tp.onsetFrameIndex = clipFrames[2]->frameIndex;
            tp.triggerFrameIndex = clipFrames[3]->frameIndex;
            tp.triggerTime = clipFrames[3]->timestamp;
            tp.peakX = 320;
            tp.peakY = 320;
            tp.boxX = 316;
            tp.boxY = 316;
            tp.boxWidth = 9;
            tp.boxHeight = 9;
            // Feature-104: two of them only the faint search asked for.
            if (c == 3 || c == 4) tp.kind = TriggerKind::Faint;
            clip.triggers.push_back(tp);
            writer.submit(std::move(clip));
        }

        // All 6 clips must finish evidence writing promptly without waiting for offline solves.
        QTRY_COMPARE_WITH_TIMEOUT(static_cast<int>(finishedFolders.size()), 6, 15000);

        // Immediate fast shutdown: cancels pending/in-flight solves and stamps worksheets explicitly.
        const auto shutStart = std::chrono::steady_clock::now();
        writer.shutdown();
        const double shutSec = std::chrono::duration<double>(std::chrono::steady_clock::now() - shutStart).count();
        QVERIFY2(shutSec < 5.0, qPrintable(QString("Shutdown took %1 s").arg(shutSec)));

        auto extractSolveImages = [](const QString& path) -> QJsonObject {
            QFile f(path);
            if (!f.open(QIODevice::ReadOnly)) return {};
            const QByteArray raw = f.readAll();
            const QByteArray tag = "<script id=\"solve_images\" type=\"application/json\">";
            const qsizetype s = raw.indexOf(tag);
            const qsizetype e = raw.indexOf("</script>", s + tag.size());
            if (s < 0 || e < 0) return {};
            return QJsonDocument::fromJson(raw.mid(s + tag.size(), e - s - tag.size())).object();
        };

        int sawNonSolvedExplicitStatus = 0;
        for (const QString& folder : finishedFolders)
        {
            const QString htmlPath = QDir(folder).filePath("flash-1.html");
            QVERIFY(QFileInfo::exists(htmlPath));
            const QJsonObject si = extractSolveImages(htmlPath);
            const QString st = si.value("local_solve_status").toString();
            QVERIFY2(st == "solved" || st == "cancelled" || st == "skipped_queue_full" || st == "no_match",
                qPrintable("Unexpected local_solve_status: '" + st + "' in " + htmlPath));
            if (st == "cancelled" || st == "skipped_queue_full")
                ++sawNonSolvedExplicitStatus;
            // When the queue is full, the clip without a flash to report gives way.
            if (st == "skipped_queue_full")
            {
                QFile skipped(htmlPath);
                QVERIFY(skipped.open(QIODevice::ReadOnly));
                QVERIFY2(skipped.readAll().contains("\"faint_score\":"), qPrintable(htmlPath));
            }
        }
        QVERIFY2(sawNonSolvedExplicitStatus >= 1,
            "Expected at least one burst/shutdown clip to record skipped_queue_full or cancelled");

        // Verify online SkySolver provenance in flash_review.html does NOT label online solves as dated ephemeris.
        QFile htmlSample(QDir(finishedFolders.front()).filePath("flash-1.html"));
        QVERIFY(htmlSample.open(QIODevice::ReadOnly));
        const QString htmlText = QString::fromUtf8(htmlSample.readAll());
        QVERIFY(htmlText.contains("online service (timing provenance not reported)"));
        QVERIFY(htmlText.contains("undated_estimate:null"));
        QVERIFY(htmlText.contains("plate_solve_status:"));

        // 3. Cancellation responsiveness at stack and solver boundaries (Feature-58 P3).
        std::atomic<uint64_t> cancelGen{2};
        const MoonSolveStack abortedStack = buildMoonSolveStack(clipFrames, *clipFrames.back(), false, 30, &cancelGen, 1);
        QVERIFY(abortedStack.naturalJpegB64.isEmpty());
        QCOMPARE(abortedStack.stackedFrames, 0);

        MoonSolveStack realStack;
        realStack.width = realStack.nativeWidth = 640;
        realStack.height = realStack.nativeHeight = 640;
        realStack.naturalJpegB64 = moonB64;
        LocalLunarSolveOptions cancelOpts;
        cancelOpts.utc = fullUtc;
        cancelOpts.timestampReliable = true;
        cancelOpts.activeGeneration = &cancelGen;
        cancelOpts.expectedGeneration = 1; // Already superseded
        const LunarView cancelledView = sharedSolver->solve(realStack, cancelOpts);
        QVERIFY(!cancelledView.valid && !cancelledView.solved);
        QVERIFY(cancelledView.error.contains("cancelled", Qt::CaseInsensitive));
    }

    // Verifies local NASA LRO/LOLA topography sampling, elevation profiles, solar/terminator
    // metadata, neighbor search, inspect click mode, and Lunar-Atlas-only lock hiding.
    void featureInspectorTopographyAndGuidingLockPreference()
    {
        // 1. Catalog integrity: no duplicate feature names.
        QSet<QString> seenNames;
        for (const LunarFeature& f : lunarCatalog())
        {
            const QString n = QString::fromUtf8(f.name);
            QVERIFY2(!seenNames.contains(n), qPrintable("Duplicate catalog feature: " + n));
            seenNames.insert(n);
        }

        // 2. Nearest neighbors & solar/terminator calculations for Copernicus.
        const LunarFeature* copernicus = nullptr;
        for (const LunarFeature& f : lunarCatalog())
        {
            if (QString::fromUtf8(f.name) == "Copernicus")
            {
                copernicus = &f;
                break;
            }
        }
        QVERIFY(copernicus != nullptr);
        const auto nearby = nearestLunarFeatures(copernicus->lonDeg, copernicus->latDeg, copernicus, 3);
        QCOMPARE(static_cast<int>(nearby.size()), 3);
        QVERIFY(nearby[0].distanceKm > 50.0 && nearby[0].distanceKm <= nearby[1].distanceKm);
        QVERIFY(nearby[1].distanceKm <= nearby[2].distanceKm);
        for (const auto& nb : nearby)
        {
            QVERIFY(nb.feature != copernicus);
            QVERIFY(!nb.compass.isEmpty());
        }

        LunarView sunlitView;
        sunlitView.valid = true;
        sunlitView.hasSun = true;
        sunlitView.sunLonDeg = 40.0; // Morning Sun east of Copernicus (-20 deg)
        sunlitView.sunLatDeg = 0.0;
        const LunarFeatureSolarInfo solar = computeLunarFeatureSolarInfo(
            sunlitView, copernicus->lonDeg, copernicus->latDeg, copernicus->depthKm);
        QVERIFY(solar.hasSun);
        QVERIFY(solar.sunAltitudeDeg > 20.0 && solar.sunAltitudeDeg < 40.0);
        QCOMPARE(solar.sunCompass, QStringLiteral("E"));
        QCOMPARE(solar.shadowCompass, QStringLiteral("W"));
        QVERIFY(solar.shadowLengthKm.has_value() && *solar.shadowLengthKm > 3.0 && *solar.shadowLengthKm < 20.0);
        // Copernicus (-20 deg lon) hits local sunrise near lunar day ~9.0.
        QVERIFY(std::abs(solar.sunriseAgeDays - 9.0) < 0.3);

        // 3. NASA LRO/LOLA elevation & close-up inspection on Tycho.
        LocalLunarSolver solver;
        QString mapErr;
        QVERIFY2(solver.loadMaps({}, &mapErr), qPrintable(mapErr));
        const auto tychoElev = solver.sampleElevationKm(-11.22, -43.30);
        QVERIFY(tychoElev.has_value());
        QVERIFY(*tychoElev > -8.0 && *tychoElev < 8.0);

        const LunarFeatureSurfaceData surf = solver.inspectRegion(-11.22, -43.30, 85.0, &sunlitView, 140);
        QVERIFY(surf.valid);
        QVERIFY2(surf.reliefKm > 2.0, qPrintable(QString("Expected Tycho relief > 2 km, got %1").arg(surf.reliefKm)));
        QVERIFY(surf.maxElevationKm > surf.minElevationKm);
        QCOMPARE(static_cast<int>(surf.profileKm.size()), 65);
        QCOMPARE(surf.referenceImage.size(), QSize(140, 140));

        // 4. MainWindow Lunar Atlas inspect mode, floating card, and guiding lock visibility.
        QCoreApplication::setOrganizationName("SeleneWatchTests");
        QCoreApplication::setApplicationName("SeleneWatchAtlasInspectTest");
        QSettings().clear();
        QTemporaryDir tempOut;
        MainWindow win(nullptr, tempOut.path());
        win.resize(1280, 800);

        auto* atlasBtn = win.findChild<QToolButton*>("workspaceAtlasButton");
        auto* flashesBtn = win.findChild<QToolButton*>("workspaceFlashesButton");
        auto* preview = win.findChild<PreviewWidget*>("previewWidget");
        auto* showLockCheck = win.findChild<QCheckBox*>("atlasShowGuidingLockCheck");
        auto* popup = win.findChild<LunarFeaturePopup*>("atlasFeaturePopup");
        QVERIFY(atlasBtn && flashesBtn && preview && showLockCheck && popup);

        // Default workspace (Flashes): inspect mode off, lock overlays visible.
        QVERIFY(!preview->atlasInspectMode());
        QVERIFY(preview->showGuidingLock());
        QVERIFY(!showLockCheck->isChecked());

        // Entering Lunar Atlas enables inspect mode and defaults to a clear view.
        atlasBtn->click();
        QVERIFY(preview->atlasInspectMode());
        QVERIFY(!preview->showGuidingLock());

        // Outside Atlas the guiding box is visible even with the Atlas preference off.
        flashesBtn->click();
        QVERIFY(!preview->atlasInspectMode());
        QVERIFY(preview->showGuidingLock());

        atlasBtn->click();
        QVERIFY(preview->atlasInspectMode());
        QVERIFY(!preview->showGuidingLock());
        showLockCheck->setChecked(true);
        QVERIFY(preview->showGuidingLock());
        QVERIFY(QSettings().value("lunarAtlas/showGuidingLock").toBool());
        flashesBtn->click();
        atlasBtn->click();
        QVERIFY(preview->showGuidingLock());

        // Verify LunarFeaturePopup displays rich details and clamps inside preview bounds.
        LunarFeatureDetails details;
        details.projected.feature = copernicus;
        details.projected.position = QPointF(300.0, 200.0);
        details.projected.radiusPx = 22.0;
        details.projected.minorRatio = 0.88;
        details.projected.angularDiameterArcsec = 51.5;
        details.solar = solar;
        details.nearby = nearby;
        details.surface = surf;
        popup->setFeatureDetails(details);
        popup->positionNear(QPointF(10.0, 10.0), QRect(0, 0, 800, 600));
        QVERIFY(popup->x() >= 10 && popup->y() >= 10);
        QVERIFY(popup->geometry().right() <= 790);
        QSettings().clear();
    }

    // Feature-59 acceptance: a cold-start online solve preloads bundled NASA maps off the GUI
    // thread and populates the LRO thumbnail, LOLA profile and cursor elevation; Esc closes
    // the floating feature card even while keyboard focus stays on another control.
    void onlineSolvePreloadsTopographyAndEscDismissesPopupFromOtherControl()
    {
        QCoreApplication::setOrganizationName("SeleneWatchTests");
        QCoreApplication::setApplicationName("SeleneWatchAtlasFeature59Test");
        QSettings().clear();
        QSettings().setValue("testing/tools", true);
        QTemporaryDir tempOut;
        MainWindow win(nullptr, tempOut.path());
        win.resize(1280, 800);
        win.show();
        QTest::qWait(50);

        auto* atlasBtn = win.findChild<QToolButton*>("workspaceAtlasButton");
        auto* preview = win.findChild<PreviewWidget*>("previewWidget");
        auto* client = win.findChild<LunarAtlasClient*>();
        auto* sourceCombo = win.findChild<QComboBox*>("sourceComboBox");
        auto* startBtn = win.findChild<QPushButton*>("startButton");
        auto* stopBtn = win.findChild<QPushButton*>("stopButton");
        auto* showLockCheck = win.findChild<QCheckBox*>("atlasShowGuidingLockCheck");
        auto* thumbLbl = win.findChild<QLabel*>("atlasFeatureThumbLabel");
        auto* profileWidget = win.findChild<LunarElevationProfileWidget*>("atlasFeatureProfileWidget");
        auto* cursorLbl = win.findChild<QLabel*>("atlasCursorLabel");
        auto* popup = win.findChild<LunarFeaturePopup*>("atlasFeaturePopup");
        QVERIFY(atlasBtn && preview && client && sourceCombo && startBtn && stopBtn
            && showLockCheck && thumbLbl && profileWidget && cursorLbl && popup);

        // Select Synthetic source, switch to Lunar Atlas, and start Preview.
        const int synthIdx = sourceCombo->findData(QStringLiteral("synthetic"));
        QVERIFY(synthIdx > 0);
        sourceCombo->setCurrentIndex(synthIdx);
        atlasBtn->click();
        QTRY_VERIFY_WITH_TIMEOUT(startBtn->isEnabled(), 2000);
        startBtn->click();
        QTRY_VERIFY_WITH_TIMEOUT(!preview->image().isNull(), 5000);
        const QSize sz = preview->image().size();

        // Inject a simulated SkySolver online response without making any network request.
        LunarView onlineView;
        onlineView.valid = true;
        onlineView.solved = true;
        onlineView.verdict = QStringLiteral("verified");
        onlineView.path = QStringLiteral("online-skysolver");
        onlineView.variant = QStringLiteral("natural");
        onlineView.confidence = 0.88;
        onlineView.runnerUp = 0.12;
        onlineView.cx = sz.width() * 0.5;
        onlineView.cy = sz.height() * 0.5;
        onlineView.radiusPx = std::min(sz.width(), sz.height()) * 0.42;
        onlineView.rhoDeg = 0.0;
        onlineView.parity = 1;
        onlineView.lon0Deg = 0.0;
        onlineView.lat0Deg = 0.0;
        onlineView.scaleKmPerPx = 1737.4 / onlineView.radiusPx;
        onlineView.hasSun = true;
        onlineView.sunLonDeg = 35.0;
        onlineView.sunLatDeg = 1.0;
        onlineView.phaseName = QStringLiteral("waxing gibbous");
        onlineView.phaseFraction = 0.80;
        onlineView.waxing = true;
        onlineView.frameCenter = SelenographicCoord{0.0, 0.0};

        emit client->solveFinished(onlineView);

        // Bundled maps load off the GUI thread and automatically populate thumbnail + LOLA profile.
        QTRY_VERIFY_WITH_TIMEOUT(!thumbLbl->pixmap().isNull() && profileWidget->isVisible(), 15000);

        // Cursor readout over the solved lunar disk now includes LOLA elevation.
        emit preview->cursorFrameMoved(QPoint(sz.width() / 2, sz.height() / 2));
        QVERIFY2(cursorLbl->text().contains("Elev "), qPrintable(cursorLbl->text()));

        // Open the floating feature card via inspect click on feature 0, then move focus
        // to another control and verify window-level Esc dismisses the card cleanly.
        const auto anchor = preview->frameToWidget(QPointF(sz.width() * 0.5, sz.height() * 0.5));
        QVERIFY(anchor.has_value());
        emit preview->atlasInspectClicked(QPoint(sz.width() / 2, sz.height() / 2), *anchor, 0);
        QTRY_VERIFY_WITH_TIMEOUT(popup->isVisible(), 2000);
        auto* popupThumb = popup->findChild<QLabel*>("atlasPopupThumbLabel");
        QVERIFY(popupThumb && !popupThumb->pixmap().isNull());

        showLockCheck->setFocus(Qt::OtherFocusReason);
        QTest::qWait(20);
        QTest::keyClick(showLockCheck, Qt::Key_Escape);
        QTRY_VERIFY_WITH_TIMEOUT(!popup->isVisible(), 2000);

        if (stopBtn->isEnabled())
            stopBtn->click();
        QSettings().clear();
    }

    // Feature-61 acceptance (1): dock rows, selection, and hover stay tied to stable
    // catalog identity when the projected list shifts/reorders or edge features leave.
    void dockSelectionAndHoverStayTiedToCatalogIdentityAfterDrift()
    {
        QCoreApplication::setOrganizationName("SeleneWatchTests");
        QCoreApplication::setApplicationName("SeleneWatchAtlasFeature61DockTest");
        QSettings().clear();
        QSettings().setValue("testing/tools", true);
        QTemporaryDir tempOut;
        MainWindow win(nullptr, tempOut.path());
        win.resize(1280, 800);
        win.show();
        QTest::qWait(50);

        auto* atlasBtn = win.findChild<QToolButton*>("workspaceAtlasButton");
        auto* preview = win.findChild<PreviewWidget*>("previewWidget");
        auto* client = win.findChild<LunarAtlasClient*>();
        auto* panel = win.findChild<LunarAtlasPanel*>();
        auto* sourceCombo = win.findChild<QComboBox*>("sourceComboBox");
        auto* startBtn = win.findChild<QPushButton*>("startButton");
        auto* stopBtn = win.findChild<QPushButton*>("stopButton");
        auto* featureList = win.findChild<QListWidget*>("atlasFeatureList");
        auto* titleLbl = win.findChild<QLabel*>("atlasFeatureTitleLabel");
        auto* cursorLbl = win.findChild<QLabel*>("atlasCursorLabel");
        auto* cratersCheck = panel ? panel->findChild<QCheckBox*>() : nullptr;
        QVERIFY(atlasBtn && preview && client && panel && sourceCombo && startBtn
            && stopBtn && featureList && titleLbl && cursorLbl && cratersCheck);

        const int synthIdx = sourceCombo->findData(QStringLiteral("synthetic"));
        QVERIFY(synthIdx > 0);
        sourceCombo->setCurrentIndex(synthIdx);
        atlasBtn->click();
        QTRY_VERIFY_WITH_TIMEOUT(startBtn->isEnabled(), 2000);
        startBtn->click();
        QTRY_VERIFY_WITH_TIMEOUT(!preview->image().isNull(), 5000);
        const QSize sz = preview->image().size();

        LunarView view;
        view.valid = true;
        view.solved = true;
        view.verdict = QStringLiteral("verified");
        view.path = QStringLiteral("online-skysolver");
        view.variant = QStringLiteral("natural");
        view.confidence = 0.90;
        view.runnerUp = 0.10;
        view.cx = sz.width() * 0.5;
        view.cy = sz.height() * 0.5;
        view.radiusPx = std::min(sz.width(), sz.height()) * 0.45;
        view.rhoDeg = 0.0;
        view.parity = 1;
        view.lon0Deg = 0.0;
        view.lat0Deg = 0.0;
        view.scaleKmPerPx = 1737.4 / view.radiusPx;
        view.hasSun = true;
        view.sunLonDeg = 35.0;
        view.sunLatDeg = 0.0;
        view.frameCenter = SelenographicCoord{0.0, 0.0};

        emit client->solveFinished(view);
        QTRY_VERIFY_WITH_TIMEOUT(featureList->count() >= 10, 3000);

        // Find a landing site (will stay when Craters are toggled off) and a crater
        // (will vanish when Craters are toggled off) from the dock list rows.
        const LunarFeature* keptFeature = nullptr;
        const LunarFeature* vanishedFeature = nullptr;
        int hoverCraterIdx = -1;
        int keptInitialRow = -1;
        for (int r = 0; r < featureList->count(); ++r)
        {
            const auto* f = reinterpret_cast<const LunarFeature*>(
                featureList->item(r)->data(Qt::UserRole).value<quintptr>());
            if (!f) continue;
            if (!keptFeature && f->kind == LunarFeatureKind::Mare)
            {
                keptFeature = f;
                keptInitialRow = r;
            }
            if (!vanishedFeature && f->kind == LunarFeatureKind::Crater)
            {
                vanishedFeature = f;
                hoverCraterIdx = r;
            }
        }
        QVERIFY(keptFeature && vanishedFeature && hoverCraterIdx >= 0 && keptInitialRow >= 0);

        // Hover the crater and verify cursor readout names it.
        emit preview->atlasFeatureHovered(hoverCraterIdx);
        emit preview->cursorFrameMoved(QPoint(sz.width() / 2, sz.height() / 2));
        QVERIFY2(cursorLbl->text().contains(QString::fromUtf8(vanishedFeature->name)),
            qPrintable(cursorLbl->text()));

        // Select the crater in the dock list so it is the active Feature info item.
        featureList->setCurrentRow(hoverCraterIdx);
        QVERIFY2(titleLbl->text().startsWith(QString::fromUtf8(vanishedFeature->name)),
            qPrintable(titleLbl->text()));

        // Hide Craters: the vanished crater leaves the projection, shifting later indices.
        // Stationary cursor must NOT highlight a different replacement feature at the old index,
        // and the vanished selection must clear Feature info cleanly.
        for (QCheckBox* cb : panel->findChildren<QCheckBox*>())
        {
            if (cb->text() == "Craters")
            {
                cb->setChecked(false);
                break;
            }
        }
        QCOMPARE(titleLbl->text(), QStringLiteral("No feature selected"));
        emit preview->cursorFrameMoved(QPoint(sz.width() / 2, sz.height() / 2));
        QVERIFY2(!cursorLbl->text().contains("near "),
            qPrintable("Stationary cursor should not highlight a replacement feature: " + cursorLbl->text()));

        // Emitting a stale dock selection for the vanished crater cannot open its replacement.
        emit panel->featureListSelected(vanishedFeature);
        QCOMPARE(titleLbl->text(), QStringLiteral("No feature selected"));

        // Selecting the kept mare row opens that exact catalog feature after list reordering/shrink.
        int keptNewRow = -1;
        for (int r = 0; r < featureList->count(); ++r)
        {
            const auto* f = reinterpret_cast<const LunarFeature*>(
                featureList->item(r)->data(Qt::UserRole).value<quintptr>());
            if (f == keptFeature)
            {
                keptNewRow = r;
                break;
            }
        }
        QVERIFY(keptNewRow >= 0);
        featureList->setCurrentRow(keptNewRow);
        QVERIFY2(titleLbl->text().startsWith(QString::fromUtf8(keptFeature->name)),
            qPrintable(titleLbl->text()));

        // Hover the kept mare, then toggle Landing sites (priority 10000+, shifting every
        // mare's index in lunarAtlasFeatures_): stationary hover must still resolve to
        // keptFeature, never jumping to another feature.
        emit preview->atlasFeatureHovered(keptNewRow);
        for (QCheckBox* cb : panel->findChildren<QCheckBox*>())
        {
            if (cb->text() == "Landing sites")
            {
                cb->setChecked(false);
                break;
            }
        }
        int shiftedRow = -1;
        for (int r = 0; r < featureList->count(); ++r)
        {
            const auto* f = reinterpret_cast<const LunarFeature*>(
                featureList->item(r)->data(Qt::UserRole).value<quintptr>());
            if (f == keptFeature)
            {
                shiftedRow = r;
                break;
            }
        }
        QVERIFY(shiftedRow >= 0 && shiftedRow != keptNewRow);
        emit preview->cursorFrameMoved(QPoint(sz.width() / 2, sz.height() / 2));
        QVERIFY2(cursorLbl->text().contains(QString::fromUtf8(keptFeature->name)),
            qPrintable("Hover should stay on keptFeature across index shift: " + cursorLbl->text()));

        if (stopBtn->isEnabled())
            stopBtn->click();
        QSettings().clear();
    }

    // Feature-61 acceptance (2): a failed bundled map preload surfaces an actionable message
    // under Feature info, does not spin per frame, and retries cleanly on the next solve
    // once the DEM is restored in a disposable scratch map copy.
    void failedOnlineMapPreloadReportsErrorAndRetriesOnNextSolve()
    {
        const QString realMapDir = defaultLunarMapDirectory();
        QVERIFY2(!realMapDir.isEmpty(), "Bundled NASA lunar maps required for scratch copy test.");

        QTemporaryDir scratchMaps;
        QVERIFY(scratchMaps.isValid());
        const QString realAlb = QDir(realMapDir).filePath("lunar_albedo.jpg");
        const QString realDem = QDir(realMapDir).filePath("lunar_dem.png");
        const QString scratchAlb = QDir(scratchMaps.path()).filePath("lunar_albedo.jpg");
        const QString scratchDem = QDir(scratchMaps.path()).filePath("lunar_dem.png");
        QVERIFY(QFile::copy(realAlb, scratchAlb));
        {
            QFile corruptDem(scratchDem);
            QVERIFY(corruptDem.open(QIODevice::WriteOnly));
            corruptDem.write("not-a-valid-png");
        }

        QCoreApplication::setOrganizationName("SeleneWatchTests");
        QCoreApplication::setApplicationName("SeleneWatchAtlasFeature61RetryTest");
        QSettings().clear();
        QSettings().setValue("testing/tools", true);
        QTemporaryDir tempOut;
        MainWindow win(nullptr, tempOut.path());
        win.setLunarMapDirectory(scratchMaps.path());
        win.resize(1280, 800);
        win.show();
        QTest::qWait(50);

        auto* atlasBtn = win.findChild<QToolButton*>("workspaceAtlasButton");
        auto* preview = win.findChild<PreviewWidget*>("previewWidget");
        auto* client = win.findChild<LunarAtlasClient*>();
        auto* sourceCombo = win.findChild<QComboBox*>("sourceComboBox");
        auto* startBtn = win.findChild<QPushButton*>("startButton");
        auto* stopBtn = win.findChild<QPushButton*>("stopButton");
        auto* thumbLbl = win.findChild<QLabel*>("atlasFeatureThumbLabel");
        auto* profileWidget = win.findChild<LunarElevationProfileWidget*>("atlasFeatureProfileWidget");
        auto* topoNoteLbl = win.findChild<QLabel*>("atlasTopographyNoteLabel");
        auto* cursorLbl = win.findChild<QLabel*>("atlasCursorLabel");
        QVERIFY(atlasBtn && preview && client && sourceCombo && startBtn && stopBtn
            && thumbLbl && profileWidget && topoNoteLbl && cursorLbl);

        const int synthIdx = sourceCombo->findData(QStringLiteral("synthetic"));
        QVERIFY(synthIdx > 0);
        sourceCombo->setCurrentIndex(synthIdx);
        atlasBtn->click();
        QTRY_VERIFY_WITH_TIMEOUT(startBtn->isEnabled(), 2000);
        startBtn->click();
        QTRY_VERIFY_WITH_TIMEOUT(!preview->image().isNull(), 5000);
        const QSize sz = preview->image().size();

        LunarView onlineView;
        onlineView.valid = true;
        onlineView.solved = true;
        onlineView.verdict = QStringLiteral("verified");
        onlineView.path = QStringLiteral("online-skysolver");
        onlineView.variant = QStringLiteral("natural");
        onlineView.confidence = 0.89;
        onlineView.runnerUp = 0.11;
        onlineView.cx = sz.width() * 0.5;
        onlineView.cy = sz.height() * 0.5;
        onlineView.radiusPx = std::min(sz.width(), sz.height()) * 0.42;
        onlineView.rhoDeg = 0.0;
        onlineView.parity = 1;
        onlineView.lon0Deg = 0.0;
        onlineView.lat0Deg = 0.0;
        onlineView.scaleKmPerPx = 1737.4 / onlineView.radiusPx;
        onlineView.hasSun = true;
        onlineView.sunLonDeg = 35.0;
        onlineView.sunLatDeg = 1.0;
        onlineView.frameCenter = SelenographicCoord{0.0, 0.0};

        // 1. First online solve with corrupt DEM surfaces an actionable topography error.
        emit client->solveFinished(onlineView);
        QTRY_VERIFY_WITH_TIMEOUT(topoNoteLbl->isVisible(), 8000);
        QVERIFY2(topoNoteLbl->text().contains("Topography unavailable", Qt::CaseInsensitive)
            && topoNoteLbl->text().contains("retry", Qt::CaseInsensitive),
            qPrintable(topoNoteLbl->text()));
        QVERIFY(thumbLbl->pixmap().isNull());

        // 2. Restore the valid DEM in the scratch folder; topography stays idle until next solve.
        QVERIFY(QFile::remove(scratchDem));
        QVERIFY(QFile::copy(realDem, scratchDem));
        QTest::qWait(250);
        QVERIFY(thumbLbl->pixmap().isNull());

        // 3. Second accepted online solve retries once and populates close-up, profile, and cursor elevation.
        emit client->solveFinished(onlineView);
        QTRY_VERIFY_WITH_TIMEOUT(!thumbLbl->pixmap().isNull() && profileWidget->isVisible(), 15000);
        QVERIFY(!topoNoteLbl->isVisible());
        emit preview->cursorFrameMoved(QPoint(sz.width() / 2, sz.height() / 2));
        QVERIFY2(cursorLbl->text().contains("Elev "), qPrintable(cursorLbl->text()));

        if (stopBtn->isEnabled())
            stopBtn->click();
        QSettings().clear();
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
            // Wait for the 5-second steady settle before Identify Moon enables.
            QTRY_VERIFY_WITH_TIMEOUT(identifyBtn->isEnabled(), 12000);
            identifyBtn->click();
            QTRY_VERIFY2_WITH_TIMEOUT(solutionLbl->text().contains("Center:"),
                qPrintable(tag + " -> status=" + statusLbl->text() + " solution=" + solutionLbl->text()), 25000);
            QTest::qWait(300);
            if (!outDir.isEmpty())
            {
                QDir().mkpath(outDir);
                win.grab().save(outDir + "/" + tag + "_lunar_atlas.png");
            }
            if (tag == "Moon_171311_ser")
            {
                auto* recBtn = win.findChild<QPushButton*>("recordButton");
                auto* recFrames = win.findChild<QSpinBox*>("recordFramesSpinBox");
                auto* saveOpt = win.findChild<QCheckBox*>("atlasSaveWithRecordingCheck");
                QVERIFY(recBtn && recFrames && saveOpt);
                QVERIFY(saveOpt->isChecked());
                recFrames->setValue(10);
                QTRY_VERIFY_WITH_TIMEOUT(recBtn->isEnabled(), 5000);
                recBtn->click();
                const QDir recRoot(QDir(tempOut.path()).filePath("recordings"));
                QTRY_VERIFY_WITH_TIMEOUT(recRoot.exists() && !recRoot.entryList(QDir::Dirs | QDir::NoDotAndDotDot).isEmpty(), 10000);
                const QString recName = recRoot.entryList(QDir::Dirs | QDir::NoDotAndDotDot).first();
                const QDir recDir(recRoot.filePath(recName));
                QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(recDir.filePath("lunar_atlas_overlay.png"))
                    && QFileInfo::exists(recDir.filePath("lunar_atlas.txt"))
                    && QFileInfo::exists(recDir.filePath("lunar_atlas.json")), 10000);
                if (!outDir.isEmpty())
                {
                    QFile::remove(outDir + "/recorded_lunar_atlas_overlay.png");
                    QFile::remove(outDir + "/recorded_lunar_atlas.txt");
                    QFile::remove(outDir + "/recorded_lunar_atlas.json");
                    QFile::copy(recDir.filePath("lunar_atlas_overlay.png"), outDir + "/recorded_lunar_atlas_overlay.png");
                    QFile::copy(recDir.filePath("lunar_atlas.txt"), outDir + "/recorded_lunar_atlas.txt");
                    QFile::copy(recDir.filePath("lunar_atlas.json"), outDir + "/recorded_lunar_atlas.json");
                }
            }
            qInfo().noquote() << "[LIVE ATLAS]" << tag << "=>" << statusLbl->text() << "|" << solutionLbl->text().replace('\n', " ; ");
            if (stopBtn->isEnabled())
                stopBtn->click();
            else if (auto* clearBtn = win.findChild<QPushButton*>("atlasClearButton"))
                clearBtn->click();
            QTest::qWait(200);
        }
    }

    void lunarFloatStackerAlignsDestripesAndSolves()
    {
        // Synthetic dark-side earthshine disk with bright saturated crescent,
        // subtle sub-pixel drift, and vertical CMOS column banding.
        const auto utc = std::chrono::system_clock::time_point{
            std::chrono::milliseconds{QDateTime::fromString("2026-12-13T16:24:00Z", Qt::ISODate).toMSecsSinceEpoch()}};
        LocalLunarSolver solver;
        const LunarEphemeris eph = computeLunarEphemeris(utc);
        const QByteArray albedoJpg = QByteArray::fromBase64(
            solver.renderSyntheticMoonJpeg(eph, 230.0, 640, 480, false, 18.0, 1));
        QVERIFY(!albedoJpg.isEmpty());
        const QImage base = QImage::fromData(albedoJpg).convertToFormat(QImage::Format_Grayscale8);
        QVERIFY(!base.isNull());

        LunarFloatStacker stacker(16);
        for (int i = 0; i < 16; ++i)
        {
            const double dx = 0.25 * (i - 8);
            const double dy = -0.15 * (i - 8);
            Frame f;
            f.width = base.width();
            f.height = base.height();
            f.format = PixelFormat::Mono8;
            f.significantBits = 8;
            f.timestamp = utc + std::chrono::milliseconds(i * 33);
            f.timestampKnown = true;
            f.data.resize(static_cast<size_t>(f.width) * f.height);
            for (int y = 0; y < f.height; ++y)
            {
                const int sy = std::clamp(static_cast<int>(std::lround(y - dy)), 0, f.height - 1);
                const uint8_t* src = base.constScanLine(sy);
                uint8_t* dst = f.data.data() + static_cast<size_t>(y) * f.width;
                for (int x = 0; x < f.width; ++x)
                {
                    const int sx = std::clamp(static_cast<int>(std::lround(x - dx)), 0, f.width - 1);
                    // Compress earthshine into [14..52] ADU, add CMOS column stripe + saturated crescent wedge.
                    int v = 14 + (src[sx] * 38) / 255;
                    if ((x % 17) == 0) v += 5;
                    if ((x % 19) == 0) v -= 4;
                    if (x < 95 && src[sx] > 5) v = 255;
                    dst[x] = static_cast<uint8_t>(std::clamp(v, 0, 255));
                }
            }
            QVERIFY(stacker.addFrame(f, dx, dy));
        }
        QVERIFY(stacker.isFull());
        const MoonSolveStack stack = stacker.finalize(/*includeGlareFlat=*/true);
        QVERIFY(!stack.flatJpegB64.isEmpty());
        LocalLunarSolveOptions opts;
        opts.utc = utc;
        opts.timestampReliable = true;
        opts.allowHighResShaded = false;
        opts.allowAlbedoFallback = true;
        opts.allowBlindPhaseFallback = false;
        const LunarView lv = solver.solve(stack, opts);
        QVERIFY2(lv.valid && isAcceptableLunarSolution(lv),
            qPrintable(QString("expected valid solve, got err=%1 conf=%2 run=%3 path=%4 var=%5")
                .arg(lv.error).arg(lv.confidence).arg(lv.runnerUp).arg(lv.path, lv.variant)));
    }

    // A large sensor is stacked at the size limit of the solver. Its positions
    // still are pixels of the camera, also when the Moon drifts meanwhile.
    void aLargeSensorIsStackedSmallAndKeepsItsPositions()
    {
        const auto utc = std::chrono::system_clock::time_point{
            std::chrono::milliseconds{QDateTime::fromString("2026-12-13T16:24:00Z", Qt::ISODate).toMSecsSinceEpoch()}};
        LocalLunarSolver solver;
        const LunarEphemeris eph = computeLunarEphemeris(utc);
        const QImage moon = QImage::fromData(QByteArray::fromBase64(
            solver.renderSyntheticMoonJpeg(eph, 800.0, 2700, 2100, false))).convertToFormat(QImage::Format_Grayscale8);
        QCOMPARE(moon.size(), QSize(2700, 2100));
        for (const auto bayer : {BayerPattern::None, BayerPattern::RGGB})
        {
            LunarFloatStacker stacker(8);
            for (int i = 0; i < 8; ++i)
            {
                Frame f;
                f.width = 2560;
                f.height = 1920;
                f.format = PixelFormat::Mono8;
                f.significantBits = 8;
                f.bayer = bayer;
                f.timestamp = utc;
                f.timestampKnown = true;
                f.data.resize(static_cast<size_t>(f.width) * f.height);
                const int drift = 6 * i; // To the right and down, on the camera.
                for (int y = 0; y < f.height; ++y)
                    for (int x = 0; x < f.width; ++x)
                    {
                        int v = moon.constScanLine(y + 130 - drift)[x + 90 - drift];
                        if (bayer != BayerPattern::None && (x + y) % 2 == 0) v = v * (x % 2 ? 5 : 7) / 10;
                        f.data[static_cast<size_t>(y) * f.width + x] = static_cast<uint8_t>(v);
                    }
                QVERIFY(stacker.addFrame(f, drift, drift));
            }
            const MoonSolveStack stack = stacker.finalize();
            QCOMPARE(QSize(stack.width, stack.height), QSize(1280, 960));
            QCOMPARE(QSize(stack.nativeWidth, stack.nativeHeight), QSize(2560, 1920));
            LocalLunarSolveOptions opts;
            opts.utc = utc;
            opts.timestampReliable = true;
            opts.allowHighResShaded = false;
            const LunarView lv = solver.solve(stack, opts);
            QVERIFY2(isAcceptableLunarSolution(lv), qPrintable(lv.error));
            // Where a crater is drawn, and where the solution puts it.
            LunarView drawn = lv;
            drawn.cx = 1350 - 90;
            drawn.cy = 1050 - 130;
            drawn.radiusPx = 800;
            drawn.rhoDeg = 0;
            drawn.lon0Deg = eph.lon0Deg;
            drawn.lat0Deg = eph.lat0Deg;
            for (const auto& [lon, lat] : {std::pair{-20.1, 9.6}, std::pair{-11.2, -43.3}, std::pair{59.1, 17.0}})
            {
                const auto expected = drawn.project(lon, lat), found = lv.project(lon, lat);
                QVERIFY(expected && found);
                const double off = std::hypot(found->x() - expected->x(), found->y() - expected->y());
                QVERIFY2(off < 3.0, qPrintable(QString("%1 px at %2, %3").arg(off).arg(lon).arg(lat)));
            }
        }
    }

    // Faint earthshine at the limb through a long telescope, where the solver
    // finds the limb first. A place must be right within the error that a
    // report states, whatever the exact scale of the picture is.
    void aCloseUpAtTheLimbIsAsExactAsItsReportsSay()
    {
        const auto utc = std::chrono::system_clock::time_point{
            std::chrono::milliseconds{QDateTime::fromString("2026-12-16T16:54:00Z", Qt::ISODate).toMSecsSinceEpoch()}};
        LocalLunarSolver solver;
        const LunarEphemeris eph = computeLunarEphemeris(utc);
        constexpr int side = 3700, width = 1280, height = 960;
        for (const double radius : {1655.0, 1680.0, 1705.0})
        {
            const QImage moon = QImage::fromData(QByteArray::fromBase64(
                solver.renderSyntheticMoonJpeg(eph, radius, side, side, false, 78.4))).convertToFormat(QImage::Format_Grayscale8);
            QCOMPARE(moon.size(), QSize(side, side));
            const QPoint corner(side / 2 - 695, side / 2 + static_cast<int>(radius) - 872);
            std::mt19937 random(7);
            std::normal_distribution<float> noise(0.0f, 4.0f);
            // The sky, the faint earthlit disk, the glare of the sunlit side and
            // the stripes of a camera, about as in a real recording, and a limb
            // that is soft from the moving air.
            std::vector<float> stripes(width), picture(static_cast<size_t>(width) * height);
            for (float& stripe : stripes) stripe = noise(random) / 4.0f;
            for (int y = 0; y < height; ++y)
            {
                const uint8_t* line = moon.constScanLine(corner.y() + y) + corner.x();
                for (int x = 0; x < width; ++x)
                    picture[static_cast<size_t>(y) * width + x] = 23.0f + (line[x] > 6 ? 1.5f + 0.008f * line[x] : 0.0f)
                        + 7.0f * std::exp(-std::hypot(x - 850.0f, static_cast<float>(y)) / 500.0f) + stripes[x] + noise(random) / 4.0f;
            }
            cv::Mat soft(height, width, CV_32F, picture.data());
            cv::GaussianBlur(soft, soft, cv::Size(), 4.0);
            LunarFloatStacker stacker(40);
            for (int i = 0; i < 40; ++i)
            {
                Frame f;
                f.width = width;
                f.height = height;
                f.format = PixelFormat::Mono8;
                f.significantBits = 8;
                f.timestamp = utc;
                f.timestampKnown = true;
                f.data.resize(static_cast<size_t>(width) * height);
                for (int y = 0; y < height; ++y)
                {
                    for (int x = 0; x < width; ++x)
                        f.data[static_cast<size_t>(y) * width + x] = static_cast<uint8_t>(std::clamp(picture[static_cast<size_t>(y) * width + x] + noise(random), 0.0f, 255.0f));
                }
                QVERIFY(stacker.addFrame(f, 0, 0));
            }
            LocalLunarSolveOptions opts;
            opts.utc = utc;
            opts.timestampReliable = true;
            opts.allowHighResShaded = false;
            opts.allowBlindPhaseFallback = false;
            opts.arcsecPerPixel = 0.545;
            const LunarView found = solver.solve(stacker.finalize(true), opts);
            QVERIFY2(isAcceptableLunarSolution(found), qPrintable(found.error));
            QCOMPARE(found.path, QString("local-limb-albedo"));
            LunarView drawn = found;
            drawn.cx = side / 2 - corner.x();
            drawn.cy = side / 2 - corner.y();
            drawn.radiusPx = radius;
            drawn.rhoDeg = 78.4;
            drawn.lon0Deg = eph.lon0Deg;
            drawn.lat0Deg = eph.lat0Deg;
            for (const QPoint at : {QPoint(266, 261), QPoint(144, 111), QPoint(640, 480), QPoint(1150, 100), QPoint(1150, 480)})
            {
                const auto is = drawn.unproject(at.x(), at.y()), said = found.unproject(at.x(), at.y());
                QVERIFY(is && said);
                const double off = lunarSurfaceDistanceKm(is->lonDeg, is->latDeg, said->lonDeg, said->latDeg);
                QVERIFY2(off <= lunarPositionErrorKm(found), qPrintable(QString("%1 km off at %2, %3 with a radius of %4 px").arg(off).arg(at.x()).arg(at.y()).arg(radius)));
            }
        }
    }

    void lockedLunarSolveSkipsPostClipAfterSolve()
    {
        QTemporaryDir flashDir;
        QVERIFY(flashDir.isValid());
        const auto utc = std::chrono::sys_days{std::chrono::year{2026} / 12 / 16}
            + std::chrono::hours{16} + std::chrono::minutes{4};

        EventClip clip;
        clip.captureSettings.target = Target::Moon;
        clip.site.latitudeDeg = 40.0;
        clip.site.longitudeDeg = 20.0;
        clip.stream.liveExposureSeconds = 0.030;
        for (int i = 0; i < 10; ++i)
        {
            auto f = std::make_shared<Frame>();
            f->width = 360;
            f->height = 280;
            f->format = PixelFormat::Mono8;
            f->significantBits = 8;
            f->frameIndex = static_cast<uint64_t>(i);
            f->timestamp = utc + std::chrono::milliseconds(i * 30);
            f->timestampKnown = true;
            f->data.assign(static_cast<size_t>(f->width) * f->height, 25);
            clip.frames.push_back(std::move(f));
        }

        ClipTrigger tp;
        tp.kind = TriggerKind::Automatic;
        tp.change = ChangeKind::Rise;
        tp.onsetFrameIndex = 4;
        tp.triggerFrameIndex = 5;
        tp.triggerTime = clip.frames[5]->timestamp;
        tp.peakX = 180;
        tp.peakY = 140;
        tp.boxX = 176;
        tp.boxY = 136;
        tp.boxWidth = 9;
        tp.boxHeight = 9;
        tp.stabilizationState = StabilizationState::Locked;
        tp.sensorDx = 12.0;
        tp.sensorDy = -3.0;
        tp.stabilizationDx = 0.25;
        tp.stabilizationDy = -0.25;
        clip.triggers.push_back(tp);

        clip.number = 7;

        LockedLunarSolve locked;
        locked.view.valid = true;
        locked.view.solved = true;
        locked.view.path = QStringLiteral("local-albedo");
        locked.view.confidence = 0.62;
        locked.view.cx = 180.0;
        locked.view.cy = 140.0;
        locked.view.radiusPx = 400.0;
        locked.view.rhoDeg = 12.0;
        locked.view.parity = 1;
        locked.view.scaleKmPerPx = 1737.4 / 400.0;
        locked.baseSensorDx = 10.0;
        locked.baseSensorDy = -5.0;
        locked.solvedAtUtc = utc;

        PendingFlashSolve pending;
        QString lockedNote;
        const QString photNote = writeFlashPhotometry(
            QDir(flashDir.path()), clip, nullptr, &pending, nullptr, &locked, &lockedNote);
        QVERIFY2(photNote.contains("1 flash analysis"), qPrintable(photNote));
        QVERIFY2(pending.htmlPaths.isEmpty(), "Locked pre-solve must skip post-clip after-solve queue");
        QVERIFY2(lockedNote.startsWith("locked lat=") && lockedNote.contains("lon="), qPrintable(lockedNote));

        QFile htmlFile(QDir(flashDir.path()).filePath("flash-1.html"));
        QVERIFY(htmlFile.open(QIODevice::ReadOnly));
        const QString html = QString::fromUtf8(htmlFile.readAll());
        QVERIFY2(html.contains("\"local_solve_status\":\"solved\""), "Expected solved status in flash-1.html");
        QVERIFY2(html.contains("\"path\":\"local-locked\""), "Expected local-locked path in flash-1.html");

        // The clip's outcome is ready at once, with the position from the lock.
        QCOMPARE(pending.outcome.clipNumber, uint64_t{7});
        QCOMPARE(pending.outcome.flashes.size(), size_t{1});
        const SolvedFlash outcome = pending.outcome.flashes.front();
        QVERIFY(outcome.solved);
        QCOMPARE(outcome.captureUtc, std::optional(tp.triggerTime));

        // Feature-104: a find of the faint search gets the same page and place,
        // and its aperture follows its own width. Feature-126: the group gets it
        // like any other flash, with the score and the frames of the search.
        {
            EventClip faintClip = clip;
            ClipTrigger& find = faintClip.triggers.front();
            find.kind = TriggerKind::Faint;
            find.faint = {.id = 1, .frameIndex = 5, .timestamp = tp.triggerTime, .x = 180, .y = 140, .score = 9.4, .widthPixels = 5.5, .framesLit = 2,
                .litBefore = std::chrono::milliseconds{33}};
            QTemporaryDir faintDir;
            PendingFlashSolve faintPending;
            QString faintNote;
            QVERIFY(writeFlashPhotometry(QDir(faintDir.path()), faintClip, nullptr, &faintPending, nullptr, &locked, &faintNote)
                .contains("1 flash analysis"));
            QCOMPARE(faintNote, lockedNote);
            QVERIFY(faintPending.htmlPaths.isEmpty());
            QCOMPARE(faintPending.outcome.flashes.size(), size_t{1});
            const SolvedFlash found = faintPending.outcome.flashes.front();
            QVERIFY(found.solved);
            QCOMPARE(found.captureUtc, std::optional(tp.triggerTime - std::chrono::milliseconds{33})); // Its first lit frame.
            QCOMPARE(found.latitudeDeg, outcome.latitudeDeg);
            QCOMPARE(found.frameCount, 2);
            QCOMPARE(found.peakSigma, 9.4);

            // One with too few frames after it has its page, and no group hears of it.
            EventClip lastClip = faintClip;
            lastClip.triggers.front().faint.endedAfter = 8;
            QTemporaryDir lastDir;
            PendingFlashSolve lastPending;
            QVERIFY(writeFlashPhotometry(QDir(lastDir.path()), lastClip, nullptr, &lastPending, nullptr, &locked, &faintNote)
                .contains("1 flash analysis"));
            QVERIFY(lastPending.outcome.flashes.empty());

            // When the live detection saw something in the same moment, its
            // measure stands: the two are on different scales.
            EventClip both = faintClip;
            both.triggers.push_back(clip.triggers.front());
            both.triggers.back().peakSigma = 7;
            QTemporaryDir bothDir;
            PendingFlashSolve bothPending;
            (void)writeFlashPhotometry(QDir(bothDir.path()), both, nullptr, &bothPending, nullptr, &locked, &faintNote);
            QCOMPARE(bothPending.outcome.flashes.size(), size_t{1});
            QCOMPARE(bothPending.outcome.flashes.front().peakSigma, 7.0);
            QFile page(QDir(faintDir.path()).filePath("flash-1.html"));
            QVERIFY(page.open(QIODevice::ReadOnly));
            const QByteArray faintHtml = page.readAll();
            QVERIFY(faintHtml.contains("\"path\":\"local-locked\"") && faintHtml.contains("\"faint_score\":9.4"));
            QVERIFY(faintHtml.contains("\"aperture_radius_px\":5"));
        }

        // SkySolver's limits are lower than the local solver's, so its lock is
        // good with a confidence that a local one would not be. Without the
        // solver's own name the clip would be solved, and reported, again.
        LockedLunarSolve weak = locked;
        weak.view.confidence = 0.20;
        weak.view.verdict = QStringLiteral("verified");
        QVERIFY(!isAcceptableLunarSolution(weak.view));
        weak.view.path = QStringLiteral("cascade");
        QVERIFY(isAcceptableLunarSolution(weak.view));
        PendingFlashSolve withWeak;
        QTemporaryDir weakDir;
        QVERIFY(!writeFlashPhotometry(QDir(weakDir.path()), clip, nullptr, &withWeak, nullptr, &weak).isEmpty());
        QVERIFY(withWeak.htmlPaths.isEmpty());
        QVERIFY(withWeak.outcome.flashes.size() == 1 && withWeak.outcome.flashes.front().solved);
        QFile weakFile(QDir(weakDir.path()).filePath("flash-1.html"));
        QVERIFY(weakFile.open(QIODevice::ReadOnly));
        const QByteArray weakHtml = weakFile.readAll();
        QVERIFY(weakHtml.contains("\"path\":\"skysolver-locked\""));
        QVERIFY(weakHtml.contains("\"service\":\"SkySolver\""));

        // A group is told about the strongest real flash of each moment.
        const auto flashesOf = [&](std::vector<ClipTrigger> triggers) {
            clip.triggers = std::move(triggers);
            QTemporaryDir dir;
            PendingFlashSolve result;
            (void)writeFlashPhotometry(QDir(dir.path()), clip, nullptr, &result, nullptr, &locked);
            return result.outcome.flashes;
        };
        ClipTrigger drawn = tp;
        drawn.testFlash = true;
        drawn.triggerFrameIndex = 3;
        drawn.triggerTime = clip.frames[3]->timestamp;
        drawn.peakX = 60;
        ClipTrigger continued = drawn;
        continued.testFlash = false;
        continued.continuesPreviousClip = true;
        for (const ClipTrigger& other : {drawn, continued})
        {
            QVERIFY(flashesOf({other}).empty());
            for (const auto& both : {std::vector{other, tp}, std::vector{tp, other}})
            {
                const auto real = flashesOf(both);
                QCOMPARE(real.size(), size_t{1});
                QVERIFY(real[0].solved);
                QCOMPARE(real[0].captureUtc, std::optional(tp.triggerTime));
                QCOMPARE(real[0].longitudeDeg, outcome.longitudeDeg);
            }
        }

        // The Moon moves by (6, 4) pixels between the moments, and the flash
        // with it, so both have the same place. A weaker spot comes first.
        std::mt19937 random(97);
        cv::Mat ground(360, 460, CV_8U);
        for (int y = 0; y < ground.rows; ++y)
            for (int x = 0; x < ground.cols; ++x) ground.at<uchar>(y, x) = static_cast<uchar>(random() % 200);
        cv::GaussianBlur(ground, ground, {}, 4);
        for (size_t i = 0; i < clip.frames.size(); ++i)
        {
            auto moved = std::make_shared<Frame>(*clip.frames[i]);
            const int dx = i < 7 ? 0 : 6, dy = i < 7 ? 0 : 4;
            for (int y = 0; y < moved->height; ++y)
                for (int x = 0; x < moved->width; ++x)
                    moved->data[static_cast<size_t>(y) * moved->width + x] = ground.at<uchar>(y + 40 - dy, x + 50 - dx);
            clip.frames[i] = moved;
        }
        const auto at = [&](size_t frame, uint64_t moment, int x, int y, double sigma) {
            ClipTrigger t = tp;
            t.triggerFrameIndex = frame;
            t.momentFrame = moment;
            t.triggerTime = clip.frames[frame]->timestamp;
            t.intervalTime = clip.frames[frame]->intervalTime();
            t.peakX = x;
            t.peakY = y;
            t.peakSigma = sigma;
            return t;
        };
        const auto moments = flashesOf({at(4, 4, 100, 90, 8), at(5, 4, 180, 140, 12), at(8, 8, 186, 144, 9)});
        QCOMPARE(moments.size(), size_t{2});
        QVERIFY(moments[0].solved && moments[1].solved);
        QCOMPARE(moments[0].momentFrame, uint64_t{4});
        QCOMPARE(moments[1].momentFrame, uint64_t{8});
        QCOMPARE(moments[0].delay, std::chrono::nanoseconds(std::chrono::milliseconds(30)));
        QCOMPARE(moments[0].captureUtc, std::optional(clip.frames[5]->timestamp));
        QVERIFY(std::abs(moments[0].latitudeDeg - moments[1].latitudeDeg) < 0.1);
        QVERIFY(std::abs(moments[0].longitudeDeg - moments[1].longitudeDeg) < 0.1);
    }

    void benchmarkRealEarthshineSessions()
    {
        const QString s1 = qEnvironmentVariable("SELENEWATCH_BENCH_S1");
        const QString s2 = qEnvironmentVariable("SELENEWATCH_BENCH_S2");
        if (s1.isEmpty() && s2.isEmpty())
            QSKIP("SELENEWATCH_BENCH_S1 / S2 not set");

        LocalLunarSolver solver;
        QVERIFY(solver.loadMaps());
        auto benchDir = [&](const QString& clipsDir, const QString& tag, std::optional<double> arcsecPerPx) {
            if (clipsDir.isEmpty()) return;
            const QDir root(clipsDir);
            const QStringList entries = root.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
            int tested = 0, solved = 0;
            for (const QString& name : entries)
            {
                if (tested >= 5) break;
                const QString serPath = root.filePath(name + "/event.ser");
                if (!QFileInfo::exists(serPath)) continue;
                std::string err;
                auto reader = openRecordingReader(std::filesystem::path(serPath.toStdWString()), 30.0, err);
                if (!reader) continue;
                const int total = reader->frameCount();
                const int take = std::min(120, total);
                LunarFloatStacker stacker(take);
                FramePtr ref;
                for (int i = 0; i < take; ++i)
                {
                    auto f = std::make_shared<Frame>();
                    f->data.resize(reader->frameBytes());
                    if (!reader->readFrame(i, *f, err)) break;
                    f->frameIndex = static_cast<uint64_t>(i);
                    f->timestamp = reader->frameTime(i);
                    f->timestampKnown = reader->hasAbsoluteTime();
                    double dx = 0.0, dy = 0.0, corr = 1.0;
                    if (!ref) ref = f;
                    else (void)measureFrameShiftToReference(*ref, *f, dx, dy, corr);
                    stacker.addFrame(*f, dx, dy);
                }
                const MoonSolveStack stack = stacker.finalize(true);
                LocalLunarSolveOptions opts;
                opts.utc = stacker.referenceUtc();
                opts.timestampReliable = stacker.referenceTimestampKnown() && opts.utc.time_since_epoch().count() != 0;
                opts.arcsecPerPixel = arcsecPerPx;
                opts.allowHighResShaded = false;
                opts.allowAlbedoFallback = true;
                opts.allowBlindPhaseFallback = false;
                QElapsedTimer timer;
                timer.start();
                const LunarView lv = solver.solve(stack, opts);
                const bool ok = isAcceptableLunarSolution(lv);
                if (ok) ++solved;
                ++tested;
                const QString ctr = lv.frameCenter ? formatSelenographicCoord(*lv.frameCenter) : QStringLiteral("-");
                qInfo().noquote() << QString("[BENCH %1] %2: %3 ms=%4 path=%5/%6 conf=%7 run=%8 rho=%9 R=%10 par=%11 ctr=%12 err=%13")
                    .arg(tag, name, ok ? "SOLVED" : "FAIL")
                    .arg(timer.elapsed())
                    .arg(lv.path, lv.variant)
                    .arg(lv.confidence, 0, 'f', 3)
                    .arg(lv.runnerUp, 0, 'f', 3)
                    .arg(lv.rhoDeg, 0, 'f', 1)
                    .arg(lv.radiusPx, 0, 'f', 1)
                    .arg(lv.parity)
                    .arg(ctr, lv.error);
            }
            qInfo().noquote() << QString("[BENCH %1] SUMMARY: %2/%3 solved").arg(tag).arg(solved).arg(tested);
        };

        benchDir(s1, QStringLiteral("20261213-noOptics"), std::nullopt);
        benchDir(s2, QStringLiteral("20261216-600mm"), 206.264806 * 3.75 / 600.0);
        benchDir(s2, QStringLiteral("20261216-noOptics"), std::nullopt);
    }
};

QTEST_MAIN(LunarAtlasTest)
#include "lunar_atlas_tests.moc"
