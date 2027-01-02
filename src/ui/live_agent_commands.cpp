// Feature-119: the live commands that change something: camera, lock, guiding, mask,
// detection, time-lapse and the trial. Each works through the window's own controls.

#include "autotune/auto_tune.h"
#include "guiding/feature_lock.h"
#include "settings/watch_settings.h"
#include "ui/cameras/camera_family_panel.h"
#include "ui/cameras/camera_settings_editor.h"
#include "ui/cameras/simulated_camera_panel.h"
#include "ui/collab_dialog.h"
#include "ui/detection_panel.h"
#include "ui/guiding_panel.h"
#include "ui/live_agent.h"
#include "ui/live_agent_tools.h"
#include "ui/mainwindow.h"
#include "ui/timelapse_panel.h"
#include "ui_mainwindow.h"

#include <QtCore/QDir>
#include <QtCore/QFile>

#include <algorithm>
#include <cmath>
#include <chrono>

namespace {

// The camera controls' numbers, the same in every camera family's panel.
constexpr int kExposure = 0, kGain = 1, kOffset = 2;

QString shown(const QVariant& value)
{
    if (value.typeId() == QMetaType::Bool) return value.toBool() ? "on" : "off";
    return value.typeId() == QMetaType::Double ? QString::number(value.toDouble(), 'g', 6) : value.toString();
}

QString boxText(const QRect& box) { return QString("%1,%2,%3,%4").arg(box.x()).arg(box.y()).arg(box.width()).arg(box.height()); }

bool sameValue(const QVariant& a, const QVariant& b)
{
    return a.typeId() == QMetaType::Double ? std::abs(a.toDouble() - b.toDouble()) < 1e-6 * std::max(1.0, std::abs(a.toDouble())) : a == b;
}

// Reads "name=value" pairs over the fields that exist, keeping each field's type.
QVariantMap changedFields(const QStringList& pairs, const QVariantMap& fields)
{
    QVariantMap changed;
    for (const QString& pair : pairs)
    {
        const QString name = pair.section('=', 0, 0), text = pair.section('=', 1);
        const auto field = fields.find(name);
        if (field == fields.end() || !pair.contains('='))
            throw Refusal{QString("\"%1\" is not NAME=VALUE with one of these names: %2.").arg(pair, QStringList(fields.keys()).join(", "))};
        bool ok = true;
        QVariant value;
        switch (field->typeId())
        {
        case QMetaType::Bool:
            ok = QStringList{"on", "off", "true", "false", "yes", "no", "1", "0"}.contains(text);
            value = QStringList{"on", "true", "yes", "1"}.contains(text);
            break;
        case QMetaType::Int: value = text.toInt(&ok); break;
        case QMetaType::Double: value = text.toDouble(&ok); break;
        default: value = text; break;
        }
        if (!ok) throw Refusal{QString("%1 cannot be \"%2\". It is %3 now.").arg(name, text, shown(*field))};
        changed[name] = value;
    }
    if (changed.isEmpty()) throw Refusal{"Give at least one NAME=VALUE. Names: " + QStringList(fields.keys()).join(", ") + "."};
    return changed;
}

} // namespace

// ---------------------------------------------------------------- the picture and the camera

LiveAgent::Poll LiveAgent::preview()
{
    MainWindow& w = window_;
    if (w.session_->isRunning()) return liveAnswer({{"note", "The picture is running already."}});
    if (w.ui_->sourceComboBox->currentData().toString().isEmpty()) throw Refusal{"The observer has not chosen a camera under Source."};
    w.onStartClicked();
    auto clock = std::make_shared<QElapsedTimer>();
    clock->start();
    return [this, clock]() -> std::optional<QJsonObject> {
        if (window_.session_->isRunning() && window_.latestFrame_ && !settling_) return QJsonObject{{"camera", cameraStatus()}};
        if (clock->elapsed() > 30000) throw Refusal{"The picture did not start. The window says: " + window_.lastMessage_};
        return std::nullopt;
    };
}

QJsonObject LiveAgent::cameraStatus() const
{
    CameraFamilyPanel* camera = window_.selectedCamera();
    if (!camera || !camera->controls()) return {{"kind", "not a camera"}};
    const CameraSettingsEditor& controls = *camera->controls();
    QJsonObject out{{"kind", camera == window_.simulatedCamera_ ? "simulated camera, a test" : "camera"}};
    const auto add = [&](const char* name, int id, double unit) {
        const auto value = controls.controlValue(id);
        const auto range = controls.controlRange(id);
        if (value && range)
            out[name] = QJsonObject{{"value", *value / unit}, {"lowest", range->first / unit}, {"highest", range->second / unit}};
    };
    add("exposureMs", kExposure, 1000);
    add("gain", kGain, 1);
    add("offset", kOffset, 1);
    const CameraGeometry geometry = controls.actualGeometry();
    out["format"] = geometry.format == PixelFormat::Mono16 ? "raw16" : "raw8";
    out["binning"] = geometry.bin;
    out["roiOnTheSensor"] = QJsonArray{geometry.x, geometry.y, geometry.width, geometry.height};
    return out;
}

namespace {

// Waits until the camera has confirmed what was asked, and its picture is steady again.
LivePoll whenSteady(std::function<bool()> confirmed, std::function<bool()> settling, QString problem)
{
    auto clock = std::make_shared<QElapsedTimer>();
    clock->start();
    auto since = std::make_shared<qint64>(-1);
    return [=]() -> std::optional<QJsonObject> {
        if (*since < 0 && confirmed()) *since = clock->elapsed();
        // "Settling" is known with the first frame after the readback.
        if (*since >= 0 && clock->elapsed() - *since > 400 && !settling()) return QJsonObject{};
        if (clock->elapsed() > 45000) throw Refusal{problem};
        return std::nullopt;
    };
}

} // namespace

LiveAgent::Poll LiveAgent::camera(QStringList args)
{
    const LiveOptions options(args, {"--exposure-ms", "--gain", "--offset", "--format", "--roi", "--aim"});
    if (!options.rest.isEmpty()) throw Refusal{"\"camera\" does not know " + options.rest.first() + "."};
    requireChangesAllowed();
    CameraFamilyPanel* panel = window_.activeCamera();
    CameraSettingsEditor* controls = panel ? panel->controls() : nullptr;
    if (!controls) throw Refusal{"The picture does not come from a camera, so there is nothing to set."};
    if (options.has("--aim"))
    {
        area_ = liveBox(*options.text("--aim"), {window_.latestFrame_->width, window_.latestFrame_->height});
        return aim(area_);
    }

    struct Wish { int id; const char* name; const char* option; double unit; };
    std::vector<std::pair<int, double>> wanted;
    for (const Wish& wish : {Wish{kExposure, "Exposure (ms)", "--exposure-ms", 1000}, Wish{kGain, "Gain", "--gain", 1},
             Wish{kOffset, "Offset", "--offset", 1}})
    {
        if (!options.has(wish.option)) continue;
        const auto range = controls->controlRange(wish.id);
        const auto now = controls->controlValue(wish.id);
        if (!range || !now) throw Refusal{QString("This camera has no %1.").arg(QString(wish.name).toLower())};
        const double value = wish.unit * *options.number(wish.option, range->first / wish.unit, range->second / wish.unit);
        if (std::abs(value - *now) < 1e-9 * std::max(1.0, *now)) continue;
        wanted.push_back({wish.id, value});
        record(wish.name, QString::number(*now / wish.unit, 'g', 6), QString::number(value / wish.unit, 'g', 6));
    }
    const CameraGeometry before = controls->actualGeometry();
    std::optional<QRect> roi;
    if (const auto text = options.text("--roi"); text && *text != "full")
        roi = liveBox(*text, {window_.latestFrame_->width, window_.latestFrame_->height});
    std::optional<PixelFormat> format;
    if (const auto text = options.text("--format"))
    {
        if (*text != "raw8" && *text != "raw16") throw Refusal{"--format is raw8 or raw16."};
        format = *text == "raw16" ? PixelFormat::Mono16 : PixelFormat::Mono8;
    }

    for (const auto& [id, value] : wanted) controls->setControlValue(id, value);
    bool layout = false;
    if (roi) controls->setDrawnRoi(*roi);
    else if (options.has("--roi")) controls->requestFullRoi();
    if (format && !controls->requestFormat(*format)) throw Refusal{"This camera does not offer that format."};
    layout = !(controls->requestedGeometry() == before);
    Poll applied = liveAnswer({});
    if (layout)
    {
        // As with the panel's own ROI buttons, the picture starts again. The lock ends with it.
        const uint64_t run = window_.session_->runId();
        window_.applyCameraSettings({});
        applied = whenSteady([this, run] { return window_.session_->isRunning() && window_.session_->runId() != run && window_.latestFrame_; },
            [this] { return settling_; }, "The camera did not start again with these settings.");
        area_ = {};
    }
    else if (!wanted.empty())
    {
        const int seen = readBacks_;
        window_.onApplyLiveCamera();
        applied = whenSteady([this, seen] { return readBacks_ > seen; }, [this] { return settling_; },
            "The camera did not confirm these settings.");
    }
    return liveChain(std::move(applied), [this, before, layout](QJsonObject) -> Poll {
        if (layout)
        {
            const CameraGeometry now = window_.activeCamera()->controls()->actualGeometry();
            const auto text = [](const CameraGeometry& g) {
                return QString("%1 x %2 at (%3, %4), %5").arg(g.width).arg(g.height).arg(g.x).arg(g.y)
                    .arg(g.format == PixelFormat::Mono16 ? "raw16" : "raw8");
            };
            record("Frame", text(before), text(now));
        }
        return liveChain(measureArea(area_, false), [this](QJsonObject measured) {
            return liveAnswer({{"camera", cameraStatus()}, {"measured", measured}});
        });
    });
}

LiveAgent::Poll LiveAgent::aim(const QRect& area)
{
    struct State
    {
        TuneArea pixels;
        TuneWorkflow workflow{};
        bool brightest{false};
        std::vector<TuneMeasurement> history;
        QStringList steps;
        uint64_t measuring{0};
        Poll applying;
        double firstExposure{0}, firstGain{0};
    };
    auto state = std::make_shared<State>();
    CameraSettingsEditor* controls = window_.activeCamera()->controls();
    if (!controls->controlValue(kExposure)) throw Refusal{"This camera's exposure cannot be set."};
    state->firstExposure = *controls->controlValue(kExposure);
    state->firstGain = controls->controlValue(kGain).value_or(0);
    state->workflow = window_.workspace_ == WorkspaceMode::TimeLapse ? TuneWorkflow::MoonTransits
        : tuneWorkflow(Target::Moon, window_.detectionPanel_->settings());
    state->brightest = tuneAim(state->workflow).brightest;
    const Frame& frame = *window_.latestFrame_;
    state->pixels = TuneArea{frame.width, frame.height, std::vector<uint8_t>(static_cast<size_t>(frame.width) * frame.height, 0)};
    for (int y = area.top(); y <= area.bottom(); ++y)
        std::fill_n(state->pixels.inside.begin() + static_cast<ptrdiff_t>(y) * frame.width + area.x(), area.width(), uint8_t{1});

    return liveChain([this, state]() -> std::optional<QJsonObject> {
        CameraFamilyPanel* panel = window_.activeCamera();
        if (!panel || !window_.session_->isRunning()) throw Refusal{"The camera has stopped."};
        CameraSettingsEditor* editor = panel->controls();
        if (state->applying)
        {
            if (!state->applying()) return std::nullopt;
            state->applying = {};
        }
        if (!state->measuring)
        {
            TuneWatchRequest request;
            request.kind = TuneWatchRequest::Kind::Brightness;
            request.seconds = 1;
            request.area = state->pixels;
            request.brightest = state->brightest;
            request.settings = window_.detectionPanel_->settings();
            state->measuring = window_.session_->startAutoTune(std::move(request));
            if (!state->measuring) throw Refusal{"The brightness cannot be measured now."};
            return std::nullopt;
        }
        const TuneWatchStatus status = window_.session_->autoTuneStatus();
        if (status.id != state->measuring || status.state == TuneWatchStatus::State::Cancelled)
            throw Refusal{"The measurement was stopped. " + QString::fromStdString(status.note)};
        if (status.state != TuneWatchStatus::State::Finished) return std::nullopt;
        state->measuring = 0;
        if (!status.brightness) throw Refusal{"The area gave no brightness. " + QString::fromStdString(status.note)};

        const auto control = [&](int id) -> std::optional<TuneControl> {
            const auto value = editor->controlValue(id);
            const auto range = editor->controlRange(id);
            if (!value || !range) return std::nullopt;
            return TuneControl{*value, range->first, range->second};
        };
        const TuneCamera camera{control(kExposure), control(kGain), control(kOffset)};
        state->history.push_back({camera.exposure->value, camera.gain ? camera.gain->value : 0, *status.brightness});
        const CameraStep next = nextCameraStep(state->workflow, camera, state->history);
        state->steps << QString("%1 ms, gain %2: %3").arg(camera.exposure->value / 1000, 0, 'g', 4)
            .arg(camera.gain ? camera.gain->value : 0, 0, 'f', 0).arg(QString::fromStdString(next.text));
        const bool enough = static_cast<int>(state->history.size()) >= kMaxCameraRounds;
        if (next.outcome != CameraStep::Outcome::Move || enough)
        {
            record("Exposure (ms)", QString::number(state->firstExposure / 1000, 'g', 6), QString::number(camera.exposure->value / 1000, 'g', 6));
            if (camera.gain) record("Gain", QString::number(state->firstGain, 'g', 6), QString::number(camera.gain->value, 'g', 6));
            return QJsonObject{{"reached", next.outcome == CameraStep::Outcome::InAim}, {"steps", QJsonArray::fromStringList(state->steps)}};
        }
        const int seen = readBacks_;
        editor->setControlValue(kExposure, next.exposureUs);
        if (camera.gain) editor->setControlValue(kGain, next.gain);
        window_.onApplyLiveCamera();
        state->applying = whenSteady([this, seen] { return readBacks_ > seen; }, [this] { return settling_; },
            "The camera did not confirm the new exposure.");
        return std::nullopt;
    }, [this, area](QJsonObject found) -> Poll {
        return liveChain(measureArea(area, false), [this, found](QJsonObject measured) mutable {
            found["camera"] = cameraStatus();
            found["measured"] = measured;
            return liveAnswer(found);
        });
    });
}

// ---------------------------------------------------------------- lock and guiding

namespace {

// The places where a lock would hold best: strong structure in both directions, not
// burnt out, away from the frame's edges, and not on top of each other.
QJsonObject suggestLocks(const Frame& frame)
{
    struct Place { QRect box; LockQuality quality; double worth; };
    std::vector<Place> places;
    const int shorter = std::min(frame.width, frame.height);
    const int side = std::clamp(shorter / 7 / 2 * 2, 48, 192);
    for (int y = side / 2; y + side + side / 2 <= frame.height; y += side / 2)
        for (int x = side / 2; x + side + side / 2 <= frame.width; x += side / 2)
        {
            std::string refusal;
            const auto lock = FeatureLock::take(frame, {x, y, side, side}, refusal, false);
            if (!lock) continue;
            const LockQuality& q = lock->quality();
            places.push_back({QRect(x, y, side, side), q, q.contrast * std::sqrt(q.structureRatio) * (1 - q.saturatedFraction)});
        }
    std::sort(places.begin(), places.end(), [](const Place& a, const Place& b) { return a.worth > b.worth; });
    QJsonArray best;
    std::vector<QRect> taken;
    for (const Place& place : places)
    {
        if (std::any_of(taken.begin(), taken.end(), [&](const QRect& r) { return r.intersects(place.box); })) continue;
        taken.push_back(place.box);
        best << QJsonObject{{"box", liveBoxJson(place.box)}, {"contrast", liveRound(place.quality.contrast, 1)},
            {"structure", liveRound(place.quality.structureRatio, 2)}, {"burntOutPercent", livePercent(place.quality.saturatedFraction)}};
        if (best.size() == 3) break;
    }
    QJsonObject out{{"best", best}, {"needed", "contrast at least 3, structure at least 0.1, at most half burnt out"}};
    if (best.isEmpty())
        out["note"] = "No place has enough structure at this exposure. Expose so that craters show, on the sunlit part or on the dark side.";
    return out;
}

} // namespace

LiveAgent::Poll LiveAgent::lock(QStringList args)
{
    if (args.size() != 1) throw Refusal{"Use lock auto, lock X,Y,W,H, lock suggest or lock release."};
    const QString what = args.first();
    if (what == "suggest")
    {
        requirePicture();
        return liveOnWorker([frame = window_.latestFrame_] { return suggestLocks(*frame); });
    }
    requireChangesAllowed();
    Guider& guider = window_.session_->guider();
    if (what == "release")
    {
        guider.requestUnlock();
        record("Lock box", "set", "none");
        return liveAnswer({{"note", "Released. Guiding needs a lock."}});
    }
    const LockStatus before = guider.status().lock;
    const QString was = before.state == LockState::Off ? "none" : before.automatic ? "automatic"
        : boxText({before.region.x, before.region.y, before.region.width, before.region.height});
    QString chosen = "automatic";
    if (what == "auto") window_.autoSelectLock();
    else
    {
        const QRect box = liveBox(what, {window_.latestFrame_->width, window_.latestFrame_->height});
        chosen = boxText(box);
        window_.invalidateFlashesLunarSolve(QStringLiteral("new lock box selected"), window_.flashesLockedSolve_.has_value());
        guider.requestLock({box.x(), box.y(), box.width(), box.height()});
    }
    auto clock = std::make_shared<QElapsedTimer>();
    clock->start();
    return [this, clock, before, was, chosen]() -> std::optional<QJsonObject> {
        const LockStatus now = window_.session_->guider().status().lock;
        const auto old = [&] { return before.state != LockState::Off && now.region.x == before.region.x && now.region.y == before.region.y
            && now.region.width == before.region.width && now.templateRefreshes == before.templateRefreshes; };
        if (clock->elapsed() > 800 && now.state == LockState::Locked && now.lastMatch && now.lastMatch->valid && (!old() || clock->elapsed() > 2500))
        {
            record("Lock box", was, chosen);
            return guidingStatus();
        }
        if (clock->elapsed() > 1500 && now.state == LockState::Off && !now.message.empty())
            throw Refusal{"No lock there: " + QString::fromStdString(now.message)};
        if (clock->elapsed() > 8000) throw Refusal{"The lock did not hold. " + QString::fromStdString(now.message)};
        return std::nullopt;
    };
}

LiveAgent::Poll LiveAgent::guide(QStringList args)
{
    static const QStringList known{"connect", "calibrate", "on", "off", "report"};
    if (args.size() != 1 || !known.contains(args.first())) throw Refusal{"Use guide " + known.join("|") + "."};
    const QString what = args.first();
    Guider& guider = window_.session_->guider();
    auto clock = std::make_shared<QElapsedTimer>();
    clock->start();

    if (what == "report")
    {
        requirePicture();
        if (guider.status().lock.state == LockState::Off) throw Refusal{"The report needs a lock."};
        struct Samples { std::vector<double> t, x, y; uint64_t frame{0}; int pulses{0}; double lost{0}; qint64 last{0}; };
        auto samples = std::make_shared<Samples>();
        samples->pulses = guider.status().guide.pulses;
        return [this, clock, samples]() -> std::optional<QJsonObject> {
            const GuiderStatus now = window_.session_->guider().status();
            if (now.lock.state != LockState::Locked) samples->lost += (clock->elapsed() - samples->last) / 1000.0;
            samples->last = clock->elapsed();
            if (now.lock.state == LockState::Locked && now.lock.lastMatch && now.lock.lastMatch->valid && now.lock.frameIndex != samples->frame)
            {
                samples->frame = now.lock.frameIndex;
                samples->t.push_back(clock->elapsed() / 60000.0);
                samples->x.push_back(now.lock.foundDx);
                samples->y.push_back(now.lock.foundDy);
            }
            if (clock->elapsed() < 60000) return std::nullopt;
            if (samples->t.size() < 20) throw Refusal{"The lock was found too rarely in this minute to measure anything."};
            // A straight line through the offsets is the drift; what remains is the shake.
            const auto line = [&](const std::vector<double>& v) {
                const double n = double(v.size());
                double mt = 0, mv = 0, a = 0, b = 0;
                for (size_t i = 0; i < v.size(); ++i) { mt += samples->t[i] / n; mv += v[i] / n; }
                for (size_t i = 0; i < v.size(); ++i) { a += (samples->t[i] - mt) * (v[i] - mv); b += std::pow(samples->t[i] - mt, 2); }
                const double slope = b > 0 ? a / b : 0;
                double rest = 0, square = 0;
                for (size_t i = 0; i < v.size(); ++i) { rest += std::pow(v[i] - mv - slope * (samples->t[i] - mt), 2) / n; square += v[i] * v[i] / n; }
                return std::array<double, 3>{slope, std::sqrt(rest), std::sqrt(square)};
            };
            const auto x = line(samples->x), y = line(samples->y);
            const auto scale = window_.resolvedObservingSite().arcsecPerPixel();
            QJsonObject out{{"seconds", 60}, {"guiding", now.guide.mode == GuideMode::Guiding},
                {"driftPixelsPerMinute", QJsonArray{liveRound(x[0], 2), liveRound(y[0], 2)}},
                {"shakePixels", QJsonArray{liveRound(x[1], 2), liveRound(y[1], 2)}},
                {"distanceFromTheLockPixels", liveRound(std::hypot(x[2], y[2]), 2)},
                {"tolerancePixels", liveRound(now.guide.tolerancePixels, 1)},
                {"pulses", now.guide.pulses - samples->pulses}, {"secondsWithoutLock", liveRound(samples->lost, 1)}};
            if (scale) out["arcsecPerPixel"] = liveRound(*scale, 3);
            const double speed = std::hypot(x[0], y[0]);
            if (now.guide.mode != GuideMode::Guiding && speed > 0.2 && window_.latestFrame_)
                out["minutesUntilItHasMovedByATenthOfTheFrame"] = liveRound(0.1 * window_.frameShortSide_ / speed, 0);
            return out;
        };
    }

    requireChangesAllowed();
    if (window_.mountStartBlocked()) throw Refusal{"The window waits for the observer to confirm what happened to the mount."};
    if (what == "connect")
    {
        const bool simulated = window_.guidingPanel_->mountKind() == GuidingPanel::MountKind::Simulated;
        if (guider.status().guide.mountConnected) return liveAnswer(guidingStatus());
        const bool testPicture = window_.latestFrame_->testSource;
        if (simulated && !testPicture)
            throw Refusal{"No real mount is chosen under Guiding. The simulated mount does not move a real telescope. "
                "Without a mount, go on without guiding and rely on stabilizeDetection."};
        if (!simulated && window_.ascomDriver_.isEmpty()) throw Refusal{"No mount driver is chosen under Guiding. The observer chooses it."};
        window_.onConnectMount();
        return [this, clock]() -> std::optional<QJsonObject> {
            const GuideStatus now = window_.session_->guider().status().guide;
            if (now.mountConnected) return guidingStatus();
            if (clock->elapsed() > 1000 && !now.mountError.empty()) throw Refusal{"The mount did not connect: " + QString::fromStdString(now.mountError)};
            if (clock->elapsed() > 60000) throw Refusal{"The mount did not answer within a minute."};
            return std::nullopt;
        };
    }
    if (what == "off")
    {
        guider.requestGuiding(false);
        guidesSince_.reset();
        record("Guiding", "on", "off");
        return liveAnswer({{"note", "Guiding is off."}});
    }

    const GuiderStatus before = guider.status();
    if (!before.guide.mountConnected) throw Refusal{"No mount is connected. Use \"guide connect\" first, or go on without guiding."};
    const bool calibrate = what == "calibrate", takesLock = calibrate && before.lock.state == LockState::Off;
    if (before.lock.state != LockState::Locked && !takesLock) throw Refusal{"This needs a lock that holds. Use \"lock auto\" first."};
    if (what == "on" && !before.guide.calibration) throw Refusal{"The mount is not calibrated yet. Use \"guide calibrate\" first."};
    guidesSince_.reset();
    if (calibrate) guider.requestCalibration();
    else
    {
        guider.requestGuiding(true);
        guidesSince_ = before.guide.unplannedStops;
    }
    auto began = std::make_shared<bool>(false);
    return [this, clock, calibrate, takesLock, began]() -> std::optional<QJsonObject> {
        const GuideStatus now = window_.session_->guider().status().guide;
        const GuideMode wanted = calibrate ? GuideMode::Calibrating : GuideMode::Guiding;
        *began = *began || now.mode == wanted;
        if (!*began)
        {
            if (clock->elapsed() > 4000) throw Refusal{"It did not start: " + QString::fromStdString(now.message)};
            return std::nullopt;
        }
        if (!calibrate)
        {
            // A refusal of the first correction ends it again at once.
            if (now.mode != GuideMode::Guiding) throw Refusal{"Guiding stopped again: " + QString::fromStdString(now.message)};
            if (clock->elapsed() < 6000) return std::nullopt;
            record("Guiding", "off", "on");
            return guidingStatus();
        }
        if (now.mode == GuideMode::Calibrating) return std::nullopt;
        if (!now.calibration) throw Refusal{"The calibration did not succeed: " + QString::fromStdString(now.message)};
        const GuideCalibration& found = *now.calibration;
        if (takesLock) record("Lock box", "none", "automatic");
        record("Calibration", "", "done");
        QJsonObject out{{"calibrated", true}, {"message", QString::fromStdString(now.message)},
            {"westPixelsPerSecond", QJsonArray{liveRound(1000 * found.west.x, 2), liveRound(1000 * found.west.y, 2)}},
            {"northPixelsPerSecond", QJsonArray{liveRound(1000 * found.north.x, 2), liveRound(1000 * found.north.y, 2)}},
            {"angleBetweenTheAxesDegrees", liveRound(found.axisAngleDegrees, 1)}};
        return out;
    };
}

// ---------------------------------------------------------------- mask, detection, time-lapse, noise

void LiveAgent::applyDetection(const DetectionSettings& settings)
{
    window_.detectionPanel_->setSettings(settings);
    emit window_.detectionPanel_->settingsChanged();
    window_.saveDetectionPanel();
}

QJsonObject LiveAgent::mask(QStringList args)
{
    const QString what = args.isEmpty() ? QString() : args.takeFirst();
    requireChangesAllowed();
    DetectionSettings settings = window_.detectionPanel_->settings();
    const int before = settings.mask.count();
    const QSize size(window_.latestFrame_->width, window_.latestFrame_->height);
    if (what == "add")
    {
        MaskShape shape;
        if (args.size() == 1)
        {
            const QRect box = liveBox(args.first(), size);
            shape = DetectionMask::rectangle(box.x(), box.y(), box.width(), box.height());
        }
        else
        {
            for (const QString& corner : args)
            {
                const QStringList parts = corner.split(',');
                bool okX = false, okY = false;
                const MaskPoint point{parts.value(0).toInt(&okX), parts.value(1).toInt(&okY)};
                if (parts.size() != 2 || !okX || !okY || point.x < 0 || point.y < 0 || point.x > size.width() || point.y > size.height())
                    throw Refusal{"Use mask add X,Y,W,H for a rectangle, or mask add X,Y X,Y X,Y ... for the corners of a shape, inside the frame."};
                shape.push_back(point);
            }
        }
        if (!window_.detectionPanel_->addMaskShape(shape))
            throw Refusal{QString("Not added: a shape has 3 to %1 corners, and a mask at most %2 shapes.").arg(DetectionMask::kMaxCorners).arg(DetectionMask::kMaxShapes)};
        window_.saveDetectionPanel();
    }
    else if (what == "undo" || what == "clear")
    {
        std::vector<MaskShape> shapes = settings.mask.shapes();
        if (shapes.empty()) throw Refusal{"The mask is empty."};
        if (what == "undo") shapes.pop_back();
        else shapes.clear();
        settings.mask = DetectionMask(shapes);
        applyDetection(settings);
    }
    else throw Refusal{"Use mask add, mask undo or mask clear."};
    const DetectionMask now = window_.detectionPanel_->settings().mask;
    record("Mask", QString("%1 shapes").arg(before), QString("%1 shapes").arg(now.count()));
    return {{"maskShapes", now.count()}, {"mask", QString::fromStdString(now.text())},
        {"note", "The mask stays at its place on the camera. Look with --show excluded to see all that is left out."}};
}

QJsonObject LiveAgent::detect(const QStringList& args)
{
    requireChangesAllowed();
    DetectionPanel& panel = *window_.detectionPanel_;
    const DetectionSettings before = panel.settings();
    QVariantMap fields = detectionFields(before, window_.watch_);
    // What the watch itself decides cannot be chosen.
    for (const char* fixed : {"darkening", "oneFrameSinceFeature49"}) fields.remove(fixed);
    // Two boxes of the panel that are not the detector's.
    const bool flashes = window_.watch_ == Watch::MoonFlashes, sky = window_.watch_ == Watch::Sky;
    const auto isBox = [](const QString& name) { return name == "faintSearch" || name == "faintMeteors"; };
    if (flashes) fields["faintSearch"] = panel.faintSearch();
    if (sky) fields["faintMeteors"] = panel.faintMeteors();
    const QVariantMap changed = changedFields(args, fields);

    QVariantMap all = detectionFields(before, window_.watch_);
    for (auto it = changed.begin(); it != changed.end(); ++it)
        if (!isBox(it.key())) all[it.key()] = it.value();
    DetectionSettings wanted = readDetectionFields(all, window_.watch_);
    wanted.mask = before.mask;
    if (const char* problem = wanted.invalidSetting()) throw Refusal{QString("Nothing was changed: %1.").arg(problem)};
    applyDetection(wanted);
    const QVariantMap now = detectionFields(panel.settings(), window_.watch_);
    for (auto it = changed.begin(); it != changed.end(); ++it)
        if (!isBox(it.key()) && !sameValue(it.value(), now[it.key()]))
        {
            const QString limit = shown(now[it.key()]);
            applyDetection(before);
            throw Refusal{QString("Nothing was changed: the window's control for %1 stops at %2.").arg(it.key(), limit)};
        }
    if (changed.contains("faintSearch") && panel.faintSearch() != changed["faintSearch"].toBool())
    {
        panel.setFaintSearch(changed["faintSearch"].toBool());
        emit panel.faintSearchChanged();
    }
    if (changed.contains("faintMeteors") && panel.faintMeteors() != changed["faintMeteors"].toBool())
    {
        panel.setFaintMeteors(changed["faintMeteors"].toBool());
        emit panel.faintMeteorsChanged();
    }
    for (auto it = changed.begin(); it != changed.end(); ++it) record(it.key(), shown(fields[it.key()]), shown(it.value()));
    QJsonObject detection = QJsonObject::fromVariantMap(now);
    for (const char* fixed : {"darkening", "oneFrameSinceFeature49"}) detection.remove(fixed);
    if (flashes) detection["faintSearch"] = panel.faintSearch();
    if (sky) detection["faintMeteors"] = panel.faintMeteors();
    return {{"detection", detection}};
}

namespace {

QString anchorText(const std::optional<QRect>& anchor) { return anchor ? boxText(*anchor) : QString("none"); }

QVariantMap timelapseFields(const TimelapseSettings& s)
{
    const char* preset = s.preset == TimelapsePreset::Moon ? "moon" : s.preset == TimelapsePreset::Planet ? "planet" : "fixed";
    return {{"preset", preset}, {"intervalSeconds", s.intervalSeconds}, {"burstSeconds", s.captureWindowSeconds},
        {"keepPercent", s.keepPercent}, {"mostFramesPerBurst", s.maxFramesPerPeriod}, {"alignTiles", s.alignTiles},
        {"cropToLock", s.cropToLock}, {"watchTransits", s.watchTransits}, {"anchor", anchorText(s.lunarAnchor)},
        {"longExposureMs", 1000 * s.longExposureSeconds}, {"longBurstSeconds", s.longWindowSeconds}};
}

} // namespace

QJsonObject LiveAgent::timelapseStatus() const { return QJsonObject::fromVariantMap(timelapseFields(window_.timelapsePanel_->settings())); }

QJsonObject LiveAgent::timelapse(const QStringList& args)
{
    requireChangesAllowed();
    if (window_.workspace_ != WorkspaceMode::TimeLapse) throw Refusal{"Ask the observer to choose the mode Time-lapse at the top of the window first."};
    TimelapsePanel& panel = *window_.timelapsePanel_;
    const TimelapseSettings before = panel.settings();
    const QVariantMap fields = timelapseFields(before);
    const QVariantMap changed = changedFields(args, fields);
    TimelapseSettings wanted = before;
    const auto take = [&](const char* name) { return changed.value(name, fields[name]); };
    const QString preset = take("preset").toString();
    if (preset != "moon" && preset != "planet") throw Refusal{"preset is moon or planet."};
    wanted.preset = preset == "moon" ? TimelapsePreset::Moon : TimelapsePreset::Planet;
    wanted.intervalSeconds = take("intervalSeconds").toDouble();
    wanted.captureWindowSeconds = take("burstSeconds").toDouble();
    wanted.keepPercent = take("keepPercent").toDouble();
    wanted.maxFramesPerPeriod = take("mostFramesPerBurst").toInt();
    wanted.alignTiles = take("alignTiles").toBool();
    wanted.cropToLock = take("cropToLock").toBool();
    wanted.watchTransits = take("watchTransits").toBool();
    wanted.longExposureSeconds = preset == "planet" || changed.contains("longExposureMs") ? take("longExposureMs").toDouble() / 1000 : 0;
    wanted.longWindowSeconds = take("longBurstSeconds").toDouble();
    if (changed.contains("anchor"))
    {
        const QString anchor = changed["anchor"].toString();
        wanted.lunarAnchor = anchor == "none" ? std::nullopt
            : std::optional(liveBox(anchor, {window_.latestFrame_->width, window_.latestFrame_->height}));
    }
    if (!wanted.valid()) throw Refusal{QString("Nothing was changed. The limits are: intervalSeconds 0.2 to 86400, burstSeconds 0.1 to intervalSeconds, keepPercent 1 to 100, "
        "mostFramesPerBurst 1 to %1, and alignTiles only for the Moon. longExposureMs is 0 (off) or up to %2, for a planet only and without watchTransits.")
        .arg(TimelapseSettings::kMaxFramesCap).arg(1000 * TimelapseSettings::kMaxLongExposureSeconds)
        + (wanted.twoExposures() ? QString(" With these times, intervalSeconds must be at least %1.").arg(std::ceil(wanted.shortestInterval() * 10 - 1e-6) / 10) : QString())};
    panel.applySettings(wanted);
    const QVariantMap now = timelapseFields(panel.settings());
    for (auto it = changed.begin(); it != changed.end(); ++it)
        if (!sameValue(it.value(), now[it.key()]))
        {
            const QString limit = shown(now[it.key()]);
            panel.applySettings(before);
            throw Refusal{QString("Nothing was changed: the window's control for %1 stops at %2.").arg(it.key(), limit)};
        }
    for (auto it = changed.begin(); it != changed.end(); ++it) record(it.key(), shown(fields[it.key()]), shown(it.value()));
    return {{"timelapse", timelapseStatus()}};
}

LiveAgent::Poll LiveAgent::noise(QStringList args)
{
    if (!args.isEmpty()) throw Refusal{"\"noise\" takes nothing more."};
    requireChangesAllowed();
    QElapsedTimer waiting, steady;
    waiting.start();
    steady.start();
    return [this, waiting, steady, id = std::optional<uint64_t>{}]() mutable -> std::optional<QJsonObject> {
        if (!id)
        {
            // An agent asks at once after a change, and stabilization that finds its place
            // in the middle ends the measurement. An observer sees it and waits.
            // The newest measured frame can still have the settings from before the change.
            const DetectionSummary& now = window_.latestDetection_;
            const bool wanted = window_.detectionPanel_->settings().stabilizeDetection;
            if (!now.ready || now.warmingUp || settling_ || now.settings.stabilizeDetection != wanted
                || (wanted && now.stabilizationState != StabilizationState::Locked)) steady.restart();
            if (steady.elapsed() < 1000 && waiting.elapsed() < 20000) return std::nullopt;
            emit window_.detectionPanel_->noiseMeasurementRequested();
            id = window_.session_->autoTuneStatus().id;
        }
        const TuneWatchStatus status = window_.session_->autoTuneStatus();
        if (status.kind != TuneWatchRequest::Kind::Noise || status.id < *id || status.state == TuneWatchStatus::State::Idle)
            throw Refusal{"The measurement was replaced or did not start."};
        if (status.state == TuneWatchStatus::State::Cancelled) throw Refusal{"The measurement was stopped. " + QString::fromStdString(status.note)};
        if (status.state != TuneWatchStatus::State::Finished) return std::nullopt;
        if (status.noiseLevels.empty()) throw Refusal{"Too few frames were measured. " + QString::fromStdString(status.note)};
        QJsonArray levels;
        for (const NoiseLevel& level : status.noiseLevels)
            levels << QJsonObject{{"minPixels", level.pixels}, {"noiseReachesSigma", liveRound(level.sigma, 2)}};
        const auto suggestion = window_.watch_ == Watch::MoonFlashes
            ? suggestSigmaAndPatch(status.noiseLevels, window_.currentPointWidth().fwhmPixels)
            : suggestSigma(status.noiseLevels, window_.detectionPanel_->settings().minPixels);
        QJsonObject out{{"levels", levels}, {"frames", double(status.frames)},
            {"meaning", "With this minPixels, even noise passes this sigma about once a minute. Moving air can reach about 1 higher for a short time."}};
        if (suggestion) out["justAboveTheNoise"] = QJsonObject{{"sigma", liveRound(suggestion->sigma, 1)}, {"minPixels", suggestion->minPixels}};
        return out;
    };
}

// ---------------------------------------------------------------- the trial

struct LiveAgent::Trial
{
    enum class Stage { Starting, Learning, Placing, Watching, Ending, Reading };
    Stage stage{Stage::Starting};
    bool timelapse{false};
    double seconds{0};
    int wantedFlashes{0};
    QRect area;
    QString folder; // The watch folder of this trial.
    std::vector<TrialFlash> places, drawn;
    double noise{0}, flashWidth{3};
    QJsonObject result;
    std::vector<FramePtr> frames;
    Poll working;
    QElapsedTimer clock, lockClock;
    double learned{0}, watched{0}, withoutLock{0}, withoutStabilization{0}, highestLoad{0};
    uint64_t firstFrame{0}, received{0};
    std::optional<uint64_t> firstLost, lost; // Not every camera counts them.
    bool hadLock{false}, ended{false};
    TimelapseStatus lapse;
    std::optional<TimelapseFinishResult> lapseResult;

    // When guiding was on before: a trial guides like the night it stands for.
    std::optional<KeptGuiding> guiding;
    int pulses{0};
    QString refused; // Why the test flashes could not be drawn.

    void enter(Stage next) { stage = next; clock.start(); }
};

void LiveAgent::KeptGuiding::step(Guider& guider)
{
    if (!stopped.isEmpty()) return;
    const GuiderStatus now = guider.status();
    if (now.guide.unplannedStops != stopsBefore)
        stopped = now.guide.message.empty() ? QString("no reason was given") : QString::fromStdString(now.guide.message);
    else if (now.guide.mode == GuideMode::Idle && now.guide.mountConnected && now.guide.calibration
        && now.lock.state == LockState::Locked && (!asked.isValid() || asked.elapsed() > 1500))
    {
        guider.requestGuiding(true);
        asked.start();
    }
}

bool LiveAgent::guides() const
{
    const GuideStatus now = window_.session_->guider().status().guide;
    return guidesSince_ && *guidesSince_ == now.unplannedStops && now.mode == GuideMode::Guiding;
}

void LiveAgent::onObserverGuides()
{
    guidesSince_.reset();
    watchGuiding_.reset();
}

void LiveAgent::guideOnInWatch()
{
    if (!guidesSince_) return;
    watchGuiding_ = KeptGuiding{.stopsBefore = *guidesSince_};
    watchStarted_.start();
    guidingSteady_.start();
    timer_->start();
}

void LiveAgent::stepWatchGuiding()
{
    if (!watchGuiding_) return;
    const Session& session = *window_.session_;
    if (!session.isRunning() || session.mode() != Session::Mode::Monitoring)
    {
        watchGuiding_.reset();
        return;
    }
    Guider& guider = window_.session_->guider();
    watchGuiding_->step(guider);
    const GuideStatus now = guider.status().guide;
    // The stop at the start of the stream may still be on its way to the guider's thread.
    if (now.mode != GuideMode::Guiding || now.mountNotResponding) guidingSteady_.restart();
    if (guidingSteady_.elapsed() > 5000)
    {
        watchGuiding_.reset();
        window_.showMessage("Guiding goes on in this watch, as your agent set it up.");
    }
    else if (!watchGuiding_->stopped.isEmpty())
        onObserverGuides(); // The window says why, as for every guiding that stops by itself.
    else if (watchStarted_.elapsed() > 60000)
    {
        onObserverGuides();
        window_.showMessage("Guiding is off in this watch. Turn it on under Guiding. " + QString::fromStdString(now.message));
    }
}

void LiveAgent::onTimelapseChanged(const TimelapseStatus& status)
{
    if (trial_ && trial_->timelapse && status.stacksCompleted > 0) trial_->lapse = status;
}

void LiveAgent::onTimelapseFinished(const TimelapseFinishResult& result)
{
    if (trial_ && trial_->timelapse) trial_->lapseResult = result;
}

void LiveAgent::endTrial()
{
    if (!trial_) return;
    Session& session = *window_.session_;
    session.setTrialFolder({});
    if (session.mode() == Session::Mode::Monitoring && !session.modeChangePending()) (void)session.requestMonitoring(false);
    if (trial_->timelapse && session.mode() == Session::Mode::TimeLapse) session.stopTimeLapse("the trial was ended");
    trial_.reset();
    if (excludedWanted_ > 0 && --excludedWanted_ == 0) window_.updateDetectionDisplay();
    window_.updateControls();
    window_.updateStatusLabel();
    emit changed();
}

namespace {

// Where the test flashes go: spread over the area, on pixels that are searched, and how
// strong the noise is there.
QJsonObject flashPlaces(const std::vector<FramePtr>& frames, const std::shared_ptr<const DetectionMap>& excluded, QRect area, int count)
{
    const Frame& frame = *frames.back();
    area = area.intersected(QRect(12, 12, frame.width - 24, frame.height - 24));
    if (area.isEmpty()) throw Refusal{"The area for the test flashes lies outside the frame."};
    const auto searched = [&](int x, int y) {
        if (!excluded || excluded->width != frame.width || excluded->height != frame.height) return true;
        for (int dy = -4; dy <= 4; dy += 4)
            for (int dx = -4; dx <= 4; dx += 4)
                if (excluded->values[static_cast<size_t>(y + dy) * frame.width + x + dx] >= 0.75F) return false;
        return true;
    };
    std::vector<QPoint> free;
    const int step = std::max(10, static_cast<int>(std::sqrt(area.width() * double(area.height()) / (4.0 * count))));
    for (int y = area.top() + step / 2; y <= area.bottom(); y += step)
        for (int x = area.left() + step / 2; x <= area.right(); x += step)
            if (searched(x, y)) free.push_back({x, y});
    if (static_cast<int>(free.size()) < count)
        throw Refusal{QString("The area has room for %1 test flashes on pixels that are searched. Take a larger area of dark ground, or fewer flashes.").arg(free.size())};
    TuneArea pixels{frame.width, frame.height, std::vector<uint8_t>(static_cast<size_t>(frame.width) * frame.height, 0)};
    for (int y = area.top(); y <= area.bottom(); ++y)
        std::fill_n(pixels.inside.begin() + static_cast<ptrdiff_t>(y) * frame.width + area.x(), area.width(), uint8_t{1});
    // At full scale a flash adds nothing, and on black ground the noise is not known.
    const auto ground = areaHistogram(frame, pixels, 1);
    if (!ground || ground->atMax > 0.05 || ground->atZero > 0.5)
        throw Refusal{QString("Test flashes need dark ground with a good exposure. Of this area %1% is burnt out and %2% is black.")
            .arg(ground ? livePercent(ground->atMax) : 0).arg(ground ? livePercent(ground->atZero) : 0)};
    TemporalNoise noise;
    for (const FramePtr& one : frames) noise.add(*one, pixels);
    QJsonArray places;
    // A stride that visits the whole area, so that neighbours in time are not neighbours in place.
    for (int i = 0; i < count; ++i)
    {
        const QPoint& p = free[(static_cast<size_t>(i) * 2 + 1) * free.size() / (2 * static_cast<size_t>(count))];
        places << QJsonArray{p.x(), p.y()};
    }
    return {{"places", places}, {"noise", noise.median().value_or(0) * frameMaxCode(frame)}};
}

} // namespace

LiveAgent::Poll LiveAgent::trial(QStringList args)
{
    const LiveOptions options(args, {"--seconds", "--test-flashes", "--test-area"});
    if (!options.rest.isEmpty()) throw Refusal{"\"trial\" does not know " + options.rest.first() + "."};
    requireChangesAllowed();
    if (window_.collabDialog_ && window_.collabDialog_->isActiveSession())
        throw Refusal{"A group watch is open in Watch together. Trials are not possible while partners are listening."};
    if (window_.mountStartBlocked()) throw Refusal{"The window waits for the observer to confirm what happened to the mount."};
    auto trial = std::make_shared<Trial>();
    trial->timelapse = window_.workspace_ == WorkspaceMode::TimeLapse;
    Session& session = *window_.session_;
    const QString root = QDir(folder()).filePath("trials");
    if (!QDir().mkpath(root)) throw Refusal{"The folder for trials cannot be written: " + root};

    if (trial->timelapse)
    {
        if (!options.has("--seconds") && !args.isEmpty()) throw Refusal{"In Time-lapse a trial takes one burst and has no options."};
        TimelapseSettings settings = window_.timelapsePanel_->settings();
        settings.stopKind = StopConditionKind::StackCount;
        settings.targetStacks = 1;
        settings.saveRawSer = false;
        settings.watchTransits = false;
        session.setTrialFolder(root);
        QString error;
        window_.timelapsePanel_->clearRunVisuals();
        if (!session.startTimeLapse(settings, error))
        {
            session.setTrialFolder({});
            throw Refusal{"The burst did not start: " + error};
        }
        session.setTrialFolder({});
        trial_ = trial;
        trial->clock.start();
        window_.showMessage("Your agent tries one burst of the time-lapse…");
        window_.updateControls();
        window_.updateStatusLabel();
        return [this, trial]() -> std::optional<QJsonObject> {
            if (trial->working) return trial->working();
            if (!trial->lapseResult)
            {
                if (trial->clock.elapsed() > 600000) throw Refusal{"The burst was not finished after ten minutes."};
                return std::nullopt;
            }
            const TimelapseFinishResult result = *trial->lapseResult;
            const TimelapseStatus last = trial->lapse;
            trial_.reset();
            window_.updateControls();
            window_.updateStatusLabel();
            emit changed();
            if (result.stacksCompleted == 0)
                throw Refusal{"No stack was made. " + (result.error.isEmpty() ? result.stopReason : result.error)};
            const std::optional<QRect> detail = window_.timelapsePanel_->settings().lunarAnchor;
            trial->working = liveOnWorker([result, last, detail] {
                QJsonObject out{{"folder", result.sessionDir}, {"stacks", result.stacksCompleted},
                    {"framesCaptured", double(last.lastCapturedFrames)}, {"framesStacked", double(last.lastKeptFrames)},
                    {"quality", liveRound(last.lastQuality, 4)}, {"workSeconds", liveRound(last.lastProcessingSeconds, 1)},
                    {"note", "quality only compares stacks of the same target at the same size. workSeconds must stay below intervalSeconds - burstSeconds."}};
                if (!last.lastBurstAlignment.isEmpty()) out["alignment"] = last.lastBurstAlignment;
                if (last.longStacksCompleted > 0) out["longExposureFramesStacked"] = double(last.lastLongFrames);
                const QJsonObject pictures = drawTrialStack(result.sessionDir, detail);
                for (auto it = pictures.begin(); it != pictures.end(); ++it) out[it.key()] = it.value();
                if (!last.warningText.isEmpty()) out["warning"] = last.warningText;
                return out;
            });
            return std::nullopt;
        };
    }

    trial->seconds = options.number("--seconds", 20, 300).value_or(60);
    trial->wantedFlashes = static_cast<int>(options.number("--test-flashes", 0, 30).value_or(0));
    if (trial->wantedFlashes > 0)
    {
        if (window_.watch_ != Watch::MoonFlashes) throw Refusal{"Test flashes belong to the mode Flashes."};
        if (trial->wantedFlashes * 4 > trial->seconds)
            throw Refusal{QString("Allow 4 seconds for each test flash: at least --seconds %1.").arg(4 * trial->wantedFlashes)};
        trial->area = area_;
        if (const auto text = options.text("--test-area")) trial->area = liveBox(*text, {window_.latestFrame_->width, window_.latestFrame_->height});
        if (!trial->area.isValid()) throw Refusal{"Say where the dark ground is with --test-area X,Y,W,H, or measure it first."};
    }
    if (const PointWidth width = window_.currentPointWidth(); width.known()) trial->flashWidth = std::clamp(width.fwhmPixels, 1.5, 12.0);
    if (const GuideStatus guide = session.guider().status().guide; guide.mode == GuideMode::Guiding)
        trial->guiding = KeptGuiding{.stopsBefore = guide.unplannedStops};
    session.setTrialFolder(root);
    window_.beginMonitoring();
    trial_ = trial;
    trial->enter(Trial::Stage::Starting);
    window_.showMessage("Your agent tries the settings. This ends by itself.");
    emit changed();

    return [this, trial]() -> std::optional<QJsonObject> {
        using Stage = Trial::Stage;
        Session& session = *window_.session_;
        const DetectionSummary& now = window_.latestDetection_;
        const auto stop = [&] {
            trial->watched = trial->stage == Stage::Watching ? trial->clock.elapsed() / 1000.0 : 0;
            trial->received = session.acquiredFrames();
            trial->lost = session.droppedFrames();
            trial->pulses = session.guider().status().guide.pulses;
            if (session.mode() == Session::Mode::Monitoring) (void)session.requestMonitoring(false);
            session.setTrialFolder({});
            trial->enter(Stage::Ending);
        };
        if (trial->guiding) trial->guiding->step(session.guider());
        const bool keepsGuiding = trial->guiding && trial->guiding->stopped.isEmpty();
        // The observer may stop Monitoring, or the camera may fail.
        const bool monitoring = session.isRunning() && session.mode() == Session::Mode::Monitoring;
        if ((trial->stage == Stage::Learning || trial->stage == Stage::Placing || trial->stage == Stage::Watching) && !monitoring)
        {
            trial->ended = true;
            stop();
        }
        switch (trial->stage)
        {
        case Stage::Starting:
            if (monitoring && !session.modeChangePending() && window_.latestFrame_)
            {
                trial->folder = session.activeWatchFolder();
                trial->firstLost = session.droppedFrames();
                trial->enter(Stage::Learning);
            }
            else if (trial->clock.elapsed() > 30000) throw Refusal{"The trial did not start. The window says: " + window_.lastMessage_};
            break;
        case Stage::Learning:
            if (now.ready && !now.warmingUp && !settling_ && trial->clock.elapsed() > 500)
            {
                trial->learned = trial->clock.elapsed() / 1000.0;
                if (trial->wantedFlashes > 0)
                {
                    excluded_.reset();
                    ++excludedWanted_;
                    session.setDetectionDisplay(DetectionOverlay::Mask, -1, -1);
                }
                trial->enter(trial->wantedFlashes > 0 ? Stage::Placing : Stage::Watching);
                trial->firstFrame = session.acquiredFrames();
                trial->lockClock.start();
            }
            else if (trial->clock.elapsed() > 120000) throw Refusal{"The detection did not finish learning the picture within two minutes."};
            break;
        case Stage::Placing:
            if (!trial->working)
            {
                if (window_.latestFrame_ && (trial->frames.empty() || trial->frames.back()->frameIndex != window_.latestFrame_->frameIndex)
                    && trial->frames.size() < 8) trial->frames.push_back(window_.latestFrame_);
                if (trial->frames.size() < 8 || (!excluded_ && trial->clock.elapsed() < 6000)) break;
                if (excludedWanted_ > 0 && --excludedWanted_ == 0) window_.updateDetectionDisplay();
                trial->working = liveOnWorker([frames = std::exchange(trial->frames, {}), map = excluded_, area = trial->area, count = trial->wantedFlashes] {
                    return flashPlaces(frames, map, area, count);
                });
            }
            else
            {
                std::optional<QJsonObject> found;
                try { found = trial->working(); }
                catch (const Refusal& refusal)
                {
                    // Told when the watch has ended, so that the next trial can start at once.
                    trial->refused = refusal.why;
                    stop();
                }
                if (!found) break;
                // From flashes that nobody could find to ones that nothing should miss.
                static constexpr double strengths[] = {15, 7, 33, 10, 22};
                for (const QJsonValue& place : (*found)["places"].toArray())
                    trial->places.push_back({QPoint(place[0].toInt(), place[1].toInt()), strengths[trial->places.size() % std::size(strengths)]});
                trial->noise = (*found)["noise"].toDouble();
                trial->working = {};
                trial->enter(Stage::Watching);
                trial->firstFrame = session.acquiredFrames();
                trial->lockClock.start();
            }
            break;
        case Stage::Watching:
        {
            const double step = trial->lockClock.restart() / 1000.0;
            const LockState lock = session.guider().status().lock.state;
            if (lock != LockState::Off) trial->hadLock = true;
            if (lock != LockState::Locked) trial->withoutLock += step;
            if (now.settings.stabilizeDetection && now.stabilizationState != StabilizationState::Locked) trial->withoutStabilization += step;
            if (const auto load = session.processing(); load.level != ProcessingReading::Level::Measuring)
                trial->highestLoad = std::max(trial->highestLoad, load.loadPercent);
            const double elapsed = trial->clock.elapsed() / 1000.0;
            if (const size_t next = trial->drawn.size(); next < trial->places.size()
                && elapsed > (double(next) + 0.3) * trial->seconds / double(trial->places.size()) && !session.blipBusy())
            {
                const TrialFlash& flash = trial->places[next];
                BlipSettings blip;
                blip.x = flash.place.x();
                blip.y = flash.place.y();
                blip.fwhm = trial->flashWidth;
                blip.amplitude = flash.timesNoise * trial->noise;
                blip.frames = 2;
                if (session.requestBlip(blip)) trial->drawn.push_back(flash);
            }
            if (elapsed >= trial->seconds) stop();
            break;
        }
        case Stage::Ending:
            if (session.modeChangePending() || session.mode() == Session::Mode::Monitoring || !session.finishingWork().isEmpty())
            {
                if (trial->clock.elapsed() > 180000) throw Refusal{"The clips of the trial were not written within three minutes."};
                break;
            }
            window_.updateControls();
            window_.updateStatusLabel();
            if (trial->refused.isEmpty()) trial->working = liveOnWorker([folder = trial->folder, drawn = trial->drawn] { return readTrial(folder, drawn); });
            trial->enter(Stage::Reading);
            break;
        case Stage::Reading:
        {
            if (trial->refused.isEmpty() && trial->result.isEmpty())
            {
                auto answer = trial->working();
                if (!answer) break;
                trial->result = *answer;
            }
            if (keepsGuiding && session.guider().status().guide.mode != GuideMode::Guiding && trial->clock.elapsed() < 8000) break;
            if (!trial->refused.isEmpty()) throw Refusal{trial->refused};
            QJsonObject out = trial->result;
            triggers_.clear();
            for (const QJsonValue& row : out["triggers"].toArray()) triggers_.push_back({row["x"].toInt(), row["y"].toInt()});
            out["seconds"] = liveRound(trial->watched, 0);
            out["learningSeconds"] = liveRound(trial->learned, 0);
            if (trial->ended) out["endedEarly"] = "Monitoring stopped before the time was over. The observer or the camera ended it.";
            if (trial->watched > 0)
                out["triggersPerMinute"] = liveRound(60 * out["triggersNotFromTestFlashes"].toDouble() / trial->watched, 1);
            out["framesReceived"] = double(trial->received - std::min(trial->received, trial->firstFrame));
            // Without a first reading, no frame had come yet, and the camera counts from there.
            if (window_.activeCamera() && trial->lost) out["framesLost"] = double(*trial->lost - std::min(*trial->lost, trial->firstLost.value_or(0)));
            out["highestLoadPercent"] = liveRound(trial->highestLoad, 0);
            if (trial->guiding && !keepsGuiding) out["guiding"] = "It stopped by itself and is off now: " + trial->guiding->stopped;
            else if (keepsGuiding) out["guiding"] = QJsonObject{{"pulses", trial->pulses},
                {"now", session.guider().status().guide.mode == GuideMode::Guiding ? "on" : "off"}};
            if (trial->hadLock) out["secondsWithoutLock"] = liveRound(trial->withoutLock, 0);
            if (window_.detectionPanel_->settings().stabilizeDetection)
                out["secondsWithoutStabilization"] = liveRound(trial->withoutStabilization, 0);
            if (!trial->drawn.empty())
            {
                QJsonObject flashes = out["testFlashes"].toObject();
                flashes["widthPixels"] = liveRound(trial->flashWidth, 1);
                flashes["framesEach"] = 2;
                flashes["meaning"] = "timesNoise is the brightest pixel over the noise of the ground. A flash must pass sigma on minPixels pixels, so its brightest pixel must be clearly above sigma.";
                out["testFlashes"] = flashes;
            }
            out["report"] = QDir(trial->folder).filePath("report.html");
            trial_.reset();
            emit changed();
            return out;
        }
        }
        return std::nullopt;
    };
}
