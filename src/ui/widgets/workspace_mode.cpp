#include "ui/widgets/workspace_mode.h"

#include <QtGui/QFontMetrics>
#include <QtGui/QPainter>
#include <QtGui/QPainterPath>
#include <QtGui/QPixmap>
#include <QtGui/QPolygonF>

#include <algorithm>
#include <cmath>

namespace {

constexpr double kPi = 3.14159265358979323846;

void paintModeGraphic(QPainter& p, const QRectF& target, WorkspaceMode mode,
    const QColor& fg, const QColor& accent, const QColor& bgCut)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);

    const double s = std::min(target.width(), target.height());
    const double cx = target.center().x();
    const double cy = target.center().y();
    const double r = s * 0.37;

    switch (mode)
    {
    case WorkspaceMode::Flashes:
    {
        // Faint earthlit limb outline.
        QColor limb = fg;
        limb.setAlpha(115);
        p.setPen(QPen(limb, std::max(1.0, s * 0.055)));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(cx, cy), r, r);

        // Lit lunar crescent on the left via path subtraction.
        QPainterPath disk;
        disk.addEllipse(QPointF(cx, cy), r, r);
        QPainterPath shadow;
        shadow.addEllipse(QRectF(cx - r * 0.52, cy - r * 1.05, r * 1.87, r * 2.10));
        QPainterPath crescent = disk.subtracted(shadow);
        QColor lit = fg;
        lit.setAlpha(225);
        p.setPen(Qt::NoPen);
        p.setBrush(lit);
        p.drawPath(crescent);

        // 4-point impact flash starburst on the dark earthlit side.
        const double fx = cx + r * 0.38;
        const double fy = cy - r * 0.12;
        const double rLong = r * 0.54;
        const double rShort = r * 0.17;
        QPolygonF star;
        star.reserve(8);
        for (int i = 0; i < 8; ++i)
        {
            const double ang = i * kPi / 4.0;
            const double rad = (i % 2 == 0) ? rLong : rShort;
            star << QPointF(fx + rad * std::cos(ang), fy + rad * std::sin(ang));
        }
        p.setBrush(accent);
        p.drawPolygon(star);
        p.setBrush(accent == fg ? fg : QColor(255, 255, 255));
        p.drawEllipse(QPointF(fx, fy), r * 0.15, r * 0.15);
        break;
    }
    case WorkspaceMode::Shadows:
    {
        // Bright lunar/solar disk.
        QColor fill = fg;
        fill.setAlpha(220);
        p.setPen(QPen(fg, std::max(0.8, s * 0.04)));
        p.setBrush(fill);
        p.drawEllipse(QPointF(cx, cy), r, r);

        // Diagonal transit path across the disk.
        QColor track = accent;
        track.setAlpha(215);
        p.setPen(QPen(track, std::max(1.0, s * 0.06), Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(cx - r * 1.12, cy + r * 0.60), QPointF(cx + r * 1.12, cy - r * 0.60));

        // Dark crossing silhouette (ISS-like truss & solar arrays) at center.
        const double sx = cx + r * 0.04;
        const double sy = cy - r * 0.02;
        p.setPen(QPen(bgCut, std::max(1.4, s * 0.12), Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(sx - r * 0.38, sy - r * 0.24), QPointF(sx + r * 0.38, sy + r * 0.24));
        p.setPen(QPen(bgCut, std::max(1.0, s * 0.08), Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(sx - r * 0.20, sy + r * 0.32), QPointF(sx + r * 0.20, sy - r * 0.32));
        p.setPen(Qt::NoPen);
        p.setBrush(bgCut);
        p.drawEllipse(QPointF(sx, sy), r * 0.14, r * 0.14);
        break;
    }
    case WorkspaceMode::Sky:
    {
        // Subtle curved horizon arc near bottom.
        QColor horizon = fg;
        horizon.setAlpha(155);
        p.setPen(QPen(horizon, std::max(1.0, s * 0.065), Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawArc(QRectF(cx - r * 1.35, cy + r * 0.45, r * 2.70, r * 1.10), 25 * 16, 130 * 16);

        // Tapered diagonal meteor trail + bright head.
        const double x0 = cx - r * 0.95;
        const double y0 = cy - r * 0.78;
        const double x1 = cx + r * 0.64;
        const double y1 = cy + r * 0.18;
        const double dx = x1 - x0;
        const double dy = y1 - y0;
        const double len = std::hypot(dx, dy);
        const double nx = -dy / len;
        const double ny = dx / len;
        const double wHead = r * 0.17;
        QPolygonF tail;
        tail << QPointF(x0, y0)
             << QPointF(x1 + nx * wHead, y1 + ny * wHead)
             << QPointF(x1 - nx * wHead, y1 - ny * wHead);
        QColor trail = accent;
        trail.setAlpha(235);
        p.setPen(Qt::NoPen);
        p.setBrush(trail);
        p.drawPolygon(tail);
        p.setBrush(fg);
        p.drawEllipse(QPointF(x1, y1), wHead * 1.15, wHead * 1.15);

        // Background stars.
        QColor star = fg;
        star.setAlpha(225);
        p.setBrush(star);
        p.drawEllipse(QPointF(cx + r * 0.52, cy - r * 0.66), r * 0.13, r * 0.13);
        p.drawEllipse(QPointF(cx - r * 0.68, cy + r * 0.14), r * 0.10, r * 0.10);
        p.drawEllipse(QPointF(cx - r * 0.10, cy - r * 0.76), r * 0.09, r * 0.09);
        break;
    }
    case WorkspaceMode::TimeLapse:
    {
        // Inner lunar/planetary disk.
        const double ri = r * 0.56;
        QColor fill = fg;
        fill.setAlpha(190);
        p.setPen(QPen(fg, std::max(0.8, s * 0.045)));
        p.setBrush(fill);
        p.drawEllipse(QPointF(cx, cy), ri, ri);

        // Outer progression arc (~275 deg) with arrowhead.
        const double ro = r * 1.02;
        p.setPen(QPen(accent, std::max(1.3, s * 0.095), Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        // Qt angles are counter-clockwise in 1/16 deg from 3 o'clock.
        p.drawArc(QRectF(cx - ro, cy - ro, ro * 2.0, ro * 2.0), 135 * 16, 275 * 16);

        const double ang = -50.0 * kPi / 180.0;
        const double ax = cx + ro * std::cos(ang);
        const double ay = cy + ro * std::sin(ang);
        QPolygonF arrow;
        arrow << QPointF(ax + r * 0.24, ay + r * 0.06)
              << QPointF(ax - r * 0.14, ay - r * 0.24)
              << QPointF(ax - r * 0.16, ay + r * 0.20);
        p.setPen(Qt::NoPen);
        p.setBrush(accent);
        p.drawPolygon(arrow);

        // Clock hands inside disk.
        p.setPen(QPen(bgCut, std::max(1.0, s * 0.065), Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(cx, cy), QPointF(cx, cy - ri * 0.56));
        p.drawLine(QPointF(cx, cy), QPointF(cx + ri * 0.45, cy + ri * 0.22));
        break;
    }
    case WorkspaceMode::LunarAtlas:
    {
        // Outer lunar globe outline.
        p.setPen(QPen(fg, std::max(1.0, s * 0.07)));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(cx, cy), r, r);

        // Subtle meridian & equator grid lines.
        QColor grid = fg;
        grid.setAlpha(115);
        p.setPen(QPen(grid, std::max(0.8, s * 0.045)));
        p.drawEllipse(QRectF(cx - r * 0.48, cy - r, r * 0.96, r * 2.0));
        p.drawLine(QPointF(cx - r * 0.95, cy), QPointF(cx + r * 0.95, cy));

        // Highlighted crater ring + center pin.
        const double crx = cx + r * 0.22;
        const double cry = cy - r * 0.18;
        const double crr = r * 0.34;
        p.setPen(QPen(accent, std::max(1.1, s * 0.075)));
        p.drawEllipse(QPointF(crx, cry), crr, crr);
        p.setPen(Qt::NoPen);
        p.setBrush(accent);
        p.drawEllipse(QPointF(crx, cry), r * 0.10, r * 0.10);

        // Secondary crater ring.
        QColor c2 = fg;
        c2.setAlpha(210);
        p.setPen(QPen(c2, std::max(0.9, s * 0.055)));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(cx - r * 0.36, cy + r * 0.30), r * 0.20, r * 0.20);
        break;
    }
    }

    p.restore();
}

QPixmap renderModePixmap(WorkspaceMode mode, int logicalSize, qreal dpr,
    const QColor& fg, const QColor& accent, const QColor& bgCut)
{
    const int px = std::max(1, static_cast<int>(std::lround(logicalSize * dpr)));
    QPixmap pm(px, px);
    pm.fill(Qt::transparent);
    pm.setDevicePixelRatio(dpr);
    QPainter p(&pm);
    paintModeGraphic(p, QRectF(0.0, 0.0, logicalSize, logicalSize), mode, fg, accent, bgCut);
    return pm;
}

} // namespace

QString workspaceModeKey(WorkspaceMode mode)
{
    switch (mode)
    {
    case WorkspaceMode::Flashes: return QStringLiteral("flashes");
    case WorkspaceMode::Shadows: return QStringLiteral("shadows");
    case WorkspaceMode::Sky: return QStringLiteral("sky");
    case WorkspaceMode::TimeLapse: return QStringLiteral("timelapse");
    case WorkspaceMode::LunarAtlas: return QStringLiteral("lunar_atlas");
    }
    return QStringLiteral("flashes");
}

WorkspaceVisuals workspaceVisuals(WorkspaceMode mode, UiTheme theme)
{
    WorkspaceVisuals v;
    switch (mode)
    {
    case WorkspaceMode::Flashes:
        v.label = QStringLiteral("Flashes");
        v.title = QStringLiteral("Flashes");
        v.subtitle = QStringLiteral("Earthlit Moon · brief impact flashes");
        v.dockTitle = QStringLiteral("Detection — Flashes");
        break;
    case WorkspaceMode::Shadows:
        v.label = QStringLiteral("Shadows / crossings");
        v.title = QStringLiteral("Shadows / crossings");
        v.subtitle = QStringLiteral("Bright disk · ISS, aircraft & birds");
        v.dockTitle = QStringLiteral("Detection — Shadows / crossings");
        break;
    case WorkspaceMode::Sky:
        v.label = QStringLiteral("Sky");
        v.title = QStringLiteral("Sky");
        v.subtitle = QStringLiteral("Meteors, lightning, aurora & airglow");
        v.dockTitle = QStringLiteral("Detection — Sky");
        break;
    case WorkspaceMode::TimeLapse:
        v.label = QStringLiteral("Time-lapse");
        v.title = QStringLiteral("Time-lapse");
        v.subtitle = QStringLiteral("Periodic bursts · aligned sharp stacks");
        v.dockTitle = QStringLiteral("Time-lapse");
        break;
    case WorkspaceMode::LunarAtlas:
        v.label = QStringLiteral("Lunar Atlas");
        v.title = QStringLiteral("Lunar Atlas");
        v.subtitle = QStringLiteral("Craters, maria & live drift tracking");
        v.dockTitle = QStringLiteral("Lunar Atlas");
        break;
    }

    if (theme == UiTheme::NightRed)
    {
        // Pure zero-green, zero-blue red palette for dark adaptation at the telescope.
        v.accent = QColor("#c82828");
        v.activeBg = QColor("#761212");
        v.activeBorder = QColor("#d23030");
        v.activeBottomBar = QColor("#eb4040");
        v.hoverBg = QColor("#3d0c0c");
        v.idleBg = QColor("#220606");
        v.idleBorder = QColor("#541414");
        v.idleText = QColor("#d43e3e");
        v.activeText = QColor("#ffb2b2");
        v.bannerBg = QColor("#280707");
        v.bannerBorder = QColor("#921e1e");
        v.titleText = QColor("#ff9696");
        v.subtitleText = QColor("#ce4848");
        v.iconFg = QColor("#c43434");
        v.iconAccent = QColor("#e63a3a");
        v.activeIconFg = QColor("#ffa5a5");
        v.activeIconAccent = QColor("#ff6e6e");
        return v;
    }

    if (theme == UiTheme::System)
    {
        v.activeText = Qt::white;
        v.activeIconFg = Qt::white;
        v.activeIconAccent = QColor("#fff2be");
        v.subtitleText = QColor("#3c4450");
        switch (mode)
        {
        case WorkspaceMode::Flashes:
            v.accent = QColor("#b8720e");
            v.activeBg = QColor("#b8720e");
            v.activeBorder = QColor("#92580a");
            v.activeBottomBar = QColor("#ffd98a");
            v.hoverBg = QColor("#f2e4cc");
            v.idleBg = QColor("#f8f3ea");
            v.idleBorder = QColor("#d4b886");
            v.idleText = QColor("#5c3a0a");
            v.bannerBg = QColor("#f8f3ea");
            v.bannerBorder = QColor("#c79d58");
            v.titleText = QColor("#7a4b06");
            break;
        case WorkspaceMode::Shadows:
            v.accent = QColor("#127a8a");
            v.activeBg = QColor("#127a8a");
            v.activeBorder = QColor("#0c5c6a");
            v.activeBottomBar = QColor("#9ef0fa");
            v.hoverBg = QColor("#d6edf1");
            v.idleBg = QColor("#e8f5f7");
            v.idleBorder = QColor("#84c4ce");
            v.idleText = QColor("#0e4e5a");
            v.bannerBg = QColor("#e8f5f7");
            v.bannerBorder = QColor("#55a9b7");
            v.titleText = QColor("#0c5b69");
            break;
        case WorkspaceMode::Sky:
            v.accent = QColor("#2662c2");
            v.activeBg = QColor("#2662c2");
            v.activeBorder = QColor("#1a4a98");
            v.activeBottomBar = QColor("#b2d2ff");
            v.hoverBg = QColor("#dae6f9");
            v.idleBg = QColor("#eaf1fc");
            v.idleBorder = QColor("#94b4e4");
            v.idleText = QColor("#183e7e");
            v.bannerBg = QColor("#eaf1fc");
            v.bannerBorder = QColor("#6794d8");
            v.titleText = QColor("#1a4894");
            break;
        case WorkspaceMode::TimeLapse:
            v.accent = QColor("#683cac");
            v.activeBg = QColor("#683cac");
            v.activeBorder = QColor("#4e2a88");
            v.activeBottomBar = QColor("#dcc4ff");
            v.hoverBg = QColor("#e6dbf8");
            v.idleBg = QColor("#f2ecfc");
            v.idleBorder = QColor("#b69ae0");
            v.idleText = QColor("#482680");
            v.bannerBg = QColor("#f2ecfc");
            v.bannerBorder = QColor("#9470cc");
            v.titleText = QColor("#4f2a8c");
            break;
        case WorkspaceMode::LunarAtlas:
            v.accent = QColor("#168054");
            v.activeBg = QColor("#168054");
            v.activeBorder = QColor("#10603e");
            v.activeBottomBar = QColor("#a6f5cf");
            v.hoverBg = QColor("#d5efe3");
            v.idleBg = QColor("#e8f7f0");
            v.idleBorder = QColor("#84caaa");
            v.idleText = QColor("#105638");
            v.bannerBg = QColor("#e8f7f0");
            v.bannerBorder = QColor("#54b388");
            v.titleText = QColor("#0f5e3c");
            break;
        }
        v.iconFg = v.idleText;
        v.iconAccent = v.accent;
        return v;
    }

    // Dark theme (default).
    v.activeText = Qt::white;
    v.idleText = QColor("#d8dfea");
    v.subtitleText = QColor("#cad4e0");
    v.iconFg = QColor("#ced6e4");
    v.activeIconFg = Qt::white;

    switch (mode)
    {
    case WorkspaceMode::Flashes:
        v.accent = QColor("#eba834");
        v.activeBg = QColor("#764c12");
        v.activeBorder = QColor("#f5b844");
        v.activeBottomBar = QColor("#f5b844");
        v.hoverBg = QColor("#3c3224");
        v.idleBg = QColor("#2c2722");
        v.idleBorder = QColor("#5c4a2e");
        v.bannerBg = QColor("#2e2416");
        v.bannerBorder = QColor("#9c6e26");
        v.titleText = QColor("#ffe098");
        v.iconAccent = QColor("#eba834");
        v.activeIconAccent = QColor("#ffeeb9");
        break;
    case WorkspaceMode::Shadows:
        v.accent = QColor("#3ec6d4");
        v.activeBg = QColor("#146070");
        v.activeBorder = QColor("#4ed4e2");
        v.activeBottomBar = QColor("#4ed4e2");
        v.hoverBg = QColor("#243942");
        v.idleBg = QColor("#1f2930");
        v.idleBorder = QColor("#305662");
        v.bannerBg = QColor("#152a31");
        v.bannerBorder = QColor("#2e8c9c");
        v.titleText = QColor("#a6eff7");
        v.iconAccent = QColor("#3ec6d4");
        v.activeIconAccent = QColor("#b8f5fc");
        break;
    case WorkspaceMode::Sky:
        v.accent = QColor("#629eff");
        v.activeBg = QColor("#224c94");
        v.activeBorder = QColor("#6ca8ff");
        v.activeBottomBar = QColor("#6ca8ff");
        v.hoverBg = QColor("#27344c");
        v.idleBg = QColor("#202634");
        v.idleBorder = QColor("#384c72");
        v.bannerBg = QColor("#18233a");
        v.bannerBorder = QColor("#4472c2");
        v.titleText = QColor("#b8d8ff");
        v.iconAccent = QColor("#629eff");
        v.activeIconAccent = QColor("#cfe3ff");
        break;
    case WorkspaceMode::TimeLapse:
        v.accent = QColor("#b080f8");
        v.activeBg = QColor("#543486");
        v.activeBorder = QColor("#b686fc");
        v.activeBottomBar = QColor("#b686fc");
        v.hoverBg = QColor("#342a46");
        v.idleBg = QColor("#272232");
        v.idleBorder = QColor("#523e74");
        v.bannerBg = QColor("#251b36");
        v.bannerBorder = QColor("#7a52ba");
        v.titleText = QColor("#dac2ff");
        v.iconAccent = QColor("#b080f8");
        v.activeIconAccent = QColor("#e6d4ff");
        break;
    case WorkspaceMode::LunarAtlas:
        v.accent = QColor("#48ce92");
        v.activeBg = QColor("#166646");
        v.activeBorder = QColor("#54d89e");
        v.activeBottomBar = QColor("#54d89e");
        v.hoverBg = QColor("#223b32");
        v.idleBg = QColor("#1e2c27");
        v.idleBorder = QColor("#305e4a");
        v.bannerBg = QColor("#142e24");
        v.bannerBorder = QColor("#32946a");
        v.titleText = QColor("#aaf4d0");
        v.iconAccent = QColor("#48ce92");
        v.activeIconAccent = QColor("#c6fae0");
        break;
    }
    return v;
}

QIcon workspaceModeIcon(WorkspaceMode mode, int logicalSize, bool active, UiTheme theme)
{
    const WorkspaceVisuals v = workspaceVisuals(mode, theme);
    const QColor fg = active ? v.activeIconFg : v.iconFg;
    const QColor acc = active ? v.activeIconAccent : v.iconAccent;
    const QColor cut = active ? v.activeBg : v.idleBg;

    QIcon icon;
    icon.addPixmap(renderModePixmap(mode, logicalSize, 1.0, fg, acc, cut));
    icon.addPixmap(renderModePixmap(mode, logicalSize, 2.0, fg, acc, cut));
    return icon;
}

QString workspaceButtonStyle(WorkspaceMode mode, UiTheme theme)
{
    const WorkspaceVisuals v = workspaceVisuals(mode, theme);
    const QColor disBg = theme == UiTheme::NightRed ? QColor("#160404")
        : (theme == UiTheme::System ? QColor("#ebedf0") : QColor("#1c2028"));
    const QColor disText = theme == UiTheme::NightRed ? QColor("#662020")
        : (theme == UiTheme::System ? QColor("#88909c") : QColor("#6b7485"));
    const QColor disBorder = theme == UiTheme::NightRed ? QColor("#2c0a0a")
        : (theme == UiTheme::System ? QColor("#cfd5de") : QColor("#2a303c"));
    const QColor disCheckedBg = v.activeBg.darker(theme == UiTheme::System ? 115 : 130);
    const QColor disCheckedText = theme == UiTheme::NightRed ? QColor("#d07272")
        : (theme == UiTheme::System ? QColor("#eef2f6") : QColor("#dce3ed"));

    return QStringLiteral(
        "QToolButton {"
        "  background: %1; color: %2; border: 1px solid %3; border-radius: 5px;"
        "  padding: 5px 11px 6px 9px; font-weight: 600;"
        "}"
        "QToolButton:hover {"
        "  background: %4; border-color: %5;"
        "}"
        "QToolButton:checked {"
        "  background: %6; color: %7; border: 1px solid %5; border-bottom: 3px solid %8;"
        "  padding: 5px 11px 4px 9px; font-weight: bold;"
        "}"
        "QToolButton:disabled {"
        "  background: %9; color: %10; border: 1px solid %11; font-weight: normal;"
        "}"
        "QToolButton:checked:disabled {"
        "  background: %12; color: %13; border: 1px solid %5; border-bottom: 3px solid %8;"
        "  padding: 5px 11px 4px 9px; font-weight: bold;"
        "}")
        .arg(v.idleBg.name(), v.idleText.name(), v.idleBorder.name(),
             v.hoverBg.name(), v.activeBorder.name(),
             v.activeBg.name(), v.activeText.name(), v.activeBottomBar.name(),
             disBg.name(), disText.name(), disBorder.name(),
             disCheckedBg.name(), disCheckedText.name());
}

QString workspaceToolBarStyle(WorkspaceMode mode, UiTheme theme)
{
    const WorkspaceVisuals v = workspaceVisuals(mode, theme);
    if (theme == UiTheme::NightRed)
        return QStringLiteral("QToolBar#workspaceToolBar { background: #100202; border: none; border-bottom: 2px solid %1; padding: 2px 4px; }")
            .arg(v.accent.name());
    if (theme == UiTheme::System)
        return QStringLiteral("QToolBar#workspaceToolBar { border: none; border-bottom: 2px solid %1; padding: 2px 4px; }")
            .arg(v.accent.name());
    return QStringLiteral("QToolBar#workspaceToolBar { background: #181c23; border: none; border-bottom: 2px solid %1; padding: 2px 4px; }")
        .arg(v.accent.name());
}

ModeHeaderBadge::ModeHeaderBadge(Variant variant, WorkspaceMode mode, QWidget* parent)
    : QWidget(parent), variant_(variant), mode_(mode), theme_(currentUiTheme())
{
    setSizePolicy(variant_ == Variant::SidebarBanner ? QSizePolicy::Expanding : QSizePolicy::Maximum,
                  QSizePolicy::Fixed);
    setAttribute(Qt::WA_NoSystemBackground, false);
}

void ModeHeaderBadge::setMode(WorkspaceMode mode)
{
    if (mode_ == mode) return;
    mode_ = mode;
    updateGeometry();
    update();
}

void ModeHeaderBadge::refreshTheme(UiTheme theme)
{
    theme_ = theme;
    update();
}

QString ModeHeaderBadge::titleText() const
{
    const WorkspaceVisuals v = workspaceVisuals(mode_, theme_);
    return variant_ == Variant::TopBarCompact ? v.title.toUpper() : v.title;
}

QString ModeHeaderBadge::subtitleText() const
{
    return workspaceVisuals(mode_, theme_).subtitle;
}

QSize ModeHeaderBadge::sizeHint() const
{
    QFont titleFont = font();
    titleFont.setBold(true);
    titleFont.setPointSizeF(std::max(8.5, titleFont.pointSizeF() + (variant_ == Variant::SidebarBanner ? 1.0 : 0.0)));
    QFont subFont = font();
    subFont.setPointSizeF(std::max(7.5, subFont.pointSizeF() - 1.0));

    const QFontMetrics titleFm(titleFont);
    const QFontMetrics subFm(subFont);
    const int textW = std::max(titleFm.horizontalAdvance(titleText()), subFm.horizontalAdvance(subtitleText()));
    const int iconSize = variant_ == Variant::SidebarBanner ? 24 : 20;
    const int textH = titleFm.height() + subFm.height() + 1;

    if (variant_ == Variant::TopBarCompact)
        return {12 + iconSize + 8 + textW + 12, std::max(34, textH + 8)};
    return {std::max(220, 14 + iconSize + 10 + textW + 14), std::max(44, textH + 12)};
}

QSize ModeHeaderBadge::minimumSizeHint() const
{
    const int h = sizeHint().height();
    return variant_ == Variant::TopBarCompact ? QSize(0, h) : QSize(140, h);
}

void ModeHeaderBadge::paintEvent(QPaintEvent*)
{
    if (width() < 24 || height() < 16) return;
    const WorkspaceVisuals v = workspaceVisuals(mode_, theme_);

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QRectF card = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    const qreal radius = 5.0;

    // Rounded background and border.
    QPainterPath cardPath;
    cardPath.addRoundedRect(card, radius, radius);
    p.fillPath(cardPath, v.bannerBg);

    // Solid left accent bar clipped cleanly inside the rounded card.
    p.save();
    p.setClipPath(cardPath);
    p.fillRect(QRectF(card.left(), card.top(), 4.5, card.height()), v.accent);
    p.restore();

    p.setPen(QPen(v.bannerBorder, 1.0));
    p.setBrush(Qt::NoBrush);
    p.drawPath(cardPath);

    // Vector mode graphic.
    const int iconSize = variant_ == Variant::SidebarBanner ? 24 : 20;
    const qreal iconX = card.left() + (variant_ == Variant::SidebarBanner ? 12.0 : 10.0);
    const qreal iconY = card.center().y() - iconSize / 2.0;
    paintModeGraphic(p, QRectF(iconX, iconY, iconSize, iconSize), mode_,
                     theme_ == UiTheme::System ? v.idleText : v.activeIconFg,
                     v.accent, v.bannerBg);

    // Bold title and elided subtitle.
    const qreal textX = iconX + iconSize + (variant_ == Variant::SidebarBanner ? 9.0 : 8.0);
    const qreal textW = std::max(0.0, card.right() - textX - 8.0);
    if (textW < 10.0) return;

    QFont titleFont = font();
    titleFont.setBold(true);
    titleFont.setPointSizeF(std::max(8.5, titleFont.pointSizeF() + (variant_ == Variant::SidebarBanner ? 1.0 : 0.0)));
    QFont subFont = font();
    subFont.setPointSizeF(std::max(7.5, subFont.pointSizeF() - 1.0));

    const QFontMetrics titleFm(titleFont);
    const QFontMetrics subFm(subFont);
    const int totalH = titleFm.height() + subFm.height() + 1;
    const qreal topY = card.center().y() - totalH / 2.0;

    p.setFont(titleFont);
    p.setPen(v.titleText);
    const QString title = titleFm.elidedText(titleText(), Qt::ElideRight, static_cast<int>(textW));
    p.drawText(QRectF(textX, topY, textW, titleFm.height()), Qt::AlignLeft | Qt::AlignVCenter, title);

    p.setFont(subFont);
    p.setPen(v.subtitleText);
    const QString sub = subFm.elidedText(subtitleText(), Qt::ElideRight, static_cast<int>(textW));
    p.drawText(QRectF(textX, topY + titleFm.height() + 1, textW, subFm.height()), Qt::AlignLeft | Qt::AlignVCenter, sub);
}
