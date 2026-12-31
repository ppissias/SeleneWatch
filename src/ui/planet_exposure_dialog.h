#pragma once

#include "autotune/planet_exposure.h"

#include <QtCore/QDeadlineTimer>
#include <QtCore/QElapsedTimer>
#include <QtCore/QPointF>
#include <QtWidgets/QDialog>

#include <functional>
#include <optional>
#include <vector>

class PreviewWidget;
class QDoubleSpinBox;
class QLabel;
class QPushButton;
class QTimer;

// Feature-141: helps to find the two exposures of a time-lapse of a planet and its moons.
// It measures and shows, and changes the camera only when a button is pressed. It is modal,
// so that nothing can be started while the long exposure is being tried, and it closes only
// after the camera has the observer's exposure again.
class PlanetExposureDialog final : public QDialog
{
    Q_OBJECT
public:
    struct Input
    {
        double ownSeconds{0};                      // the exposure of the camera now
        double shortest{0}, longest{0};            // of the camera, in seconds
        double longSeconds{0};                     // the time-lapse's long exposure; 0 when none is set
        LongBurstPlan plan;
        int answerMs{10000};                       // how long the camera may take, besides its exposures
        std::function<bool()> available;           // Preview still runs and the camera may be changed
        std::function<void(double)> tryExposure;   // of the camera only
        std::function<void(double)> setExposure;   // as if the observer had set it
        std::function<void(double)> setLongExposure;
    };
    PlanetExposureDialog(Input input, QWidget* parent);

    // The picture of the window's preview.
    void setPicture(const QImage& picture);
    void addFrame(const Frame& frame, bool settling);
    // The camera reports its exposure.
    void readback(double seconds);
    void reject() override;
    [[nodiscard]] bool previewEnded() const { return ended_; }

private:
    void ask(double seconds, bool longExposure, const std::function<void(double)>& how);
    void measurePlanetIn(const Frame& frame);
    void addToSpot(const Frame& frame);
    void clickAt(QPoint place);
    void showSpot(const SpotExposure& spot);
    void poll();
    void refresh();
    [[nodiscard]] double shortestLong() const;

    struct Asked { double seconds; bool longExposure; };
    Input input_;
    double own_{0};
    std::optional<double> long_;       // while the camera has the long exposure
    std::optional<Asked> asked_;       // until the camera reports it
    QDeadlineTimer deadline_;
    bool closing_{false}, unconfirmed_{false}, ended_{false};

    std::vector<PlanetExposure> planets_; // the last few frames
    QElapsedTimer sincePlanet_;
    double suggestedOwn_{0};
    std::optional<QPointF> place_;
    std::optional<SpotMeasurement> spot_; // while it is being measured
    QElapsedTimer spotTime_;

    PreviewWidget* picture_;
    QLabel *planetText_, *longText_, *spotText_, *state_;
    QPushButton *use_, *try_, *back_, *take_;
    QDoubleSpinBox* longExposure_; // ms
    QTimer* timer_;
};
