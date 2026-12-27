#pragma once

#include "simulation/simulated_camera.h"
#include "ui/cameras/camera_panel.h"

#include <memory>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QPushButton;
class QSlider;

// Feature-118: the camera panel of the simulated camera. Exposure, gain and ROI are
// set as for a real one; below them stand the telescope, the Moon, the air and the
// mount that it pretends to have. A change is used at once, also during a preview,
// and is saved in the program's settings under simulatedCamera/.
class SimulatedCameraPanel final : public CameraPanel
{
    Q_OBJECT
public:
    static constexpr const char* kSourceKey = "simulated";

    // How the simulated mount misbehaves: arcseconds per second, and arcseconds.
    struct Mount
    {
        double driftRa{0.10}, driftDec{0.25}, backlash{0};
    };

    // Aperture and focal length are the observer's own telescope, for the first use.
    SimulatedCameraPanel(std::shared_ptr<SimulatedCameraApi> api, double apertureMm, double focalLengthMm, QWidget* parent = nullptr);

    [[nodiscard]] QString sourceName() const override { return "Simulated camera (testing)"; }
    [[nodiscard]] QString sourceKey() const override { return kSourceKey; }
    [[nodiscard]] CameraSupport checkSupport() override;
    [[nodiscard]] QString installHint() const override;

    [[nodiscard]] SimulatedSky& sky() const { return simulated_->sky(); }
    [[nodiscard]] SimulatedSkySettings skySettings() const;
    void setSkySettings(const SimulatedSkySettings& settings);
    [[nodiscard]] Mount mount() const;
    // Moves the crooked axis by so many arcminutes, as the knobs of the mount do.
    void turnKnobs(double up, double east);
    // What the picture follows, or why it does not.
    void setMountNote(const QString& text);

signals:
    void mountChanged();
    void centreRequested();

private:
    void applySky();
    void showWhatCounts(SimulatedPicture picture);

    std::shared_ptr<SimulatedCameraApi> simulated_;
    QComboBox* picture_;
    QPushButton* centre_;
    QDoubleSpinBox *aperture_, *focalLength_, *angle_, *seeing_, *airSpeed_, *noise_, *scattered_;
    QDoubleSpinBox *driftRa_, *driftDec_, *backlash_, *axisUp_, *axisEast_;
    QCheckBox *mirrored_, *now_;
    QSlider* age_;
    QLabel *phase_, *mountNote_;
};
