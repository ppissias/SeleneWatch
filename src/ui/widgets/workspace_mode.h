#pragma once

#include "ui/widgets/theme.h"

#include <QtCore/QString>
#include <QtGui/QColor>
#include <QtGui/QIcon>
#include <QtWidgets/QWidget>

// Visual identity for SeleneWatch's five observing workspaces: colors (for
// Dark, System light, and dark-adaptation-safe Red night vision), custom
// vector icons, top-bar button stylesheets, and the reusable active-mode
// header badge shown in the top bar and at the top of the right sidebar.
enum class WorkspaceMode
{
    Flashes = 0,
    Shadows = 1,
    Sky = 2,
    TimeLapse = 3,
    LunarAtlas = 4,
};

constexpr int kWorkspaceModeCount = 5;

// Stable lowercase settings key for a workspace mode (e.g., per-mode layout).
[[nodiscard]] QString workspaceModeKey(WorkspaceMode mode);

// Theme-resolved labels and palette for one observing workspace.
struct WorkspaceVisuals
{
    QString label;
    QString title;
    QString subtitle;
    QString dockTitle;

    QColor accent;
    QColor activeBg;
    QColor activeBorder;
    QColor activeBottomBar;
    QColor hoverBg;
    QColor idleBg;
    QColor idleBorder;
    QColor idleText;
    QColor activeText;

    QColor bannerBg;
    QColor bannerBorder;
    QColor titleText;
    QColor subtitleText;

    QColor iconFg;
    QColor iconAccent;
    QColor activeIconFg;
    QColor activeIconAccent;
};

[[nodiscard]] WorkspaceVisuals workspaceVisuals(WorkspaceMode mode, UiTheme theme = currentUiTheme());
[[nodiscard]] QIcon workspaceModeIcon(WorkspaceMode mode, int logicalSize, bool active, UiTheme theme = currentUiTheme());
[[nodiscard]] QString workspaceButtonStyle(WorkspaceMode mode, UiTheme theme = currentUiTheme());
[[nodiscard]] QString workspaceToolBarStyle(WorkspaceMode mode, UiTheme theme = currentUiTheme());

// Painted active-mode indicator card with a left accent stripe, crisp vector
// icon, bold mode title, and elided subtitle. Shared by the compact top-bar
// badge and the right-sidebar mode header strip.
class ModeHeaderBadge final : public QWidget
{
    Q_OBJECT
public:
    enum class Variant
    {
        TopBarCompact,
        SidebarBanner,
    };

    explicit ModeHeaderBadge(Variant variant, WorkspaceMode mode = WorkspaceMode::Flashes, QWidget* parent = nullptr);

    void setMode(WorkspaceMode mode);
    void refreshTheme(UiTheme theme = currentUiTheme());
    [[nodiscard]] WorkspaceMode mode() const { return mode_; }
    [[nodiscard]] QString titleText() const;
    [[nodiscard]] QString subtitleText() const;

    [[nodiscard]] QSize sizeHint() const override;
    [[nodiscard]] QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    Variant variant_;
    WorkspaceMode mode_;
    UiTheme theme_;
};
