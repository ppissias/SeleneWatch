#pragma once

#include <QtCore/QStringList>

// Feature-54 on a recording. Replays it through the Fast or Slow sky detector with
// Compensate for star drift off and on, the tracker driven as the session
// drives it, and counts the candidates of each after the start-up.
//
// With STARS_DRIFT (pixels per second) a synthetic field of stars is added to
// every frame first: test data on a recording made with the lens capped, so
// the camera's own noise, hot pixels and colour mosaic are real. The stars
// drift, wobble in common and singly, and turn slowly as on an alt-azimuth
// tripod, and three marked trails cross the field. The report then also gives
// the trails found and the registration error against the known motion.
// Explicit paths only; the output is a new JSON file.
//   SeleneWatchProbe star-drift INPUT OUTPUT.json [STARS_DRIFT [FRAME_LIMIT]] [--slow]
int runStarDriftProbe(const QStringList& arguments);
