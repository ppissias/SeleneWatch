#include "ui/preview_widget.h"

#include <QtGui/QWheelEvent>
#include <QtTest/QSignalSpy>
#include <QtTest/QTest>
#include <QtWidgets/QApplication>

#include <cmath>

// Checks selection coordinates through scaling and letterboxing, and verifies source image bytes.
class PreviewWidgetTest : public QObject
{
    Q_OBJECT

private slots:
    void mapsTheWholeImageIncludingItsLastPixel();
    void marginsAndRightClicksDoNotSelect();
    void resizingKeepsTheSelectedFramePixel();
    void selectionNeverChangesTheImage();
    void zoomPanAndCoordinateAccuracy();
    void leftDragPansByDefaultAndDrawsOnlyInRegionMode();
    void stabilizedDisplayShiftMovesRenderedPixelsAndMapsClicks();
    void atlasInspectModeClicksNeverPlaceCrosshairAndCanHideGuidingLock();
    void atlasHitTestingUsesStableIdentityAndDrawnGeometry();
    void theLimbBoxAndItsStretchesAreDrawnWhereTheyAre();
    void zoomCountsScreenPixels();
};

// Feature-84: zoom counts screen (device) pixels per image pixel, so 100% gives
// each image pixel one screen pixel at any display scaling. CTest also runs this
// with QT_SCALE_FACTOR at 1.25 and 1.5 (preview_scaled_125, preview_scaled_150).
void PreviewWidgetTest::zoomCountsScreenPixels()
{
    PreviewWidget preview;
    preview.resize(802, 602);
    const double ratio = preview.devicePixelRatioF();
    const QByteArray scale = qgetenv("QT_SCALE_FACTOR");
    if (!scale.isEmpty()) QVERIFY2(std::abs(ratio - scale.toDouble()) < 1e-6, qPrintable(QString::number(ratio)));

    // Each column and row has its own value, so a repeated or skipped one shows.
    constexpr int w = 300, h = 240;
    QImage image(w, h, QImage::Format_RGB888);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) image.setPixelColor(x, y, QColor(x % 256, y % 256, x / 256 * 100 + y / 256 * 10));
    preview.setImage(image);

    preview.setZoom(1.0);
    QVERIFY(std::abs(preview.zoom() - 1.0) < 1e-9);
    QCOMPARE(preview.imageRect().size(), QSize(static_cast<int>(std::lround(w / ratio)), static_cast<int>(std::lround(h / ratio))));
    QCOMPARE(preview.frameRegionScreenSize(QRect(10, 10, 100, 50)), QSize(100, 50));
    QCOMPARE(preview.frameRegionScreenSize(QRect(0, 0, w, h)), QSize(w, h));

    // Rendered at the screen's ratio, the middle row and column show every image
    // column and row once, in order.
    QImage screen((QSizeF(preview.size()) * ratio).toSize(), QImage::Format_RGB32);
    screen.setDevicePixelRatio(ratio);
    screen.fill(Qt::black);
    preview.render(&screen);
    const QRectF shown(QPointF(preview.imageRect().topLeft()) * ratio, QSizeF(w, h));
    const int midY = static_cast<int>(shown.center().y());
    const int midX = static_cast<int>(shown.center().x());
    const auto column = [&](int sx) { const QColor c = screen.pixelColor(sx, midY); return c.red() + 256 * (c.blue() / 100); };
    const auto row = [&](int sy) { const QColor c = screen.pixelColor(midX, sy); return c.green() + 256 * ((c.blue() % 100) / 10); };
    const int x0 = static_cast<int>(std::ceil(shown.left())) + 1;
    const int x1 = static_cast<int>(std::floor(shown.right())) - 2;
    for (int sx = x0; sx < x1; ++sx)
        QVERIFY2(column(sx + 1) == column(sx) + 1, qPrintable(QString("screen x %1: %2 then %3").arg(sx).arg(column(sx)).arg(column(sx + 1))));
    const int y0 = static_cast<int>(std::ceil(shown.top())) + 1;
    const int y1 = static_cast<int>(std::floor(shown.bottom())) - 2;
    for (int sy = y0; sy < y1; ++sy)
        QVERIFY2(row(sy + 1) == row(sy) + 1, qPrintable(QString("screen y %1: %2 then %3").arg(sy).arg(row(sy)).arg(row(sy + 1))));

    // 200% doubles the screen size; the readout is the same number.
    preview.setZoom(2.0);
    QVERIFY(std::abs(preview.zoom() - 2.0) < 1e-9);
    QCOMPARE(preview.frameRegionScreenSize(QRect(10, 10, 100, 50)), QSize(200, 100));

    // One wheel notch up from 100% is 125% in screen pixels.
    preview.setZoom(1.0);
    const QPointF cursor = QRectF(preview.imageRect()).center();
    QWheelEvent wheel(cursor, cursor, QPoint(), QPoint(0, 120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(&preview, &wheel);
    QVERIFY(std::abs(preview.zoom() - 1.25) < 1e-9);
    QCOMPARE(preview.frameRegionScreenSize(QRect(0, 0, 80, 40)), QSize(100, 50));

    // Fit reports its zoom in screen pixels too.
    preview.setFitToWindow();
    QVERIFY(std::abs(preview.zoom() - preview.imageRect().width() * ratio / w) < 1e-9);
}

// Feature-79: the limb box and the circles round the stretches of limb
// measured are drawn at their frame pixels, and cleared again.
void PreviewWidgetTest::theLimbBoxAndItsStretchesAreDrawnWhereTheyAre()
{
    QImage image(640, 480, QImage::Format_RGB888);
    image.fill(Qt::black);
    PreviewWidget preview;
    preview.resize(642, 482); // 1:1 inside a 1 px border.
    preview.setImage(image);
    const auto green = [](const QImage& screen, QRect area) {
        int count = 0;
        for (int y = area.top(); y <= area.bottom(); ++y)
            for (int x = area.left(); x <= area.right(); ++x)
            {
                const QColor c = screen.pixelColor(x, y);
                if (c.green() > 100 && c.green() > c.red() + 40) ++count;
            }
        return count;
    };
    const auto rendered = [&] {
        QImage screen(preview.size(), QImage::Format_RGB32);
        preview.render(&screen);
        return screen;
    };
    QCOMPARE(green(rendered(), preview.rect()), 0);
    preview.setLimbMarks(QRect(200, 150, 100, 60), {QPointF(100, 100)});
    QCOMPARE(preview.limbBox(), std::optional<QRect>(QRect(200, 150, 100, 60)));
    const QImage screen = rendered();
    // The circle of radius 4 round pixel (100, 100), at screen (101.5, 101.5):
    // drawn on its ring, not at its centre.
    QVERIFY(green(screen, QRect(96, 96, 12, 12)) >= 8);
    QCOMPARE(green(screen, QRect(101, 101, 1, 1)), 0);
    // The box's dashed top edge, along frame row 150.
    QVERIFY(green(screen, QRect(205, 150, 90, 3)) >= 20);
    preview.setLimbMarks({}, {});
    QVERIFY(preview.limbPlaces().empty());
    QCOMPARE(green(rendered(), QRect(96, 96, 12, 12)), 0);
}

void PreviewWidgetTest::mapsTheWholeImageIncludingItsLastPixel()
{
    PreviewWidget preview;
    preview.resize(802, 602);
    QVERIFY(!preview.framePosition({400, 300}));
    preview.setImage(QImage(640, 480, QImage::Format_Grayscale8));
    QCOMPARE(preview.imageRect(), QRect(1, 1, 800, 600));
    QCOMPARE(*preview.framePosition({1, 1}), QPoint(0, 0));
    QCOMPARE(*preview.framePosition({401, 301}), QPoint(320, 240));
    QCOMPARE(*preview.framePosition({800.9, 600.9}), QPoint(639, 479));
    QVERIFY(!preview.framePosition({801, 300}));
    QVERIFY(!preview.framePosition({400, 601}));
    QVERIFY(!preview.framePosition({0.9, 300}));
    QVERIFY(!preview.framePosition({400, 0.9}));
}

void PreviewWidgetTest::marginsAndRightClicksDoNotSelect()
{
    PreviewWidget preview;
    preview.resize(1002, 602);
    preview.setImage(QImage(640, 480, QImage::Format_Grayscale8));
    QCOMPARE(preview.imageRect(), QRect(101, 1, 800, 600));
    QSignalSpy selected(&preview, &PreviewWidget::positionSelected);
    QTest::mouseClick(&preview, Qt::LeftButton, Qt::NoModifier, {50, 300});
    QVERIFY(!preview.selectedPosition());
    QTest::mouseClick(&preview, Qt::RightButton, Qt::NoModifier, {501, 301});
    QVERIFY(!preview.selectedPosition());
    QCOMPARE(selected.count(), 0);
    QTest::mouseClick(&preview, Qt::LeftButton, Qt::NoModifier, {501, 301});
    QVERIFY(preview.selectedPosition());
    QCOMPARE(*preview.selectedPosition(), QPoint(320, 240));
    QCOMPARE(selected.count(), 1);
    QCOMPARE(selected.takeFirst().at(0).toPoint(), QPoint(320, 240));

    preview.resize(802, 802);
    QCOMPARE(preview.imageRect(), QRect(1, 101, 800, 600));
    QVERIFY(!preview.framePosition({400, 50}));
    QVERIFY(!preview.framePosition({400, 750}));
}

void PreviewWidgetTest::resizingKeepsTheSelectedFramePixel()
{
    PreviewWidget preview;
    preview.resize(802, 602);
    preview.setImage(QImage(640, 480, QImage::Format_Grayscale8));
    QTest::mouseClick(&preview, Qt::LeftButton, Qt::NoModifier, {251, 188});
    QCOMPARE(*preview.selectedPosition(), QPoint(200, 149));
    preview.resize(642, 482);
    QCOMPARE(preview.imageRect(), QRect(1, 1, 640, 480));
    QCOMPARE(*preview.selectedPosition(), QPoint(200, 149));
    QCOMPARE(*preview.framePosition({201, 150}), QPoint(200, 149));
    preview.setImage(QImage(640, 480, QImage::Format_Grayscale8));
    QVERIFY(preview.selectedPosition());
    preview.setImage(QImage(320, 240, QImage::Format_Grayscale8));
    QVERIFY(!preview.selectedPosition());
    preview.clear();
    QVERIFY(!preview.framePosition({200, 150}));
}

void PreviewWidgetTest::selectionNeverChangesTheImage()
{
    QImage image(640, 480, QImage::Format_RGB888);
    image.fill(QColor(10, 20, 30));
    const QImage original = image.copy();
    PreviewWidget preview;
    preview.resize(642, 482);
    preview.setImage(image); // Shares the pixels until a write; painting must not write them.
    QTest::mouseClick(&preview, Qt::LeftButton, Qt::NoModifier, {321, 241});
    QImage screen(preview.size(), QImage::Format_RGB32);
    preview.render(&screen);
    QVERIFY(screen.pixelColor(326, 241) != original.pixelColor(325, 240));
    QCOMPARE(screen.pixelColor(321, 241), original.pixelColor(320, 240));
    QCOMPARE(image, original);
}

void PreviewWidgetTest::zoomPanAndCoordinateAccuracy()
{
    PreviewWidget preview;
    preview.resize(802, 602);
    preview.setImage(QImage(640, 480, QImage::Format_Grayscale8));

    QVERIFY(preview.isFitToWindow());
    QCOMPARE(preview.imageRect(), QRect(1, 1, 800, 600));

    QSignalSpy zoomSpy(&preview, &PreviewWidget::zoomChanged);
    QSignalSpy selSpy(&preview, &PreviewWidget::positionSelected);

    // 100% actual pixels: 640x480 centered inside 800x600 viewport.
    preview.setZoom(1.0);
    QVERIFY(!preview.isFitToWindow());
    QVERIFY(std::abs(preview.zoom() - 1.0) < 1e-6);
    QCOMPARE(preview.imageRect(), QRect(81, 61, 640, 480));
    QCOMPARE(*preview.framePosition({81, 61}), QPoint(0, 0));
    QCOMPARE(*preview.framePosition({401, 301}), QPoint(320, 240));
    QCOMPARE(zoomSpy.count(), 1);

    // 200%: 1280x960 centered inside 800x600 viewport -> left = 1 + (800-1280)/2 = -239.
    preview.setZoom(2.0);
    QCOMPARE(preview.imageRect().size(), QSize(1280, 960));
    QCOMPARE(*preview.framePosition({401, 301}), QPoint(320, 240));

    // Right-drag panning shifts the visible portion without selecting a pixel.
    QMouseEvent press(QEvent::MouseButtonPress, QPointF(400, 300), QPointF(400, 300),
        Qt::RightButton, Qt::RightButton, Qt::NoModifier);
    QMouseEvent move(QEvent::MouseMove, QPointF(500, 340), QPointF(500, 340),
        Qt::NoButton, Qt::RightButton, Qt::NoModifier);
    QMouseEvent release(QEvent::MouseButtonRelease, QPointF(500, 340), QPointF(500, 340),
        Qt::RightButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&preview, &press);
    QApplication::sendEvent(&preview, &move);
    QApplication::sendEvent(&preview, &release);
    QCOMPARE(selSpy.count(), 0);
    QCOMPARE(preview.panOffset(), QPointF(100, 40));
    // Shifted right by 100 widget px (50 frame px at 200%) and down by 40 widget px (20 frame px).
    QCOMPARE(*preview.framePosition({401, 301}), QPoint(270, 220));

    // Wheel zoom around an off-center cursor keeps that frame pixel pinned under the cursor.
    const QPointF cursor(250, 200);
    const auto beforeWheel = preview.framePosition(cursor);
    QVERIFY(beforeWheel.has_value());
    QWheelEvent wheel(cursor, cursor, QPoint(), QPoint(0, 120),
        Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(&preview, &wheel);
    QVERIFY(preview.zoom() > 2.4);
    const auto afterWheel = preview.framePosition(cursor);
    QVERIFY(afterWheel.has_value());
    QVERIFY(std::abs(afterWheel->x() - beforeWheel->x()) <= 1);
    QVERIFY(std::abs(afterWheel->y() - beforeWheel->y()) <= 1);

    // Back to Fit restores original rect and clears pan.
    preview.setFitToWindow();
    QVERIFY(preview.isFitToWindow());
    QCOMPARE(preview.panOffset(), QPointF(0, 0));
    QCOMPARE(preview.imageRect(), QRect(1, 1, 800, 600));
}

void PreviewWidgetTest::leftDragPansByDefaultAndDrawsOnlyInRegionMode()
{
    PreviewWidget preview;
    preview.resize(802, 602);
    preview.setImage(QImage(640, 480, QImage::Format_Grayscale8));
    QCOMPARE(preview.dragMode(), PreviewWidget::DragMode::Pan);

    QSignalSpy regionSpy(&preview, &PreviewWidget::regionSelected);
    QSignalSpy pixelSpy(&preview, &PreviewWidget::positionSelected);
    QSignalSpy viewSpy(&preview, &PreviewWidget::viewChanged);

    // At 200%, a left-drag pans instead of drawing a rectangle or selecting a pixel.
    preview.setZoom(2.0);
    viewSpy.clear();
    {
        QMouseEvent press(QEvent::MouseButtonPress, QPointF(400, 300), QPointF(400, 300),
            Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QMouseEvent move(QEvent::MouseMove, QPointF(480, 330), QPointF(480, 330),
            Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QMouseEvent release(QEvent::MouseButtonRelease, QPointF(480, 330), QPointF(480, 330),
            Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(&preview, &press);
        QApplication::sendEvent(&preview, &move);
        QApplication::sendEvent(&preview, &release);
    }
    QCOMPARE(regionSpy.count(), 0);
    QCOMPARE(pixelSpy.count(), 0);
    QVERIFY(viewSpy.count() >= 1);
    QCOMPARE(preview.panOffset(), QPointF(80, 30));

    // A short left-click while zoomed in Pan mode still selects the exact frame pixel.
    QTest::mouseClick(&preview, Qt::LeftButton, Qt::NoModifier, {401, 301});
    QCOMPARE(pixelSpy.count(), 1);
    QCOMPARE(pixelSpy.takeFirst().at(0).toPoint(), QPoint(280, 225));

    // In Region mode, a left-drag selects a frame box without panning, while right-drag still pans.
    preview.setDragMode(PreviewWidget::DragMode::Region);
    const QPointF panBefore = preview.panOffset();
    {
        QMouseEvent press(QEvent::MouseButtonPress, QPointF(360, 260), QPointF(360, 260),
            Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QMouseEvent move(QEvent::MouseMove, QPointF(440, 340), QPointF(440, 340),
            Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QMouseEvent release(QEvent::MouseButtonRelease, QPointF(440, 340), QPointF(440, 340),
            Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(&preview, &press);
        QApplication::sendEvent(&preview, &move);
        QApplication::sendEvent(&preview, &release);
    }
    QCOMPARE(regionSpy.count(), 1);
    QCOMPARE(preview.panOffset(), panBefore);

    // Inspect-only mode (Re-sharpen): clicking never selects a pixel and left-drag pans immediately.
    preview.setDragMode(PreviewWidget::DragMode::Pan);
    preview.setPixelSelectionEnabled(false);
    QVERIFY(!preview.selectedPosition());
    QTest::mouseClick(&preview, Qt::LeftButton, Qt::NoModifier, {401, 301});
    QCOMPARE(pixelSpy.count(), 0);
    QVERIFY(!preview.selectedPosition());
    {
        QMouseEvent press(QEvent::MouseButtonPress, QPointF(400, 300), QPointF(400, 300),
            Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QMouseEvent move(QEvent::MouseMove, QPointF(397, 298), QPointF(397, 298),
            Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QMouseEvent release(QEvent::MouseButtonRelease, QPointF(397, 298), QPointF(397, 298),
            Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(&preview, &press);
        QApplication::sendEvent(&preview, &move);
        QApplication::sendEvent(&preview, &release);
    }
    QCOMPARE(preview.panOffset(), panBefore + QPointF(-3, -2));
}

void PreviewWidgetTest::stabilizedDisplayShiftMovesRenderedPixelsAndMapsClicks()
{
    // A white 10x10 square sits at raw frame (310, 235) when the target shifted by (+10, -5).
    QImage image(640, 480, QImage::Format_RGB888);
    image.fill(Qt::black);
    for (int y = 235; y < 245; ++y)
        for (int x = 310; x < 320; ++x)
            image.setPixelColor(x, y, Qt::white);
    const QImage original = image.copy();

    PreviewWidget preview;
    preview.resize(642, 482); // 1:1 inside 1 px border: imageRect = (1, 1, 640, 480)
    preview.setImage(image);
    preview.setDisplayShift(QPointF(10.0, -5.0));
    QCOMPARE(preview.displayShift(), QPointF(10.0, -5.0));

    // Rendered white square moves by (-10, +5) to screen (301..310, 241..250); raw image stays untouched.
    QImage screen(preview.size(), QImage::Format_RGB32);
    preview.render(&screen);
    QCOMPARE(screen.pixelColor(305, 245), QColor(Qt::white));
    QCOMPARE(screen.pixelColor(315, 237), QColor(Qt::black));
    QCOMPARE(image, original);

    // Clicking on the stabilized square at screen (305, 245) maps back to raw frame (314, 239).
    const auto rawPos = preview.framePosition(QPointF(305.0, 245.0));
    QVERIFY(rawPos.has_value());
    QCOMPARE(*rawPos, QPoint(314, 239));
}

void PreviewWidgetTest::atlasInspectModeClicksNeverPlaceCrosshairAndCanHideGuidingLock()
{
    QImage image(640, 480, QImage::Format_RGB888);
    image.fill(Qt::black);

    PreviewWidget preview;
    preview.resize(642, 482); // 1:1 inside 1 px border: imageRect = (1, 1, 640, 480)
    preview.setImage(image);

    // Pre-select a pixel as if coming from Flashes mode; entering Lunar Atlas inspect mode clears it.
    QTest::mouseClick(&preview, Qt::LeftButton, Qt::NoModifier, {120, 120});
    QVERIFY(preview.selectedPosition().has_value());

    preview.setAtlasInspectMode(true);
    QVERIFY(preview.atlasInspectMode());
    QVERIFY(!preview.selectedPosition().has_value());

    static const LunarFeature kTestCrater{
        "Copernicus", LunarFeatureKind::Crater, -20.08, 9.62, 96.0, 3.8, "Test crater"
    };
    LunarAtlasOverlay overlay;
    overlay.view.valid = true;
    overlay.view.cx = 320.0;
    overlay.view.cy = 240.0;
    overlay.view.radiusPx = 220.0;
    overlay.filter.showGrid = false;
    overlay.filter.showLimb = false;
    ProjectedLunarFeature pf;
    pf.feature = &kTestCrater;
    pf.position = QPointF(260.0, 220.0);
    pf.radiusPx = 14.0;
    pf.minorRatio = 0.9;
    pf.labelVisible = true;
    overlay.features.push_back(pf);
    preview.setLunarAtlasOverlay(overlay);

    // Render once so painted label pill rects are populated.
    QImage rendered(preview.size(), QImage::Format_RGB32);
    preview.render(&rendered);

    QSignalSpy pixelSpy(&preview, &PreviewWidget::positionSelected);
    QSignalSpy inspectSpy(&preview, &PreviewWidget::atlasInspectClicked);

    // Click on the label pill to the right of the crater center (outside center hit radius).
    QTest::mouseClick(&preview, Qt::LeftButton, Qt::NoModifier, {305, 221});
    QCOMPARE(pixelSpy.count(), 0);
    QVERIFY(!preview.selectedPosition().has_value());
    QCOMPARE(inspectSpy.count(), 1);
    QCOMPARE(inspectSpy.takeFirst().at(2).toInt(), 0);

    // Click empty space away from the crater: still no crosshair, feature index is -1.
    QTest::mouseClick(&preview, Qt::LeftButton, Qt::NoModifier, {80, 80});
    QCOMPARE(pixelSpy.count(), 0);
    QVERIFY(!preview.selectedPosition().has_value());
    QCOMPARE(inspectSpy.count(), 1);
    QCOMPARE(inspectSpy.takeFirst().at(2).toInt(), -1);

    // The guiding lock preference controls both the selected lock and its tracked position.
    const auto hasNonBlackIn = [](const QImage& img, const QRect& r) {
        for (int y = r.top(); y <= r.bottom(); ++y)
            for (int x = r.left(); x <= r.right(); ++x)
                if (img.pixelColor(x, y) != QColor(Qt::black))
                    return true;
        return false;
    };

    preview.setLunarAtlasOverlay(std::nullopt);
    preview.setLockBoxes(QRect(100, 100, 60, 60), QRectF(104, 104, 60, 60), true);
    preview.setAutoStabilizeBox(QRectF(200, 200, 60, 60), "Auto stabilize");

    QImage withLocks(preview.size(), QImage::Format_RGB32);
    preview.render(&withLocks);
    QVERIFY(hasNonBlackIn(withLocks, QRect(98, 98, 70, 70)));

    preview.setShowGuidingLock(false);
    QImage withoutLocks(preview.size(), QImage::Format_RGB32);
    preview.render(&withoutLocks);
    QVERIFY(!hasNonBlackIn(withoutLocks, QRect(98, 98, 70, 70)));
    QVERIFY(!hasNonBlackIn(withoutLocks, QRect(198, 198, 70, 70)));

    // The in-progress outline still appears with the guiding lock hidden.
    preview.setDragMode(PreviewWidget::DragMode::Region);
    const QPoint from(420, 300);
    const QPoint to(485, 365);
    QTest::mousePress(&preview, Qt::LeftButton, Qt::NoModifier, from);
    QTest::mouseMove(&preview, to);
    preview.render(&withoutLocks);
    QVERIFY(hasNonBlackIn(withoutLocks, QRect(418, 298, 70, 70)));
    QTest::mouseRelease(&preview, Qt::LeftButton, Qt::NoModifier, to);

    // Automatic stabilization has separate visibility controlled by the window.
    preview.setLockBoxes({}, {}, false);
    QImage withAutoOnly(preview.size(), QImage::Format_RGB32);
    preview.render(&withAutoOnly);
    QVERIFY(hasNonBlackIn(withAutoOnly, QRect(198, 198, 70, 70)));

    // Stabilized border exclusion strips render amber shading on shifted edges and clear cleanly.
    preview.setAutoStabilizeBox(std::nullopt);
    preview.setStabilizedBorderShift(QPointF(16.0, 12.0));
    QImage withBorders(preview.size(), QImage::Format_RGB32);
    preview.render(&withBorders);
    QVERIFY(hasNonBlackIn(withBorders, QRect(2, 2, 12, 12)));
    preview.setStabilizedBorderShift(QPointF(0.0, 0.0));
    QImage withoutBorders(preview.size(), QImage::Format_RGB32);
    preview.render(&withoutBorders);
    QVERIFY(!hasNonBlackIn(withoutBorders, QRect(2, 2, 12, 12)));

    // Feature-139: while the detection is stabilized the legend stays as it is,
    // with the shift on either side of the half pixel from which an edge is
    // shaded, and with the automatic box lost for a moment.
    const auto legendWith = [&](QPointF shift, std::optional<QRectF> box) {
        preview.setStabilizedBorderShift(shift);
        preview.setAutoStabilizeBox(box, "Auto stabilize");
        QImage drawn(preview.size(), QImage::Format_RGB32);
        preview.render(&drawn);
        return drawn.copy(5, 380, 230, 97); // the lower left corner, without the shaded edge
    };
    const QRectF box(200, 200, 60, 60);
    const QImage none = legendWith({0.0, 0.0}, std::nullopt);
    QVERIFY(legendWith({0.4, 0.0}, box) != legendWith({0.6, 0.0}, box)); // one entry more
    preview.setStabilizationLegend(true);
    const QImage steady = legendWith({0.4, 0.0}, box);
    QVERIFY(steady != none);
    QCOMPARE(legendWith({0.6, 0.0}, box), steady);
    QCOMPARE(legendWith({0.0, 0.0}, std::nullopt), steady);
    preview.setStabilizationLegend(false);
    QCOMPARE(legendWith({0.0, 0.0}, std::nullopt), none);

    // Custom guiding lock label updates cleanly.
    preview.setGuidingLockLabel("Guiding + Stabilize lock");
    QCOMPARE(preview.guidingLockLabel(), QString("Guiding + Stabilize lock"));
}

void PreviewWidgetTest::atlasHitTestingUsesStableIdentityAndDrawnGeometry()
{
    QImage image(640, 480, QImage::Format_RGB888);
    image.fill(Qt::black);

    PreviewWidget preview;
    preview.resize(642, 482); // 1:1 inside 1 px border: imageRect = (1, 1, 640, 480)
    preview.setImage(image);
    preview.setAtlasInspectMode(true);

    static const LunarFeature kCopernicus{
        "Copernicus", LunarFeatureKind::Crater, -20.08, 9.62, 96.0, 3.8, "Copernicus"
    };
    static const LunarFeature kTycho{
        "Tycho", LunarFeatureKind::Crater, -11.22, -43.30, 85.0, 4.8, "Tycho"
    };
    static const LunarFeature kHiddenCrater{
        "HiddenCrater", LunarFeatureKind::Crater, 5.0, 5.0, 18.0, 1.0, "Hidden"
    };

    // 1. Reorder and remove features between paint and click: stable catalog identity wins.
    LunarAtlasOverlay overlay;
    overlay.view.valid = true;
    overlay.view.cx = 320.0;
    overlay.view.cy = 240.0;
    overlay.view.radiusPx = 220.0;
    overlay.filter.showGrid = false;
    overlay.filter.showLimb = false;

    ProjectedLunarFeature pfCop;
    pfCop.feature = &kCopernicus;
    pfCop.position = QPointF(220.0, 200.0);
    pfCop.radiusPx = 12.0;
    pfCop.minorRatio = 0.9;
    pfCop.labelVisible = true;

    ProjectedLunarFeature pfTycho;
    pfTycho.feature = &kTycho;
    pfTycho.position = QPointF(420.0, 320.0);
    pfTycho.radiusPx = 12.0;
    pfTycho.minorRatio = 0.9;
    pfTycho.labelVisible = true;

    overlay.features = {pfCop, pfTycho};
    preview.setLunarAtlasOverlay(overlay);
    QImage rendered(preview.size(), QImage::Format_RGB32);
    preview.render(&rendered);

    // Reorder before the next paint: Tycho is now index 0, Copernicus is now index 1.
    LunarAtlasOverlay reordered = overlay;
    reordered.features = {pfTycho, pfCop};
    preview.setLunarAtlasOverlay(reordered);

    // Clicking the previously painted Copernicus label pill resolves to index 1 (Copernicus), not 0 (Tycho).
    const QPoint copLabelPos(255, 201);
    QCOMPARE(preview.hitTestAtlasFeatureAtWidgetPos(copLabelPos), 1);

    // Remove Copernicus completely before the next paint: clicking its stale pill returns -1 (dismisses).
    LunarAtlasOverlay removed = overlay;
    removed.features = {pfTycho};
    preview.setLunarAtlasOverlay(removed);
    QCOMPARE(preview.hitTestAtlasFeatureAtWidgetPos(copLabelPos), -1);

    // 2. Large foreshortened rotated crater rim (120 px native radius) + hidden feature unselectable.
    LunarAtlasOverlay rimOverlay;
    rimOverlay.view.valid = true;
    rimOverlay.view.cx = 320.0;
    rimOverlay.view.cy = 240.0;
    rimOverlay.view.radiusPx = 220.0;
    rimOverlay.filter.showGrid = false;
    rimOverlay.filter.showLimb = false;
    rimOverlay.filter.showCraterRings = true;

    ProjectedLunarFeature pfLarge;
    pfLarge.feature = &kCopernicus;
    pfLarge.position = QPointF(300.0, 240.0);
    pfLarge.radiusPx = 120.0;
    pfLarge.minorRatio = 0.5;
    pfLarge.ellipseAngleDeg = 35.0;
    pfLarge.labelVisible = true;

    // Hidden crater outside the large crater: no label and ring radius < 8 px (never drawn).
    ProjectedLunarFeature pfHidden;
    pfHidden.feature = &kHiddenCrater;
    pfHidden.position = QPointF(90.0, 90.0);
    pfHidden.radiusPx = 5.0;
    pfHidden.minorRatio = 0.9;
    pfHidden.labelVisible = false;

    rimOverlay.features = {pfLarge, pfHidden};
    preview.setDisplayShift(QPointF(14.0, -9.0));
    preview.setLunarAtlasOverlay(rimOverlay);
    preview.render(&rendered);

    // Verify large foreshortened rim hit at Fit scale (with display shift).
    constexpr double kDeg = 3.14159265358979323846 / 180.0;
    const auto centerFit = preview.frameToWidget(pfLarge.position);
    QVERIFY(centerFit.has_value());
    const double rad = pfLarge.ellipseAngleDeg * kDeg;
    const QPointF majorRimFit = *centerFit + QPointF(120.0 * std::cos(rad), 120.0 * std::sin(rad));
    const QPointF minorRimFit = *centerFit + QPointF(-60.0 * std::sin(rad), 60.0 * std::cos(rad));
    QCOMPARE(preview.hitTestAtlasFeatureAtWidgetPos(majorRimFit), 0);
    QCOMPARE(preview.hitTestAtlasFeatureAtWidgetPos(minorRimFit), 0);

    // Hidden feature's center must remain unselectable.
    const auto hiddenFit = preview.frameToWidget(pfHidden.position);
    QVERIFY(hiddenFit.has_value());
    QCOMPARE(preview.hitTestAtlasFeatureAtWidgetPos(*hiddenFit), -1);

    // Also verify when crater rings are turned off and the crater's label is hidden: empty space is unselectable.
    rimOverlay.filter.showCraterRings = false;
    rimOverlay.features[0].labelVisible = false;
    preview.setLunarAtlasOverlay(rimOverlay);
    preview.render(&rendered);
    QCOMPARE(preview.hitTestAtlasFeatureAtWidgetPos(majorRimFit), -1);
    QCOMPARE(preview.hitTestAtlasFeatureAtWidgetPos(*centerFit), -1);

    // Re-enable rings and test at 200% zoom with non-zero pan and display shift.
    rimOverlay.filter.showCraterRings = true;
    rimOverlay.features[0].labelVisible = true;
    preview.setZoomAndPan(2.0, QPointF(20.0, -15.0));
    preview.setLunarAtlasOverlay(rimOverlay);
    preview.render(&rendered);
    const auto centerZoom = preview.frameToWidget(pfLarge.position);
    QVERIFY(centerZoom.has_value());
    const QPointF minorRimZoom = *centerZoom + QPointF(-120.0 * std::sin(rad), 120.0 * std::cos(rad));
    QCOMPARE(preview.hitTestAtlasFeatureAtWidgetPos(minorRimZoom), 0);
}

QTEST_MAIN(PreviewWidgetTest)
#include "preview_tests.moc"
