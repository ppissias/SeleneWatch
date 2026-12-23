#pragma once

#include <QtCore/QString>

// Feature-97: one station of a scenario, in a process of its own: the real
// window with a simulated camera, its own settings and its own output folder.
// It is told what to do by JSON lines on standard input, one command to a
// line, and answers with JSON lines on standard output:
//
//   {"cmd":"join","url":…,"invite":…}   joins the group in the station's role
//   {"cmd":"monitor"}                   starts the camera and Monitoring
//   {"cmd":"lock"}                      Determine Lunar Coordinates
//   {"cmd":"flashes","flashes":[…]}     what will appear in the sky
//   {"cmd":"blip"}                      Inject blip, a test flash
//   {"cmd":"pause"}, {"cmd":"resume"}   Stop monitoring, and Start again
//   {"cmd":"host"}                      hosts a group, and approves who asks
//   {"cmd":"invite","name":…}           as host, makes an invite code
//   {"cmd":"remove","name":…}           as host, removes that station
//   {"cmd":"stop_server"}               as host, Stop Server
//   {"cmd":"finish"}                    stops Monitoring and ends the process
//
// The end of standard input ends the process too, so that no station is left
// behind when the runner is stopped. folder holds station.json, the telescope.
int runScenarioStation(int argc, char* argv[], const QString& folder);
