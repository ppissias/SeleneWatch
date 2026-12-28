#pragma once

#include <QtCore/QStringList>

// Feature-130: how long SeleneWatch works on each frame of a camera, and how many frames
// are lost, with one of the simulated cameras. The frames are drawn before the measurement
// and then come as a real camera's do. With --live the simulated camera draws them
// meanwhile, on the same computer. Prints one line for each stage.
int runLoadProbe(const QStringList& arguments);
