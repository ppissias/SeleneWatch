#include "ui/planet_exposure_dialog.h"

#include "ui/preview_widget.h"

#include <QtCore/QTimer>
#include <QtWidgets/QDoubleSpinBox>
#include <QtWidgets/QGroupBox>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace {

QString ms(double seconds) { return QString::number(1000 * seconds, 'g', 3) + " ms"; }
QString percent(double share) { return QString::number(std::lround(100 * share)) + "%"; }

QLabel* text(const char* name)
{
    auto* label = new QLabel;
    label->setObjectName(name);
    label->setWordWrap(true);
    return label;
}

QPushButton* button(const char* name)
{
    auto* out = new QPushButton;
    out->setObjectName(name);
    out->setAutoDefault(false);
    return out;
}

} // namespace

PlanetExposureDialog::PlanetExposureDialog(Input input, QWidget* parent)
    : QDialog(parent), input_(std::move(input)), own_(input_.ownSeconds)
{
    setObjectName("planetExposureDialog");
    setWindowTitle("Find the two exposures");
    resize(960, 600);
    auto* layout = new QHBoxLayout(this);
    picture_ = new PreviewWidget;
    picture_->setObjectName("planetExposurePicture");
    picture_->setPixelSelectionEnabled(false);
    picture_->setMinimumSize(320, 240);
    layout->addWidget(picture_, 1);
    auto* side = new QWidget;
    side->setFixedWidth(330);
    layout->addWidget(side);
    auto* column = new QVBoxLayout(side);
    column->setContentsMargins(0, 0, 0, 0);

    auto* planet = new QGroupBox("1. The planet: your exposure");
    auto* planetLayout = new QVBoxLayout(planet);
    planetText_ = text("planetExposurePlanet");
    use_ = button("planetExposureUse");
    use_->setToolTip("Sets the exposure of the camera, as if you had set it yourself. The gain stays.");
    auto* gain = text("planetExposureGain");
    gain->setText("If the exposure becomes long, close this window and raise the gain instead: short exposures keep the planet sharp.");
    planetLayout->addWidget(planetText_);
    planetLayout->addWidget(use_);
    planetLayout->addWidget(gain);
    column->addWidget(planet);

    auto* moons = new QGroupBox("2. The moons: the long exposure");
    auto* moonsLayout = new QVBoxLayout(moons);
    longText_ = text("planetExposureLong");
    auto* row = new QHBoxLayout;
    longExposure_ = new QDoubleSpinBox;
    longExposure_->setObjectName("planetExposureLongMs");
    longExposure_->setDecimals(0);
    longExposure_->setSuffix(" ms");
    try_ = button("planetExposureTry");
    try_->setToolTip("The camera takes this exposure for as long as you try it. The gain stays.");
    row->addWidget(longExposure_);
    row->addWidget(try_, 1);
    back_ = button("planetExposureBack");
    spotText_ = text("planetExposureSpot");
    take_ = button("planetExposureTake");
    take_->setToolTip("Sets Long exposure in the Time-lapse panel.");
    moonsLayout->addWidget(longText_);
    moonsLayout->addLayout(row);
    moonsLayout->addWidget(back_);
    moonsLayout->addWidget(spotText_);
    moonsLayout->addWidget(take_);
    column->addWidget(moons);
    column->addStretch(1);
    state_ = text("planetExposureState");
    column->addWidget(state_);
    auto* close = button("planetExposureClose");
    close->setText("Close");
    column->addWidget(close);

    longExposure_->setMaximum(1000 * input_.plan.longestExposureSeconds);
    const double first = input_.longSeconds > 0 ? input_.longSeconds : 10 * own_;
    longExposure_->setMinimum(std::min(longExposure_->maximum(), shortestLong()));
    longExposure_->setValue(1000 * first);

    connect(use_, &QPushButton::clicked, this, [this] { ask(suggestedOwn_, false, input_.setExposure); });
    connect(try_, &QPushButton::clicked, this, [this] { ask(longExposure_->value() / 1000, true, input_.tryExposure); });
    connect(back_, &QPushButton::clicked, this, [this] { ask(own_, false, input_.tryExposure); });
    connect(take_, &QPushButton::clicked, this, [this] {
        if (!long_) return;
        input_.setLongExposure(*long_);
        state_->setText(QString("Long exposure in the Time-lapse panel is now %1.").arg(ms(*long_)));
    });
    connect(longExposure_, &QDoubleSpinBox::valueChanged, this, &PlanetExposureDialog::refresh);
    connect(close, &QPushButton::clicked, this, &PlanetExposureDialog::reject);
    connect(picture_, &PreviewWidget::pointClicked, this, [this](QPoint place) { clickAt(place); });
    timer_ = new QTimer(this);
    connect(timer_, &QTimer::timeout, this, &PlanetExposureDialog::poll);
    timer_->start(200);
    refresh();
}

double PlanetExposureDialog::shortestLong() const
{
    // The time-lapse needs three times the planet's exposure, and the camera may round.
    return std::ceil(3030 * own_);
}

void PlanetExposureDialog::setPicture(const QImage& picture)
{
    if (!asked_) picture_->setImage(picture);
}

void PlanetExposureDialog::ask(double seconds, bool longExposure, const std::function<void(double)>& how)
{
    if (asked_ || !input_.available()) return;
    asked_ = Asked{seconds, longExposure};
    // A camera may finish an exposure first.
    deadline_ = QDeadlineTimer(input_.answerMs + static_cast<int>(4000 * std::max({seconds, own_, long_.value_or(0)})));
    spot_.reset();
    state_->clear();
    try { how(seconds); }
    catch (const std::exception& e)
    {
        asked_.reset();
        unconfirmed_ = closing_;
        closing_ = false;
        state_->setText(QString::fromUtf8(e.what()));
    }
    refresh();
}

void PlanetExposureDialog::readback(double seconds)
{
    // Cameras round an exposure to the time of a row.
    const auto near = [seconds](double wanted) { return std::abs(seconds - wanted) <= std::max(0.02 * wanted, std::min(30e-6, 0.2 * wanted)); };
    if (asked_ && !near(asked_->seconds)) return; // a change from before
    if (asked_ && asked_->longExposure) long_ = seconds;
    else
    {
        own_ = seconds;
        long_.reset();
        longExposure_->setMinimum(std::min(longExposure_->maximum(), shortestLong()));
    }
    asked_.reset();
    planets_.clear();
    if (closing_)
    {
        if (long_) ask(own_, false, input_.tryExposure);
        else QDialog::reject();
        return;
    }
    picture_->setAnchorBox({});
    if (long_ && place_) clickAt(place_->toPoint()); // The same moon again.
    refresh();
}

void PlanetExposureDialog::addFrame(const Frame& frame, bool settling)
{
    if (asked_ || closing_ || settling || hasTestFlash(frame)) return;
    if (long_) addToSpot(frame);
    else measurePlanetIn(frame);
}

void PlanetExposureDialog::measurePlanetIn(const Frame& frame)
{
    if (sincePlanet_.isValid() && sincePlanet_.elapsed() < 300) return;
    sincePlanet_.start();
    if (const auto planet = measurePlanet(frame, own_)) planets_.push_back(*planet);
    else planets_.clear();
    if (planets_.size() > 7) planets_.erase(planets_.begin());
    refresh();
}

void PlanetExposureDialog::clickAt(QPoint place)
{
    if (!long_ || asked_) return;
    place_ = QPointF(place);
    spot_.emplace(place.x(), place.y());
    spotTime_.invalidate();
    picture_->setAnchorBox({});
    spotText_->setText("Measuring…");
}

void PlanetExposureDialog::addToSpot(const Frame& frame)
{
    if (!spot_) return;
    if (!spotTime_.isValid()) spotTime_.start();
    if (!spot_->add(frame))
    {
        spot_.reset();
        place_.reset();
        spotText_->setText("The picture is too small, or its format has changed. Click the moon again.");
        return;
    }
    spotText_->setText(QString("Measuring… %1 frames").arg(spot_->frames()));
    const bool enough = spot_->frames() >= 10 && spotTime_.elapsed() >= 3000;
    if (!enough && spotTime_.elapsed() < 10000) return;
    if (const auto result = spot_->result(*long_, input_.plan))
    {
        spot_.reset();
        showSpot(*result);
    }
}

void PlanetExposureDialog::showSpot(const SpotExposure& spot)
{
    using State = SpotExposure::State;
    if (spot.state == State::Nothing)
    {
        place_.reset();
        spotText_->setText("Nothing stands out here. Click closer to the moon, or try a longer exposure.");
        return;
    }
    place_ = QPointF(spot.x, spot.y);
    picture_->setAnchorBox(QRect(static_cast<int>(std::lround(spot.x)) - 8, static_cast<int>(std::lround(spot.y)) - 8, 17, 17), "Measured spot");
    const QString snr = QString::number(spot.signalToNoise, 'f', spot.signalToNoise < 10 ? 1 : 0);
    // The box takes the exposure to try; the camera waits for the button.
    const auto suggest = [&] { longExposure_->setValue(1000 * spot.secondsToTry); };
    if (spot.state == State::Clear)
        spotText_->setText(QString("Clear at %1: signal-to-noise %2 in a stack of %3 frames.").arg(ms(*long_), snr)
            .arg(input_.plan.frames(*long_)));
    else if (spot.state == State::BurntOut && 1000 * spot.secondsToTry >= longExposure_->minimum())
    {
        spotText_->setText(QString("Burnt out at %1. For detail on this moon, try %2. Otherwise it stays as it is: in the joined "
            "picture, burnt-out places come from the short stacks.").arg(ms(*long_), ms(spot.secondsToTry)));
        suggest();
    }
    else if (spot.state == State::BurntOut)
        spotText_->setText(QString("Burnt out at %1, and a long exposure cannot be much shorter. In the joined picture this moon comes "
            "from the short stacks.").arg(ms(*long_)));
    else if (spot.secondsToTry > 0)
    {
        spotText_->setText(QString("Too faint at %1: signal-to-noise %2, and %3 is needed. Try %4.")
            .arg(ms(*long_), snr).arg(SpotExposure::kClear).arg(ms(spot.secondsToTry)));
        suggest();
    }
    else spotText_->setText(QString("Too faint: signal-to-noise %1 at %2. Even %3 is not enough with this gain and capture window.")
        .arg(snr, ms(*long_), ms(input_.plan.longestExposureSeconds)));
}

void PlanetExposureDialog::poll()
{
    if (!input_.available())
    {
        // The next start uses the exposure of the camera panel.
        ended_ = true;
        QDialog::reject();
        return;
    }
    if (!asked_ || !deadline_.hasExpired()) return;
    asked_.reset();
    unconfirmed_ = true;
    closing_ = false;
    state_->setText("The camera did not confirm the exposure. Close this window, then stop and start Preview before you observe.");
    refresh();
}

void PlanetExposureDialog::reject()
{
    if (closing_) return;
    if (unconfirmed_ || !input_.available() || (!long_ && !asked_))
    {
        QDialog::reject();
        return;
    }
    closing_ = true;
    if (asked_) refresh(); // First the change under way, then back.
    else ask(own_, false, input_.tryExposure);
}

void PlanetExposureDialog::refresh()
{
    const bool ready = !asked_ && !closing_ && !unconfirmed_;
    if (asked_) state_->setText(QString("Changing the exposure to %1…").arg(ms(asked_->seconds)));
    else if (state_->text().startsWith("Changing")) state_->clear();

    // The planet: the middle one of the last few frames.
    suggestedOwn_ = 0;
    if (long_) planetText_->setText(QString("Measured again at your own exposure of %1.").arg(ms(own_)));
    else if (planets_.empty()) planetText_->setText("No planet found in the picture yet.");
    else
    {
        std::vector<PlanetExposure> sorted = planets_;
        std::ranges::sort(sorted, {}, &PlanetExposure::level);
        const PlanetExposure& planet = sorted[sorted.size() / 2];
        const double better = std::clamp(planet.secondsForAim, input_.shortest, input_.longest);
        const QString measured = QString("Brightest part: %1 of the range at %2. Aim: %3 to %4.").arg(percent(planet.level), ms(own_),
            percent(PlanetExposure::kLow), percent(PlanetExposure::kHigh));
        if (planet.burntOut) planetText_->setText(QString("The planet is burnt out at %1. Try %2.").arg(ms(own_), ms(better)));
        else if (planet.level >= PlanetExposure::kLow && planet.level <= PlanetExposure::kHigh) planetText_->setText(measured + " Good.");
        else planetText_->setText(measured + QString(" %1 would give %2.").arg(ms(better), percent(PlanetExposure::kAim)));
        if (planet.burntOut || planet.level < PlanetExposure::kLow || planet.level > PlanetExposure::kHigh) suggestedOwn_ = better;
    }
    use_->setText(suggestedOwn_ > 0 ? "Use " + ms(suggestedOwn_) : "Use");
    use_->setEnabled(ready && suggestedOwn_ > 0);

    const bool possible = shortestLong() <= longExposure_->maximum();
    longText_->setText(!possible ? QString("Your exposure is too long for a second one: it must be at least three times longer, and at most %1.")
            .arg(ms(input_.plan.longestExposureSeconds))
        : long_ ? "Click a moon in the picture. A star or a hot pixel looks the same to the measurement."
        : "Try a long exposure, then click a moon in the picture. The planet burns out, and that is expected.");
    const double wanted = longExposure_->value() / 1000;
    const bool on = long_ && std::abs(*long_ - wanted) < 0.0005;
    longExposure_->setEnabled(ready && possible);
    try_->setText(on ? ms(wanted) + " is on" : "Try " + ms(wanted));
    try_->setEnabled(ready && possible && !on);
    back_->setText("Back to " + ms(own_));
    back_->setEnabled(ready && long_);
    take_->setText(long_ ? "Use " + ms(*long_) + " as long exposure" : "Use as long exposure");
    take_->setEnabled(ready && long_);
    if (!long_) spotText_->clear();
    picture_->setPointEditing(ready && long_.has_value());
    if (!long_) picture_->setAnchorBox({});
}
