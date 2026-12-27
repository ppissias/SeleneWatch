#pragma once

#include "mounts/ascom_mount.h"

#include <QtCore/QString>

#include <string>
#include <utility>

// The simulator's own place, given back at the end.
class SimulatorPlace
{
public:
    explicit SimulatorPlace(const QString& progId) : progId_(progId.toStdString())
    {
        AscomSimulator reader(progId_);
        if (const auto points = AscomMount(progId_).pointing()) place_ = {points->latitude, points->longitude};
    }
    ~SimulatorPlace()
    {
        try { AscomSimulator(progId_).toPoleHome(place_.first, place_.second); }
        catch (const std::exception& e) { qWarning("The place of the simulator was not put back: %s", e.what()); }
    }

private:
    const std::string progId_;
    std::pair<double, double> place_{};
};
