#include "ui/flash_ready_dialog.h"

#include "ui/widgets/control_help.h"
#include "ui/widgets/theme.h"

#include <QtWidgets/QFrame>
#include <QtWidgets/QGridLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QScrollArea>

namespace {

struct About
{
    const char* name;
    const char* help;
};

// In the order of FlashReadiness::Step.
constexpr std::array<About, FlashReadiness::Count> kAbout{{
    {"Site", "Your latitude, longitude and height, and the aperture and focal length of the telescope. They are saved, so look at them when you "
        "have moved or changed the telescope, or when you use a Barlow lens or a reducer.\n\nThe place on the Moon of each flash depends on them, "
        "and so do the size of a pixel, the seeing in arcseconds and the report. An observer who compares notes with you needs them too."},
    {"Brightness", "Do this before the other steps: they depend on the exposure and the gain.\n\nToo dark, and faint flashes are lost between "
        "the steps of brightness of the camera. Too bright, and the ground comes near the limit above which nothing is watched.\n\n"
        "Measure… opens Measure → Area. Draw an area on the ground that only the Earth lights. An exposure of about 33 ms or less keeps short flashes bright."},
    {"Stabilization", "The picture always moves a little: wind, the mount, the air. The stabilization follows the Moon inside the detection, "
        "so that this movement does not hide faint flashes or look like one. The saved frames stay as they are."},
    {"Guiding", "Optional. It needs a mount with an ASCOM driver. Guiding keeps the Moon at its place in the picture for hours, so that you "
        "do not need to bring it back.\n\nGuiding… opens the panel. Press Connect, Calibrate and Start guiding there."},
    {"Seeing", "Optional. It measures how wide a point of light is tonight. A flash cannot be sharper than that, but a hit of a particle on "
        "the sensor can. The report uses it to judge each find.\n\nMeasure… opens Measure → Seeing."},
    {"NotWatched", "The bright side of the Moon and the glare beside it make false finds, and no flash can be seen there. Ignore brighter than "
        "leaves them out, with a margin.\n\nShow it marks in red what is left out. The dark side should stay free. Draw a mask over anything "
        "else that is in the way, such as a tree."},
    {"Noise", "K says how much brighter than the noise a find must be. A K just above the noise of tonight finds the faintest flashes without many "
        "false ones.\n\nThe measurement looks at the live picture for about 20 seconds. Then the panel offers a K and a minimum patch. You decide."},
    {"Coordinates", "Do this last: it needs the stabilization. SeleneWatch compares the picture with maps of the Moon, so that each flash gets its "
        "latitude and longitude.\n\nIn a group it is needed: without it your station cannot look for the flashes of the others in your frames."},
}};

QString colour(ReadyStep::Mark mark)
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

QString sign(ReadyStep::Mark mark)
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

QString needText(ReadyStep::Need need)
{
    return need == ReadyStep::Need::Optional ? "optional" : need == ReadyStep::Need::Needed ? "needed for your group" : "recommended";
}

// Sets a text only when it is another one: the window is refreshed twice a second.
void put(QLabel* label, const QString& text)
{
    if (label->text() != text) label->setText(text);
}

} // namespace

FlashReadyDialog::FlashReadyDialog(QWidget* parent)
    : QDialog(parent, Qt::Window)
{
    setObjectName("flashReadyDialog");
    setWindowTitle("Get ready for a flash watch");
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    auto* scroll = new QScrollArea;
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto* page = new QWidget;
    scroll->setWidget(page);
    outer->addWidget(scroll);
    auto* layout = new QVBoxLayout(page);
    auto* intro = new QLabel("Best done in this order. Nothing here is a must: Start monitoring works at any time.");
    intro->setWordWrap(true);
    layout->addWidget(intro);

    auto* grid = new QGridLayout;
    grid->setColumnStretch(1, 1);
    grid->setHorizontalSpacing(10);
    grid->setVerticalSpacing(2);
    layout->addLayout(grid);
    const FlashReadiness empty = judgeFlashReadiness({});
    for (int i = 0; i < FlashReadiness::Count; ++i)
    {
        Row& row = rows_[i];
        const About& about = kAbout[i];
        const QString name = about.name;
        row.mark = new QLabel;
        row.mark->setObjectName("ready" + name + "Mark");
        row.mark->setAlignment(Qt::AlignHCenter | Qt::AlignTop);
        row.mark->setFixedWidth(2 * fontMetrics().height());
        auto* title = new QLabel(QString("<b>%1. %2</b>").arg(i + 1).arg(empty.steps[i].title));
        title->setToolTip(about.help);
        title->setWhatsThis(about.help);
        row.need = new QLabel;
        row.need->setObjectName("ready" + name + "Need");
        row.need->setStyleSheet("color: gray;");
        auto* head = new QHBoxLayout;
        head->addWidget(title);
        head->addWidget(makeHelpIcon(title, page));
        head->addSpacing(8);
        head->addWidget(row.need);
        head->addStretch(1);
        row.text = new QLabel;
        row.text->setObjectName("ready" + name + "Text");
        row.text->setTextFormat(Qt::PlainText);
        row.text->setWordWrap(true);
        row.text->setAlignment(Qt::AlignLeft | Qt::AlignTop);
        row.text->setMinimumHeight(2 * fontMetrics().lineSpacing() + 6); // The rows stay where they are.
        row.button = new QPushButton;
        row.button->setObjectName("ready" + name + "Button");
        row.button->setAutoDefault(false);
        row.button->setMinimumWidth(fontMetrics().horizontalAdvance("Measure noise level") + 24);
        grid->addWidget(row.mark, 2 * i, 0, 2, 1);
        grid->addLayout(head, 2 * i, 1);
        grid->addWidget(row.button, 2 * i, 2, 2, 1, Qt::AlignVCenter);
        grid->addWidget(row.text, 2 * i + 1, 1);
        connect(row.button, &QPushButton::clicked, this, [this, i] { emit stepPressed(static_cast<FlashReadiness::Step>(i)); });
    }
    auto* rule = new QFrame;
    rule->setFrameShape(QFrame::HLine);
    layout->addWidget(rule);
    const auto line = [&](const char* objectName) {
        auto* label = new QLabel;
        label->setObjectName(objectName);
        label->setTextFormat(Qt::PlainText);
        label->setWordWrap(true);
        layout->addWidget(label);
        return label;
    };
    clock_ = line("readyClock");
    frames_ = line("readyFrames");
    summary_ = line("readySummary");
    QFont bold = summary_->font();
    bold.setBold(true);
    summary_->setFont(bold);
    layout->addStretch(1);
    setState(empty);
    resize(580, 690);
}

void FlashReadyDialog::setState(const FlashReadiness& state)
{
    for (int i = 0; i < FlashReadiness::Count; ++i)
    {
        const ReadyStep& step = state.steps[i];
        const Row& row = rows_[i];
        put(row.mark, sign(step.mark));
        const QString style = "font-size: 17pt; font-weight: bold; color: " + colour(step.mark);
        if (row.mark->styleSheet() != style) row.mark->setStyleSheet(style);
        put(row.need, needText(step.need));
        put(row.text, step.text);
        row.button->setVisible(!step.button.isEmpty());
        if (row.button->text() != step.button) row.button->setText(step.button);
        row.button->setEnabled(step.why.isEmpty());
        row.button->setToolTip(step.why);
    }
    const auto light = [](QLabel* label, const ReadyLight& now) {
        put(label, (!now.good ? "○  " : *now.good ? "✓  " : "⚠  ") + now.text);
        const QString style = !now.good ? "color: gray;" : *now.good ? QString()
            : QString("color: %1;").arg(currentUiTheme() == UiTheme::NightRed ? "#ff4444" : "#d0651d");
        if (label->styleSheet() != style) label->setStyleSheet(style);
    };
    light(clock_, state.clock);
    light(frames_, state.frames);
    put(summary_, state.ready() ? "Everything recommended is done. Press Start monitoring when you like."
        : QString("%1 of %2 done.").arg(state.done()).arg(int(FlashReadiness::Count)));
}
