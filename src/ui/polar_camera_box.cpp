#include "ui/polar_camera_box.h"

#include "ui/cameras/camera_settings_editor.h"
#include "ui/widgets/control_help.h"

#include <QtCore/QTimer>
#include <QtWidgets/QDoubleSpinBox>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>

#include <algorithm>
#include <utility>

namespace {
// Every camera family numbers Exposure 0, in microseconds, and Gain 1, in its own units.
constexpr int kExposure = 0, kGain = 1;
constexpr double kLongestMs = 30000; // The solver takes no longer exposures.
}

PolarCameraBox::PolarCameraBox(Camera camera)
    : camera_(std::move(camera))
{
    setObjectName("polarCamera");
    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(0,0,0,0);
    addField(kExposure,"Exposure",1000,kLongestMs,"polarExposure");
    addField(kGain,"Gain",1,1e9,"polarGain");
    note_ = new QLabel;
    note_->setObjectName("polarCameraNote");
    row->addWidget(note_);
    row->addStretch();
    installControlHelp(this);
    auto* timer = new QTimer(this);
    connect(timer,&QTimer::timeout,this,[this] { settled(); });
    timer->start(100);
}

void PolarCameraBox::addField(int id, const QString& name, double scale, double most, const char* objectName)
{
    const auto range = camera_.controls->controlRange(id);
    const auto value = camera_.controls->controlValue(id);
    if (!range || !value) return;
    auto* box = new QDoubleSpinBox;
    box->setObjectName(objectName);
    box->setDecimals(id == kExposure ? 1 : 0);
    box->setRange(range->first/scale,std::min(most,range->second/scale));
    box->setValue(*value/scale);
    box->setStepType(QAbstractSpinBox::AdaptiveDecimalStepType);
    box->setKeyboardTracking(false);
    box->setEnabled(camera_.controls->canChange(id));
    if (id == kExposure) box->setSuffix(" ms");
    box->setToolTip(id == kExposure ? "The exposure of Camera settings, up to 30 seconds. The next image uses it. "
        "A longer exposure shows more stars, but each step then takes longer."
        : "The gain of Camera settings, in the camera's own units. The next image uses it. More gain shows fainter stars and more noise.");
    auto* label = new QLabel(name);
    label->setBuddy(box);
    layout()->addWidget(label);
    layout()->addWidget(box);
    const size_t index = fields_.size();
    fields_.push_back({id,scale,box});
    connect(box,&QDoubleSpinBox::valueChanged,this,[this,index] {
        fields_[index].changed = true;
        settled();
    });
}

void PolarCameraBox::setSolving(bool solving)
{
    solving_ = solving;
    settled();
}

// Camera settings gathers quick changes for a moment before it sends them.
bool PolarCameraBox::waiting() const
{
    return camera_.controls->liveEditPending() || camera_.unanswered();
}

bool PolarCameraBox::settled()
{
    if (!solving_ && !waiting())
        for (Field& field : fields_)
            if (std::exchange(field.changed,false)) camera_.controls->setControlValue(field.id,field.box->value()*field.scale);
    const bool kept = std::any_of(fields_.begin(),fields_.end(),[](const Field& field) { return field.changed; });
    const bool sent = waiting();
    note_->setText(kept ? "For the next image" : sent ? "Waiting for the camera…" : QString());
    return !sent && !kept && !solving_;
}
