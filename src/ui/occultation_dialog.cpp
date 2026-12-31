#include "ui/occultation_dialog.h"

#include "ui/ready_mark.h"
#include "ui/widgets/control_help.h"

#include <QtCore/QDate>
#include <QtCore/QTimeZone>
#include <QtGui/QFontMetrics>
#include <QtWidgets/QDateTimeEdit>
#include <QtWidgets/QDialogButtonBox>
#include <QtWidgets/QDoubleSpinBox>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QFrame>
#include <QtWidgets/QGridLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QScrollArea>
#include <QtWidgets/QSpinBox>

namespace {

struct About
{
    const char* name;
    const char* title;
    const char* help;
};

// In the order of OccultationSteps::Step.
constexpr std::array<About, OccultationSteps::Count> kAbout{{
    {"Star", "1. Star and time", "The prediction names the star and gives a time for your place. SeleneWatch knows numbers of UCAC4, TYC, HIP, HD and Gaia DR3, "
        "proper names, and coordinates such as \"21 40 24.1 -14 05 11\".\n\nIt asks star catalogues on the internet for the place and the brightness. Only the name "
        "or the place of the star is sent. With your own Gaia account (Settings → Gaia account…) it asks the archive of ESA first."},
    {"Find", "2. Find it", "Go to… solves the stars of a picture, moves the telescope, and checks where it arrived. Without such a mount, point the telescope yourself.\n\n"
        "Find it in the picture solves the stars in view and marks the star with its name. A name without a dashed ring means that a star was seen there, alone and about as "
        "bright as expected."},
    {"Exposure", "3. Exposure", "Use the shortest exposure with which the star stands out in every frame: the time of the event cannot be known better than about one exposure. "
        "The star must not be overexposed.\n\nSet exposure, gain and region in the camera's panel. A small region gives more frames a second and smaller files."},
    {"Guiding", "4. Guiding", "Recommended, not a must. Without it a mount drifts slowly, and in a long recording the star can leave the picture.\n\nThe guiding needs a star of its own, "
        "because the star of the event vanishes. SeleneWatch takes a bright one that stands alone. You can also draw a box around one yourself, with Draw lock box.\n\n"
        "Guiding is offered with every watch while this window is open or the recording is switched on."},
    {"Clock", "5. Clock", "The time of each frame comes from the clock of this computer. SeleneWatch asks a time server how far this clock is off, and notes it beside the video. "
        "It does not set the clock and does not change the times in the video.\n\nFor times to a few hundredths of a second, let a time program such as Meinberg NTP keep the clock right."},
    {"Delay", "6. Delay of the camera", "Between the end of an exposure and the time that a frame gets, the frame travels through the camera and the cable. "
        "Measured with a light that blinks at a known time, such as that of a GPS receiver, this delay can be noted beside the video.\n\nIt depends on the settings of the camera and on the "
        "row of the sensor. Without it the length of the event can still be measured. Only its exact time stays less certain."},
    {"Record", "7. Record", "The recording starts and ends by itself around the predicted time. It runs in Preview: nothing is searched in the frames, and no clips are saved.\n\n"
        "Beside the video stand occultation.txt with all that is known about the star and the times, and pictures of the star field. Measure the video with a program for occultations, "
        "such as PyMovie with PyOTE, or Tangra."},
}};

// Sets a text only when it is another one: the window is refreshed twice a second.
template <typename Widget> void put(Widget* widget, const QString& text)
{
    if (widget->text() != text) widget->setText(text);
}

QSpinBox* minutesBox(const char* name, const QString& help)
{
    auto* box = new QSpinBox;
    box->setObjectName(name);
    box->setRange(5, 3600);
    box->setValue(120);
    box->setSingleStep(30);
    box->setSuffix(" s");
    box->setToolTip(help);
    return box;
}

} // namespace

OccultationDialog::OccultationDialog(QWidget* parent) : QDialog(parent, Qt::Window)
{
    setObjectName("occultationDialog");
    setWindowTitle("Asteroid occultation");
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
    auto* intro = new QLabel("An asteroid passes in front of a star, and the star is gone for some seconds. Choose the star, go there, and record it.");
    intro->setWordWrap(true);
    layout->addWidget(intro);

    star_ = new QLineEdit;
    star_->setObjectName("occultationStar");
    star_->setPlaceholderText("UCAC4 380-168166");
    star_->setToolTip(kAbout[OccultationSteps::Star].help);
    time_ = new QDateTimeEdit;
    time_->setObjectName("occultationTime");
    time_->setTimeZone(QTimeZone::UTC);
    time_->setDisplayFormat("yyyy-MM-dd HH:mm:ss 'UTC'");
    time_->setCalendarPopup(true);
    const QDateTime now = QDateTime::currentDateTimeUtc();
    time_->setDateTime(QDateTime(now.date(), QTime(now.time().hour(), 0), QTimeZone::UTC).addSecs(3600));
    time_->setToolTip("The predicted time of the middle of the event at your place, in UTC.");
    before_ = minutesBox("occultationBefore", "The recording starts this long before the predicted time. Predictions can be off by some seconds, "
        "and the light before and after the event is needed to measure it.");
    after_ = minutesBox("occultationAfter", "The recording ends this long after the predicted time.");
    goTo_ = new QPushButton("Go to…");
    goTo_->setObjectName("occultationGoTo");
    goTo_->setAutoDefault(false);

    auto* grid = new QGridLayout;
    grid->setColumnStretch(1, 1);
    grid->setHorizontalSpacing(10);
    grid->setVerticalSpacing(3);
    layout->addLayout(grid);
    int line = 0;
    for (int i = 0; i < OccultationSteps::Count; ++i)
    {
        Row& row = rows_[i];
        const About& about = kAbout[i];
        if (i)
        {
            auto* rule = new QFrame;
            rule->setFrameShape(QFrame::HLine);
            rule->setFrameShadow(QFrame::Sunken);
            grid->addWidget(rule, line++, 0, 1, 3);
        }
        row.mark = new QLabel;
        row.mark->setObjectName(QString("occultationMark%1").arg(about.name));
        row.mark->setAlignment(Qt::AlignHCenter | Qt::AlignTop);
        row.mark->setFixedWidth(28);
        grid->addWidget(row.mark, line, 0, 2, 1, Qt::AlignTop);
        auto* title = new QLabel(QString("<b>%1</b>").arg(QString(about.title).toHtmlEscaped()));
        title->setToolTip(about.help);
        auto* head = new QHBoxLayout;
        head->addWidget(title);
        head->addWidget(makeHelpIcon(title));
        head->addStretch();
        grid->addLayout(head, line, 1);
        row.button = new QPushButton;
        row.button->setObjectName(QString("occultationButton%1").arg(about.name));
        row.button->setAutoDefault(false);
        auto* buttons = new QVBoxLayout;
        if (i == OccultationSteps::Find) buttons->addWidget(goTo_);
        buttons->addWidget(row.button);
        buttons->addStretch();
        grid->addLayout(buttons, line, 2, i == OccultationSteps::Star ? 3 : 2, 1);
        if (i == OccultationSteps::Star)
        {
            auto* form = new QFormLayout;
            form->addRow("Star", star_);
            auto* times = new QHBoxLayout;
            times->addWidget(time_, 1);
            times->addSpacing(6);
            times->addWidget(new QLabel("from"));
            times->addWidget(before_);
            times->addWidget(new QLabel("before to"));
            times->addWidget(after_);
            times->addWidget(new QLabel("after"));
            form->addRow("Predicted", times);
            grid->addLayout(form, ++line, 1);
        }
        row.text = new QLabel;
        row.text->setObjectName(QString("occultationText%1").arg(about.name));
        row.text->setWordWrap(true);
        row.text->setTextFormat(Qt::PlainText);
        row.text->setTextInteractionFlags(Qt::TextSelectableByMouse);
        row.text->setAlignment(Qt::AlignLeft | Qt::AlignTop);
        // Room for two lines, so that the rows below do not jump when a text changes.
        row.text->setMinimumHeight(2 * row.text->fontMetrics().lineSpacing());
        grid->addWidget(row.text, ++line, 1);
        ++line;
        connect(row.button, &QPushButton::clicked, this, [this, i] {
            if (i != OccultationSteps::Star) emit stepPressed(static_cast<OccultationSteps::Step>(i));
            else if (lookingUp_) emit stopLookUpRequested();
            else emit lookUpRequested(star_->text().trimmed());
        });
    }
    layout->addStretch();
    connect(star_, &QLineEdit::returnPressed, this, [this] { if (!lookingUp_) emit lookUpRequested(star_->text().trimmed()); });
    connect(star_, &QLineEdit::textEdited, this, &OccultationDialog::starEdited);
    connect(time_, &QDateTimeEdit::dateTimeChanged, this, [this] { timeTyped_ = true; emit timeEdited(); });
    for (auto* box : {before_, after_}) connect(box, &QSpinBox::valueChanged, this, &OccultationDialog::timeEdited);
    connect(goTo_, &QPushButton::clicked, this, &OccultationDialog::goToRequested);
    installControlHelp(this);
    resize(640, 780);
}

void OccultationDialog::setStar(const QString& name) { star_->setText(name); }

std::optional<std::chrono::system_clock::time_point> OccultationDialog::predicted() const
{
    if (!timeTyped_) return {};
    return std::chrono::system_clock::time_point{} + std::chrono::milliseconds{time_->dateTime().toMSecsSinceEpoch()};
}

std::chrono::seconds OccultationDialog::before() const { return std::chrono::seconds(before_->value()); }
std::chrono::seconds OccultationDialog::after() const { return std::chrono::seconds(after_->value()); }

void OccultationDialog::setState(const OccultationSteps& state, bool locked, bool lookingUp, const QString& goToProblem)
{
    lookingUp_ = lookingUp;
    for (QWidget* widget : std::initializer_list<QWidget*>{star_, time_, before_, after_}) widget->setEnabled(!locked);
    goTo_->setEnabled(goToProblem.isEmpty());
    goTo_->setToolTip(goToProblem.isEmpty() ? "Moves the telescope to this star, after you have approved it." : goToProblem);
    for (int i = 0; i < OccultationSteps::Count; ++i)
    {
        const ReadyStep& step = state.steps[i];
        Row& row = rows_[i];
        put(row.mark, readySign(step.mark));
        const QString style = "font-size: 17pt; font-weight: bold; color: " + readyColour(step.mark);
        if (row.mark->styleSheet() != style) row.mark->setStyleSheet(style);
        put(row.text, step.text);
        row.button->setVisible(!step.button.isEmpty());
        if (!step.button.isEmpty()) put(row.button, step.button);
        row.button->setEnabled(step.why.isEmpty() && !(i == OccultationSteps::Star && locked));
        row.button->setToolTip(step.why);
    }
}

std::optional<TypedDelay> askCameraDelay(QWidget* parent, const QString& camera, const QString& settings, const std::optional<CameraDelay>& present)
{
    QDialog dialog(parent);
    dialog.setObjectName("cameraDelayDialog");
    dialog.setWindowTitle("Delay of the camera");
    auto* form = new QFormLayout(&dialog);
    auto* about = new QLabel(QString("From the end of an exposure to the time that the frame gets, for %1. Measure it with a light that blinks at a known time, "
        "with the settings of the recording.").arg(camera.toHtmlEscaped()));
    about->setWordWrap(true);
    form->addRow(about);
    const auto number = [&](const char* name, double least, double value, const QString& help) {
        auto* box = new QDoubleSpinBox;
        box->setObjectName(name);
        box->setDecimals(1);
        box->setRange(least, 5000);
        box->setValue(value);
        box->setSuffix(" ms");
        box->setToolTip(help);
        return box;
    };
    auto* ms = number("delayMs", -5000, present ? present->ms : 0, "Positive when the frame gets its time after the end of the exposure, which is the usual case.");
    auto* uncertainty = number("delayUncertainty", 0, present ? present->uncertaintyMs : 0, "How far the measurements were apart.");
    auto* where = new QLineEdit(present ? present->where : QString());
    where->setObjectName("delayWhere");
    where->setPlaceholderText("the middle of the sensor");
    where->setToolTip("On most cameras each row begins a little later than the one above it.");
    form->addRow("Delay", ms);
    form->addRow("Uncertain by", uncertainty);
    form->addRow("Measured at", where);
    auto* with = new QLabel("Saved with the present settings: " + settings);
    with->setTextFormat(Qt::PlainText);
    with->setWordWrap(true);
    form->addRow(with);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    auto* forget = buttons->addButton("Forget it", QDialogButtonBox::ResetRole);
    forget->setObjectName("delayForget");
    forget->setEnabled(present.has_value());
    form->addRow(buttons);
    bool cleared = false;
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QObject::connect(forget, &QPushButton::clicked, &dialog, [&] { cleared = true; dialog.accept(); });
    installControlHelp(&dialog);
    if (dialog.exec() != QDialog::Accepted) return {};
    if (cleared) return TypedDelay{};
    return TypedDelay{CameraDelay{ms->value(), uncertainty->value(), where->text().trimmed(), settings, QDate::currentDate().toString(Qt::ISODate)}};
}
