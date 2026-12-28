#pragma once

#include <QtWidgets/QWidget>

#include <functional>
#include <vector>

class CameraSettingsEditor;
class QDoubleSpinBox;
class QLabel;

// Exposure and Gain in the windows of a polar alignment, which lock the main
// window (Feature-127). They change the values of Camera settings. A change
// during a solve would cancel it, so it is kept and sent before the next image.
class PolarCameraBox final : public QWidget
{
public:
    struct Camera
    {
        CameraSettingsEditor* controls = nullptr;
        // A change was sent, and the camera has not read it back yet.
        std::function<bool()> unanswered;
    };
    explicit PolarCameraBox(Camera camera);
    // While an image is taken and solved.
    void setSolving(bool solving);
    // Sends a change that was kept. True when the camera has them all: an image may be taken.
    bool settled();

private:
    struct Field
    {
        int id;
        double scale; // Units of the camera for one unit of the box.
        QDoubleSpinBox* box;
        bool changed = false;
    };
    [[nodiscard]] bool waiting() const;
    void addField(int id, const QString& name, double scale, double most, const char* objectName);
    Camera camera_;
    std::vector<Field> fields_;
    QLabel* note_;
    bool solving_ = false;
};
