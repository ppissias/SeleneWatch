// Feature-119: what "live help" says. Kept apart so that it can be read and corrected as text.

#include "ui/live_agent.h"
#include "ui/live_agent_tools.h"

QJsonObject LiveAgent::help(const QStringList& args) const
{
    struct Entry { const char *name, *usage, *does; };
    static constexpr Entry entries[] = {
        {"status", "status",
            "Everything that is set and running now: state, camera with the limits of its controls, frame rate, lost frames, telescope, lock, "
            "mount, guiding, detection settings, mask, and all your changes so far. changesAllowed says whether you can change something now."},
        {"look", "look [--region X,Y,W,H] [--stretch ground|sunlit|none] [--mean N] [--show lock,excluded,triggers]",
            "Saves a picture of the live image as PNG and gives its path. ground makes the dark side visible, sunlit the bright side, none "
            "shows black to full scale. --mean averages N frames against noise (16 with ground, otherwise 1). A small region is enlarged. excluded marks in red what is "
            "not searched: the mask and what \"ignore brighter than\" leaves out."},
        {"measure", "measure [--area X,Y,W,H] [--limb]",
            "Brightness of an area in percent of full scale, its histogram, its noise, what is burnt out, and the range that this mode wants. "
            "The area is remembered for the trial. --limb also measures on the Moon's edge how wide a point of light is; that takes up to a minute."},
        {"preview", "preview", "Starts the live picture of the chosen camera, as the Start button does. It saves nothing."},
        {"camera", "camera [--exposure-ms E] [--gain G] [--offset O] [--format raw8|raw16] [--roi X,Y,W,H|full]",
            "Sets the camera, waits until it has confirmed, and measures the last area again. A new format or ROI starts the picture again and "
            "ends the lock; X,Y then count from the new corner. Keep --roi full unless there is a good reason: a flash can only be caught where "
            "the camera looks, and the lock and the stabilization need the Moon's edge in the picture."},
        {"camera --aim", "camera --aim X,Y,W,H",
            "Finds the exposure and gain that bring this area into the wanted range. In Flashes that is dark ground, otherwise the brightest part of the target."},
        {"lock", "lock auto | lock X,Y,W,H | lock suggest | lock release",
            "The lock follows the Moon; guiding needs it. If status shows a lock that holds, keep it. auto takes nearly the whole picture: the Moon's edge, the terminator and all craters "
            "together. It is the box that the stabilization uses by itself, and holds best most of the time, also on faint ground, so try it first. If it is refused or does not hold, choose a box yourself: "
            "a large one, with the Moon's edge in it. suggest names the three best small places as a last choice. Leave room to the frame's edge. "
            "A lock is lost when the exposure changes so much that the picture looks different: set it again then."},
        {"guide", "guide connect | calibrate | on | off | report",
            "connect uses the mount that the observer chose. calibrate moves it by small pulses and takes one to two minutes; without a lock it first takes the automatic one. on starts guiding, and it goes on when the observer starts the watch. "
            "report measures for a minute how far the picture drifts and shakes, with or without guiding."},
        {"mask", "mask add X,Y,W,H | mask add X,Y X,Y X,Y ... | mask undo | mask clear",
            "Leaves a rectangle or a shape out of the search. The mask stays at its place on the camera and does not follow the Moon, so use it "
            "for things that stand still in the picture."},
        {"detect", "detect NAME=VALUE ...",
            "Changes detection settings by the names that status gives. sigma: how far above the noise a pixel must be. minPixels, maxPixels: "
            "the size of a flash. ignoreAboveShare: ground brighter than this share of full scale (0 to 1) is not searched, and neither are the "
            "ignoreMarginPixels around it. stabilizeDetection: follow the Moon's small movements. enhancedFlashes: a second check for flashes of "
            "a point's shape, with minFlashScore. faintSearch: a separate search for fainter flashes, which saves clips. faintMeteors (fast sky events): the same for fainter meteors. oneFrame: a flash may "
            "last a single frame. filterLunarArtifacts (shadows): leave out triggers that the moving picture itself makes."},
        {"timelapse", "timelapse NAME=VALUE ...",
            "In the mode Time-lapse: preset moon or planet, intervalSeconds, burstSeconds, keepPercent, mostFramesPerBurst, alignTiles, "
            "cropToLock, watchTransits, anchor X,Y,W,H or none. For a planet with a live camera also longExposureMs (0 is off, at most 900) and "
            "longBurstSeconds: a second burst in each interval with a longer exposure and the same gain, for the faint moons. The planet burns out in it."},
        {"noise", "noise", "Measures for about 20 seconds how high the noise reaches, for several minPixels, and which sigma stays just above it."},
        {"trial", "trial [--seconds 20-300] [--test-flashes N] [--test-area X,Y,W,H]",
            "Watches with the present settings as in a real night, but into a folder for trials, and ends by itself. The answer lists every trigger "
            "with a picture, places with more than one trigger, triggers for each minute, lost frames and time without a lock. A trigger with clipNotSaved was seen, but the computer was too busy to write its clip. --test-flashes "
            "draws marked flashes of five brightnesses on dark ground, 4 seconds or more for each. After a change of the camera's settings or "
            "with a new trial the detection first learns the picture. In Time-lapse a trial takes one burst and shows its stack: all of it, and a detail at double size around the anchor."},
        {"wait", "wait", "Waits for a command that answered stillRunning, and gives its answer."},
    };
    QJsonArray commands;
    for (const Entry& entry : entries)
        if (args.isEmpty() || QString(entry.name).startsWith(args.first()))
            commands << QJsonObject{{"usage", entry.usage}, {"does", entry.does}};
    if (commands.isEmpty()) throw Refusal{"There is no command " + args.first() + "."};
    return {{"commands", commands},
        {"notes", QJsonArray{"Give --code before or after the words of every command.",
            "All places and areas are in frame pixels, counted from the top left corner.",
            "A value that is out of range is refused with its limits, and nothing is changed.",
            "Settings change only while the live picture runs without a watch. During a watch you can look and measure.",
            "The settings stay for the next night, as if the observer had set them.",
            "There is no command that starts a watch, turns the telescope, or changes the output folder."}}};
}
