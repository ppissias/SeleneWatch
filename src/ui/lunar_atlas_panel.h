#pragma once

// Dedicated dock panel for the Lunar Atlas workspace: trigger on-demand or
// settle-triggered online Moon plate solving (SkySolver), toggle live overlay
// layers, inspect selenographic coordinates and crater/feature details under
// the cursor, and jump to visible features in the current camera view.

#include "display/lunar_atlas.h"

#include <QtWidgets/QWidget>

#include <optional>
#include <vector>

class QCheckBox;
class QComboBox;
class QLabel;
class QListWidget;
class QPushButton;

// Solver backend choice for the Lunar Atlas workspace.
enum class LunarAtlasSolverMode
{
    LocalOffline,
    LocalWithSkySolverFallback,
    SkySolverOnline
};

// Dock panel for the Lunar Atlas workspace showing solve controls, live coordinates,
// feature details, overlay layer toggles, and visible lunar features.
class LunarAtlasPanel : public QWidget
{
    Q_OBJECT

public:
    explicit LunarAtlasPanel(QWidget* parent = nullptr);

    [[nodiscard]] LunarAtlasFilter filter() const;
    [[nodiscard]] LunarAtlasSolverMode solverMode() const;
    void setSolverMode(LunarAtlasSolverMode mode);
    [[nodiscard]] bool autoIdentifyOnSettle() const;
    [[nodiscard]] bool saveWithRecording() const;
    void setSaveWithRecording(bool enabled);

    void setStreamRunning(bool running);
    void setIdentifyAllowed(bool allowed);
    void setSolving(bool solving);
    void setStatus(const QString& stateText, const QString& detailText = {});
    void setSolution(const std::optional<LunarView>& view, std::optional<double> arcsecPerPixel);
    void setVisibleFeatures(const std::vector<ProjectedLunarFeature>& features, int selectedIndex);
    void setSelectedFeature(const std::optional<ProjectedLunarFeature>& feature);
    void setCursorReadout(const std::optional<SelenographicCoord>& coord,
        std::optional<double> solarElevationDeg, const QString& nearestName = {});

signals:
    void identifyRequested();
    void clearOverlayRequested();
    void autoIdentifyToggled(bool enabled);
    void filterChanged(const LunarAtlasFilter& filter);
    void featureListSelected(int featureIndex);

private:
    void emitFilterChanged();

    QPushButton* identifyButton_{nullptr};
    QPushButton* clearButton_{nullptr};
    QComboBox* solverCombo_{nullptr};
    QCheckBox* autoIdentifyCheck_{nullptr};
    QCheckBox* saveWithRecordingCheck_{nullptr};
    QLabel* statusLabel_{nullptr};
    QLabel* detailLabel_{nullptr};
    QLabel* solutionLabel_{nullptr};
    QLabel* cursorLabel_{nullptr};

    QLabel* featureTitleLabel_{nullptr};
    QLabel* featureMetaLabel_{nullptr};
    QLabel* featureNoteLabel_{nullptr};

    QCheckBox* showCratersCheck_{nullptr};
    QCheckBox* showMariaCheck_{nullptr};
    QCheckBox* showMountainsCheck_{nullptr};
    QCheckBox* showLandersCheck_{nullptr};
    QCheckBox* showGridCheck_{nullptr};
    QCheckBox* showRingsCheck_{nullptr};

    QListWidget* featureList_{nullptr};
    bool streamRunning_{false};
    bool identifyAllowed_{false};
    bool solving_{false};
};
