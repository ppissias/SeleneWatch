#pragma once

// Dedicated dock panel and floating feature inspector card for the Lunar Atlas
// workspace: trigger on-demand or settle-triggered Moon plate solving, toggle
// live overlay layers (including hiding stabilization/guide lock boxes in Lunar
// Atlas mode), inspect selenographic coordinates, NASA LRO/LOLA topography,
// elevation profiles, lighting/shadow details, and nearby features.

#include "display/lunar_atlas.h"

#include <QtCore/QPointF>
#include <QtWidgets/QFrame>
#include <QtWidgets/QWidget>

#include <optional>
#include <vector>

class QCheckBox;
class QComboBox;
class QLabel;
class QListWidget;
class QPushButton;
class QToolButton;
class ModeHeaderBadge;

// Solver backend choice for the Lunar Atlas workspace.
enum class LunarAtlasSolverMode
{
    LocalOffline,
    LocalWithSkySolverFallback,
    SkySolverOnline
};

// Complete inspection payload for a selected lunar feature, combining catalog
// attributes, live plate-solve geometry/solar angles, neighboring catalog
// features, and local NASA LRO/LOLA topography and shaded imagery.
struct LunarFeatureDetails
{
    ProjectedLunarFeature projected;
    LunarFeatureSolarInfo solar;
    std::vector<NearbyLunarFeature> nearby;
    LunarFeatureSurfaceData surface;
};

// Compact custom-painted West-to-East LOLA elevation cross-section sparkline
// shared by the Lunar Atlas dock panel and the floating preview feature card.
class LunarElevationProfileWidget : public QWidget
{
    Q_OBJECT

public:
    explicit LunarElevationProfileWidget(QWidget* parent = nullptr);

    void setProfile(const std::vector<double>& profileKm, double spanKm);
    void clear();

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    std::vector<double> profileKm_;
    double spanKm_{0.0};
};

// Floating on-preview feature inspector card shown when the observer clicks a
// lunar feature in Lunar Atlas mode. Styled from the active application palette
// so Dark, Red night vision, and System themes all remain legible.
class LunarFeaturePopup : public QFrame
{
    Q_OBJECT

public:
    explicit LunarFeaturePopup(QWidget* parent = nullptr);

    void setFeatureDetails(const LunarFeatureDetails& details);
    void positionNear(QPointF anchorWidgetPos, const QRect& bounds);

signals:
    void closed();

protected:
    void keyPressEvent(QKeyEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    QLabel* titleLabel_{nullptr};
    QToolButton* closeButton_{nullptr};
    QLabel* thumbnailLabel_{nullptr};
    QLabel* thumbnailCaptionLabel_{nullptr};
    QLabel* metaLabel_{nullptr};
    LunarElevationProfileWidget* profileWidget_{nullptr};
    QLabel* nearbyLabel_{nullptr};
    QLabel* noteLabel_{nullptr};
};

// Dock panel for the Lunar Atlas workspace showing solve controls, live coordinates,
// enriched feature details, overlay layer toggles, and visible lunar features.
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
    [[nodiscard]] bool showGuidingLock() const;

    void setStreamRunning(bool running);
    void setStillImage(bool loaded, bool opening);
    void setIdentifyAllowed(bool allowed);
    void setSolving(bool solving);
    void setStatus(const QString& stateText, const QString& detailText = {});
    void setSolution(const std::optional<LunarView>& view, std::optional<double> arcsecPerPixel);
    void setVisibleFeatures(const std::vector<ProjectedLunarFeature>& features,
        const LunarFeature* selectedFeature = nullptr);
    void setSelectedFeature(const std::optional<ProjectedLunarFeature>& feature);
    void setSelectedFeatureDetails(const std::optional<LunarFeatureDetails>& details);
    void setTopographyNote(const QString& note);
    void setCursorReadout(const std::optional<SelenographicCoord>& coord,
        std::optional<double> solarElevationDeg, const QString& nearestName = {},
        std::optional<double> elevationKm = std::nullopt);
    void refreshTheme();

signals:
    void identifyRequested();
    void captureUtcRequested();
    void clearOverlayRequested();
    void autoIdentifyToggled(bool enabled);
    void filterChanged(const LunarAtlasFilter& filter);
    void showGuidingLockToggled(bool show);
    void featureListSelected(const LunarFeature* feature);

private:
    void emitFilterChanged();

    ModeHeaderBadge* modeHeader_{nullptr};
    QPushButton* identifyButton_{nullptr};
    QPushButton* clearButton_{nullptr};
    QPushButton* captureUtcButton_{nullptr};
    QComboBox* solverCombo_{nullptr};
    QCheckBox* autoIdentifyCheck_{nullptr};
    QCheckBox* saveWithRecordingCheck_{nullptr};
    QLabel* statusLabel_{nullptr};
    QLabel* detailLabel_{nullptr};
    QLabel* solutionLabel_{nullptr};
    QLabel* cursorLabel_{nullptr};

    QLabel* featureTitleLabel_{nullptr};
    QLabel* featureThumbLabel_{nullptr};
    QLabel* featureThumbCaption_{nullptr};
    LunarElevationProfileWidget* featureProfileWidget_{nullptr};
    QLabel* featureMetaLabel_{nullptr};
    QLabel* featureNearbyLabel_{nullptr};
    QLabel* featureNoteLabel_{nullptr};
    QLabel* topographyNoteLabel_{nullptr};

    QCheckBox* showCratersCheck_{nullptr};
    QCheckBox* showMariaCheck_{nullptr};
    QCheckBox* showMountainsCheck_{nullptr};
    QCheckBox* showLandersCheck_{nullptr};
    QCheckBox* showGridCheck_{nullptr};
    QCheckBox* showRingsCheck_{nullptr};
    QCheckBox* showGuidingLockCheck_{nullptr};

    QListWidget* featureList_{nullptr};
    bool streamRunning_{false};
    bool stillImage_{false};
    bool identifyAllowed_{false};
    bool solving_{false};
};
