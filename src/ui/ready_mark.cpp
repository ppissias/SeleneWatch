#include "ui/ready_mark.h"

#include "ui/widgets/theme.h"

QString readyColour(ReadyStep::Mark mark)
{
    const UiTheme theme = currentUiTheme();
    const bool night = theme == UiTheme::NightRed;
    switch (mark)
    {
    case ReadyStep::Mark::Done: return night ? "#ff8176" : "#2f9e5a";
    case ReadyStep::Mark::Again: return night ? "#ef3030" : "#d08a1d";
    case ReadyStep::Mark::Working: return night ? "#e45a50" : "#3f8fd0";
    case ReadyStep::Mark::Open: break;
    }
    return night ? "#a03a34" : "#8a94a0";
}

QString readySign(ReadyStep::Mark mark)
{
    switch (mark)
    {
    case ReadyStep::Mark::Done: return "✓";
    case ReadyStep::Mark::Again: return "↻";
    case ReadyStep::Mark::Working: return "…";
    case ReadyStep::Mark::Open: break;
    }
    return "○";
}
