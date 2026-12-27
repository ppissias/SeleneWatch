#include "ui/cameras/simulated_camera_panel.h"

#include "ui/widgets/collapsible_section.h"

#include <QtCore/QSettings>
#include <QtCore/QSignalBlocker>
#include <QtWidgets/QBoxLayout>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QDoubleSpinBox>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QSlider>

#include <cmath>

namespace {

constexpr double kAgeSteps = 10; // Slider steps for each day.

} // namespace

SimulatedCameraPanel::SimulatedCameraPanel(std::shared_ptr<SimulatedCameraApi> api, double apertureMm, double focalLengthMm, QWidget* parent)
    : CameraPanel(api, parent)
    , simulated_(std::move(api))
{
    setObjectName("simulatedCameraPanel");
    // Its own names, so that the panel of a real camera keeps the usual ones.
    if (auto* cameras = findChild<QComboBox*>("asiCameras"))
    {
        cameras->setObjectName("simulatedCameras");
        cameras->setToolTip("The camera to imitate. The ASI120MM was measured on real recordings; the others follow the maker's data. "
            "The ASI2600MM draws 26 megapixels, which needs a fast computer and much memory.");
    }
    if (auto* refresh = findChild<QPushButton*>("refreshCameras"))
    {
        refresh->setObjectName("refreshSimulatedCameras");
        refresh->hide(); // They are always there.
    }
    if (auto* apply = findChild<QPushButton*>("applyCamera")) apply->setObjectName("applySimulatedCamera");
    if (auto* readback = findChild<QLabel*>("cameraReadback")) readback->setObjectName("simulatedCameraReadback");

    auto* section = new CollapsibleSection("Simulated telescope and sky", "simulatedCamera/expanded", true, this);
    auto* form = new QFormLayout;
    section->contentLayout()->addLayout(form);
    const auto number = [&](const QString& label, const char* name, double low, double high, int decimals, const QString& unit, const QString& tip) {
        auto* box = new QDoubleSpinBox(section);
        box->setObjectName(name);
        box->setDecimals(decimals);
        box->setRange(low, high);
        box->setSuffix(unit);
        box->setSingleStep(decimals == 0 ? 10 : decimals == 1 ? 0.5 : 0.05);
        box->setKeyboardTracking(false);
        box->setToolTip(tip);
        form->addRow(label, box);
        return box;
    };
    picture_ = new QComboBox(section);
    picture_->setObjectName("simulatedPicture");
    picture_->addItem("Moon", int(SimulatedPicture::Moon));
    picture_->addItem("Stars", int(SimulatedPicture::Stars));
    picture_->setToolTip("Stars: the star field where a telescope simulator of ASCOM or EQMOD points, at the present time and at your place. "
        "It is drawn from the star database of ASTAP on this PC, and a plate solver can solve it.");
    form->addRow("Picture:", picture_);
    aperture_ = number("Aperture:", "simulatedAperture", 20, 2000, 0, " mm", "The diameter of the simulated telescope. More aperture gives more light and a sharper picture.");
    focalLength_ = number("Focal length:", "simulatedFocalLength", 50, 20000, 0, " mm", "With the camera's pixels it gives the scale of the picture.");
    angle_ = number("Camera angle:", "simulatedAngle", -180, 180, 0, "°", "How far north is turned from the top of the picture, counter-clockwise. Guiding has to find it out by calibration.");
    mirrored_ = new QCheckBox("Mirrored, as by a star diagonal", section);
    mirrored_->setObjectName("simulatedMirrored");
    form->addRow(QString(), mirrored_);

    now_ = new QCheckBox("The Moon's phase of now", section);
    now_->setObjectName("simulatedNow");
    now_->setToolTip("Without it, choose a phase below. The side that the Moon turns to us is always the one of now.");
    form->addRow("Moon:", now_);
    age_ = new QSlider(Qt::Horizontal, section);
    age_->setObjectName("simulatedAge");
    age_->setRange(0, static_cast<int>(SimulatedSkySettings::kSynodicDays * kAgeSteps));
    age_->setTracking(false);
    form->addRow("Phase:", age_);
    phase_ = new QLabel(section);
    phase_->setObjectName("simulatedPhase");
    form->addRow(QString(), phase_);

    seeing_ = number("Seeing:", "simulatedSeeing", 0, 15, 1, "″", "The width of a point of light in the air. 2″ is a good night, 5″ a poor one.");
    airSpeed_ = number("Speed of the air:", "simulatedAirSpeed", 0.1, 10, 1, " ×", "How fast the picture shakes and boils.");
    noise_ = number("Noise:", "simulatedNoise", 0, 5, 2, " ×", "1 is the noise that light and sensor really have.");
    scattered_ = number("Scattered light:", "simulatedScattered", 0, 5, 2, " ×", "The glow of the sunlit part over the dark side. 1 was measured with an 80 mm telescope on 13 December 2026. Haze gives more.");
    driftRa_ = number("Mount drift, RA:", "simulatedDriftRa", -5, 5, 2, "″/s", "How fast the Moon moves away while the simulated mount is connected.");
    driftDec_ = number("Mount drift, Dec:", "simulatedDriftDec", -5, 5, 2, "″/s", "How fast the Moon moves away while the simulated mount is connected.");
    backlash_ = number("Dec backlash:", "simulatedBacklash", 0, 60, 1, "″", "Slack in the simulated mount's declination gear after each change of direction.");

    axisUp_ = number("Polar axis too high:", "simulatedAxisUp", -900, 900, 1, "′", "How crooked the mount stands, for the stars only: the pole of the mount above the true pole, in arcminutes. "
        "Negative is too low. The mount knows nothing of it, so the telescope looks beside the place that the mount reports.");
    axisEast_ = number("Polar axis too far east:", "simulatedAxisEast", -1800, 1800, 1, "′", "The same to the side: how far the base is turned, in arcminutes. Negative is too far west.");
    for (QDoubleSpinBox* box : {axisUp_, axisEast_}) box->setSingleStep(10);

    centre_ = new QPushButton("Centre the Moon", section);
    centre_->setObjectName("simulatedCentre");
    centre_->setToolTip("Puts the Moon back to the middle of the sensor, wherever the mount points.");
    form->addRow(centre_);
    mountNote_ = new QLabel(section);
    mountNote_->setObjectName("simulatedMountNote");
    mountNote_->setWordWrap(true);
    form->addRow(mountNote_);
    auto* limits = new QLabel("The light of the dark side was measured on two evenings of December 2026. Other phases, telescopes and cameras are calculated.", section);
    limits->setWordWrap(true);
    limits->setStyleSheet("color:gray;");
    form->addRow(limits);
    if (auto* own = qobject_cast<QBoxLayout*>(layout())) own->insertWidget(own->count() - 1, section);

    const QSettings saved;
    const auto value = [&](const char* name, double fallback) { return saved.value(QString("simulatedCamera/%1").arg(name), fallback).toDouble(); };
    SimulatedSkySettings sky;
    if (value("picture", 0) == int(SimulatedPicture::Stars)) sky.picture = SimulatedPicture::Stars;
    sky.apertureMm = value("aperture", apertureMm > 0 ? apertureMm : sky.apertureMm);
    sky.focalLengthMm = value("focalLength", focalLengthMm > 0 ? focalLengthMm : sky.focalLengthMm);
    sky.cameraAngleDeg = value("angle", sky.cameraAngleDeg);
    sky.mirrored = value("mirrored", 0) != 0;
    if (const double age = value("age", -1); age >= 0) sky.moonAgeDays = age;
    sky.seeingArcsec = value("seeing", sky.seeingArcsec);
    sky.airSpeed = value("airSpeed", sky.airSpeed);
    sky.noise = value("noise", sky.noise);
    sky.scatteredLight = value("scattered", sky.scatteredLight);
    sky.axis = {value("axisUp", 0), value("axisEast", 0)};
    driftRa_->setValue(value("driftRa", Mount{}.driftRa));
    driftDec_->setValue(value("driftDec", Mount{}.driftDec));
    backlash_->setValue(value("backlash", Mount{}.backlash));
    setSkySettings(sky);

    for (QDoubleSpinBox* box : {aperture_, focalLength_, angle_, seeing_, airSpeed_, noise_, scattered_, axisUp_, axisEast_})
        connect(box, &QDoubleSpinBox::valueChanged, this, &SimulatedCameraPanel::applySky);
    connect(picture_, &QComboBox::currentIndexChanged, this, &SimulatedCameraPanel::applySky);
    for (QCheckBox* box : {mirrored_, now_}) connect(box, &QCheckBox::toggled, this, &SimulatedCameraPanel::applySky);
    connect(age_, &QSlider::valueChanged, this, &SimulatedCameraPanel::applySky);
    for (QDoubleSpinBox* box : {driftRa_, driftDec_, backlash_})
        connect(box, &QDoubleSpinBox::valueChanged, this, [this] {
            QSettings settings;
            settings.setValue("simulatedCamera/driftRa", driftRa_->value());
            settings.setValue("simulatedCamera/driftDec", driftDec_->value());
            settings.setValue("simulatedCamera/backlash", backlash_->value());
            emit mountChanged();
        });
    connect(centre_, &QPushButton::clicked, this, &SimulatedCameraPanel::centreRequested);
}

SimulatedSkySettings SimulatedCameraPanel::skySettings() const
{
    SimulatedSkySettings sky;
    sky.picture = static_cast<SimulatedPicture>(picture_->currentData().toInt());
    sky.apertureMm = aperture_->value();
    sky.focalLengthMm = focalLength_->value();
    sky.cameraAngleDeg = angle_->value();
    sky.mirrored = mirrored_->isChecked();
    if (!now_->isChecked()) sky.moonAgeDays = age_->value() / kAgeSteps;
    sky.seeingArcsec = seeing_->value();
    sky.airSpeed = airSpeed_->value();
    sky.noise = noise_->value();
    sky.scatteredLight = scattered_->value();
    sky.axis = {axisUp_->value(), axisEast_->value()};
    return sky;
}

void SimulatedCameraPanel::setSkySettings(const SimulatedSkySettings& sky)
{
    {
        std::vector<QSignalBlocker> quiet;
        for (QObject* control : std::initializer_list<QObject*>{picture_, aperture_, focalLength_, angle_, seeing_, airSpeed_, noise_, scattered_, axisUp_, axisEast_, mirrored_, now_, age_})
            quiet.emplace_back(control);
        picture_->setCurrentIndex(picture_->findData(int(sky.picture)));
        aperture_->setValue(sky.apertureMm);
        focalLength_->setValue(sky.focalLengthMm);
        angle_->setValue(sky.cameraAngleDeg);
        mirrored_->setChecked(sky.mirrored);
        now_->setChecked(!sky.moonAgeDays);
        if (sky.moonAgeDays) age_->setValue(static_cast<int>(std::lround(*sky.moonAgeDays * kAgeSteps)));
        seeing_->setValue(sky.seeingArcsec);
        airSpeed_->setValue(sky.airSpeed);
        noise_->setValue(sky.noise);
        scattered_->setValue(sky.scatteredLight);
        axisUp_->setValue(sky.axis.upArcmin);
        axisEast_->setValue(sky.axis.eastArcmin);
    }
    applySky();
}

void SimulatedCameraPanel::applySky()
{
    const SimulatedSkySettings sky = skySettings();
    simulated_->sky().setSettings(sky);
    showWhatCounts(sky.picture);
    const double lit = SimulatedSky::litShare(sky);
    phase_->setText(sky.moonAgeDays ? QString("%1 days after new Moon, %2 % lit").arg(*sky.moonAgeDays, 0, 'f', 1).arg(100 * lit, 0, 'f', 0)
                                    : QString("%1 % lit").arg(100 * lit, 0, 'f', 0));
    QSettings settings;
    const auto keep = [&](const char* name, double value) { settings.setValue(QString("simulatedCamera/%1").arg(name), value); };
    keep("picture", int(sky.picture));
    keep("aperture", sky.apertureMm);
    keep("focalLength", sky.focalLengthMm);
    keep("angle", sky.cameraAngleDeg);
    keep("mirrored", sky.mirrored ? 1 : 0);
    keep("age", sky.moonAgeDays.value_or(-1));
    keep("seeing", sky.seeingArcsec);
    keep("airSpeed", sky.airSpeed);
    keep("noise", sky.noise);
    keep("scattered", sky.scatteredLight);
    keep("axisUp", sky.axis.upArcmin);
    keep("axisEast", sky.axis.eastArcmin);
    // The window works with the scale of this telescope while the camera is chosen.
    emit availabilityChanged();
}

// The stars have no phase, no scattered light, and no drift: they stand where they are.
// Where the mount looks among them, its crooked axis decides.
void SimulatedCameraPanel::showWhatCounts(SimulatedPicture picture)
{
    const bool moon = picture == SimulatedPicture::Moon;
    for (QWidget* control : std::initializer_list<QWidget*>{now_, scattered_, driftRa_, driftDec_, backlash_, centre_}) control->setEnabled(moon);
    for (QWidget* control : std::initializer_list<QWidget*>{axisUp_, axisEast_}) control->setEnabled(!moon);
    age_->setEnabled(moon && !now_->isChecked());
}

SimulatedCameraPanel::Mount SimulatedCameraPanel::mount() const { return {driftRa_->value(), driftDec_->value(), backlash_->value()}; }

void SimulatedCameraPanel::turnKnobs(double up, double east)
{
    axisUp_->setValue(axisUp_->value() + up);
    axisEast_->setValue(axisEast_->value() + east);
}

void SimulatedCameraPanel::setMountNote(const QString& text) { mountNote_->setText(text); }

CameraSupport SimulatedCameraPanel::checkSupport()
{
    CameraSupport support = CameraPanel::checkSupport();
    support.library = "part of SeleneWatch";
    return support;
}

QString SimulatedCameraPanel::installHint() const { return "Nothing to install. It is a testing tool: View → Testing tools."; }
