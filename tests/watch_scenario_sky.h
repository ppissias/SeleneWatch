#pragma once

#include "display/lunar_atlas.h"
#include "tests/fake_zwo_api.h"

#include <QtCore/QByteArray>
#include <QtCore/QFile>
#include <QtCore/QJsonObject>
#include <QtCore/QList>
#include <QtCore/QPointF>
#include <QtCore/QRect>
#include <QtCore/QStringList>

#include <memory>
#include <mutex>
#include <optional>
#include <vector>

// Feature-97: the sky that all simulated stations share, and the camera behind
// each telescope. The runner and the stations use the same description, so the
// true time, place and brightness of every flash are known without asking the
// program that is being tested.

// One telescope and how its observer has set it up. Sizes are in pixels of the
// 8-bit picture; brightness is in its units (0 to 255).
struct ScenarioTelescope
{
    QString name;
    QString site;
    double apertureMm{200};
    int width{640};
    int height{480};
    double moonRadiusPx{400};
    double rotationDeg{0};
    // Where the Moon's centre is in the picture when nothing has drifted.
    double centreX{320};
    double centreY{240};
    double noise{2.0};
    bool locksCoordinates{true};
    // The detection threshold K. With the default of 6 a flash is sometimes
    // detected from 8 times the noise, where a told station only just finds it
    // every time; a higher K keeps the two apart.
    double threshold{6};
    // The fewest pixels over K, and whether the experimental flash fit is on.
    int minPixels{8};
    bool enhancedFlashes{false};
    // The faint search is on from the start. A scenario switches it off where a
    // flash must be found only when a partner tells of it.
    bool faintSearch{true};
    // How long a clip goes on after a flash. A long one delays the solve of a
    // station without locked coordinates.
    double postSeconds{3};
    QString role{"recover"}; // Or "compare".
    bool testingTools{false}; // Needed for Inject blip.
    unsigned seed{1};
    double fps{25.0};
    double flashFwhmPx{3.0};
    // Set when the station plays a prepared recording of the real Moon instead
    // of the drawn one: the file, its scale and the libration of its day.
    QString recording{};
    double arcsecPerPixel{0};
    double lon0Deg{0};
    double lat0Deg{0};
    // How well the true places in the recording are known, measured at a crater.
    double knownWithinKm{0};
    // The lock box the observer draws for the stabilization, in frame pixels.
    // Without one the program chooses its own patches.
    QRect lockBox{};
    // The part of the picture that the observer masks, as DetectionMask::text().
    QString mask{};

    [[nodiscard]] QJsonObject toJson() const;
    [[nodiscard]] static ScenarioTelescope fromJson(const QJsonObject& json);
    // The true geometry of the picture at that time, from the ephemeris.
    [[nodiscard]] LunarView trueView(qint64 utcMs) const;
    // The focal length that gives this scale with the simulated camera's pixels.
    [[nodiscard]] double focalLengthMm(qint64 utcMs) const;
};

// A flash on the Moon. strength is the height of its brightest pixel, in
// multiples of the noise, in a telescope of 200 mm with spots 3 pixels wide.
// The light grows with the square of the aperture, and a wider spot spreads it.
struct ScenarioFlash
{
    QString id;
    qint64 utcMs{0};
    double lonDeg{0};
    double latDeg{0};
    double strength{0};
    int frames{3};
    // Stations that do not have it in the sky: a cloud there, or a glint that
    // was only elsewhere.
    QStringList hiddenAt{};
    // Above 1: not on the Moon but beside it, at this many of its radii from the
    // centre and at besideDeg, clockwise from the right.
    double besideRadii{0};
    double besideDeg{0};
    // As wide as a restless night makes a point of light; 0: as the telescope
    // draws it. The faint search leaves out narrower spots.
    double fwhmPx{0};
    // Not drawn: something that is really in the recording of one station, such
    // as a satellite. Its place and length are only roughly known.
    bool real{false};

    [[nodiscard]] QJsonObject toJson() const;
    [[nodiscard]] static ScenarioFlash fromJson(const QJsonObject& json);
    [[nodiscard]] double widthIn(const ScenarioTelescope& telescope) const { return fwhmPx > 0 ? fwhmPx : telescope.flashFwhmPx; }
    [[nodiscard]] double strengthIn(const ScenarioTelescope& telescope) const;
    // The pixel, when the picture has drifted by dx and dy. It can be outside
    // the picture. Empty on the far side of the Moon.
    [[nodiscard]] std::optional<QPointF> pixelIn(const ScenarioTelescope& telescope, double dx = 0, double dy = 0) const;
};

// What a telescope can do with a flash. Between the ranges the outcome would
// depend on chance, so a scenario must not contain such a flash. The ranges
// were measured with "SeleneWatchScenario camera", with the faint search off.
// One run of it cannot show
// what happens once in a hundred checks: at 1.8 times the noise a told station
// finds 9 flashes of 1,000, at 1 it finds 4 of 10,000.
enum class FlashVisibility
{
    OutsideField,
    NotVisible,   // Not even when a partner says where to look.
    FoundWhenTold,
    Detected,
    Uncertain,
};
[[nodiscard]] FlashVisibility visibility(const ScenarioFlash& flash, const ScenarioTelescope& telescope);
// Whether the faint search finds a flash that is too faint for the detection.
// Empty when that depends on the noise: the search takes a spot much narrower
// than its 5.5 px for a sensor hit, so of the flashes drawn 3 px wide it finds
// only some.
[[nodiscard]] std::optional<bool> faintSearchFinds(const ScenarioFlash& flash, const ScenarioTelescope& telescope);

// The camera of one station: the drawn Moon with this telescope's scale,
// rotation, slow drift and noise, at 25 frames a second, with the flashes that
// fall in its field. It remembers a checksum of every frame that it delivered.
class ScenarioCamera
{
public:
    static constexpr double kFps = 25.0;
    static constexpr double kFlashFwhmPx = 3.0;

    // frameList gets one line for each frame delivered: time, how late it was in
    // ms, checksum and the flash in it. The times are when the picture was
    // finished. A station that was started again adds to its list.
    ScenarioCamera(const ScenarioTelescope& telescope, const QString& frameList);

    // For MainWindow. The camera must live longer than the window.
    [[nodiscard]] std::shared_ptr<FakeZwoApi> api() const { return api_; }
    // Any thread, also while frames are delivered.
    void setFlashes(const QList<ScenarioFlash>& flashes);
    // Every line of the frame list is on the disk.
    [[nodiscard]] bool frameListIsComplete() const;

private:
    void draw(std::span<uint8_t> pixels);

    const ScenarioTelescope telescope_;
    std::shared_ptr<FakeZwoApi> api_;
    std::vector<float> moon_; // Larger than the picture by kMargin on each side.
    int moonWidth_{0};
    std::vector<float> noise_;
    std::mt19937 random_;

    mutable std::mutex mutex_;
    QList<ScenarioFlash> flashes_;
    QFile frameList_;
    std::chrono::steady_clock::time_point due_{};
    std::chrono::steady_clock::time_point first_{};
    std::chrono::system_clock::time_point firstUtc_{};
};

[[nodiscard]] double lunarDistanceKm(double lonA, double latA, double lonB, double latB);
