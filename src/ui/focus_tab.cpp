#include "ui/focus_tab.h"

#include "ui/widgets/theme.h"

#include <QtGui/QPainter>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QVBoxLayout>

#include <algorithm>

// The width of the star as a bar that gets shorter as the star gets sharper, and a line at the
// smallest width seen.
class FocusBar final : public QWidget
{
public:
    explicit FocusBar(QWidget* parent) : QWidget(parent) { setMinimumHeight(44); }
    void show(const FocusGuide::View& view)
    {
        view_ = view;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        const bool red = currentUiTheme() == UiTheme::NightRed;
        painter.fillRect(rect(), red ? QColor("#1a0505") : QColor("#151c27"));
        if (!view_.best && !view_.now) return;
        // Half of it for the widest star so far, at least 8 pixels in all, so that it does not
        // change its scale with every turn.
        const double scale = std::max(8.0, 1.25 * view_.widest);
        const auto at = [&](double width) { return static_cast<int>(std::lround((this->width() - 4) * std::min(1.0, width / scale))) + 2; };
        if (view_.now)
            painter.fillRect(QRect(2, 6, at(*view_.now) - 2, height() - 12), !view_.steady ? (red ? QColor("#5c1a1a") : QColor("#4b5b6d"))
                : red ? QColor("#cc2e2e") : QColor("#65d5bd"));
        if (view_.best)
            painter.fillRect(QRect(at(*view_.best) - 1, 0, 3, height()), red ? QColor("#ff9090") : QColor("#ffd166"));
    }

private:
    FocusGuide::View view_;
};

namespace {

struct Words
{
    QString advice, detail;
};

// live: a camera, whose exposure the observer can set.
Words wordsFor(const FocusGuide::View& view, bool live)
{
    using Say = FocusGuide::Say;
    // SeleneWatch has tried longer ones, or must not because the observer has set this one.
    const QString byHand = live && !view.canChangeExposure ? QStringLiteral(" A longer exposure, set by hand, can help too.") : QString();
    // It was bright enough before.
    const QString back = view.best ? QStringLiteral("Turn the lens back a little, or click a brighter star.") : QStringLiteral("Click a brighter star.");
    switch (view.say)
    {
    case Say::Nothing: return {"Point the camera at the sky", "Then press Find a star, or click a star in the preview that stands alone."};
    case Say::Searching: return {"Looking for a star…", "Do not touch the camera for a moment."};
    case Say::NoStar: return {"No star found", "Turn the lens until points of light appear, then try again. You can also click a star in the preview."};
    case Say::NoStarHere: return {"No star here", "Click the middle of a star in the preview."};
    case Say::NotAlone: return {"Another star is too close", "Click one that stands alone."};
    case Say::Wait: return {"Wait", "Let go of the lens. The readings do not agree yet."};
    case Say::TryATurn: return {"Try a small turn", "Turn the lens a little, let go and wait for the next words."};
    case Say::Sharper: return {"Sharper: go on", "Turn a little further in the same direction."};
    case Say::Wider: return {"Wider: turn back", "The star was smaller before."};
    case Say::CloseToBest: return {"Close to best seen", "Tighten the lens and check here again: tightening can turn it."};
    case Say::SettingExposure: return {"Setting the exposure…", "Do not turn the lens yet. After this the exposure stays."};
    case Say::TooFaint: return {"Too faint", back + byHand};
    case Say::VerySmall: return {"Very small", "A very sharp star or a hot pixel. If it does not change when you turn the lens, click another one."};
    case Say::Lost: return {"Star lost", "The camera moved too far, or the star got too faint. Click the same star again. Best seen stays."};
    }
    return {};
}

QString pixels(const std::optional<double>& width) { return width ? QString("%1 px").arg(*width, 0, 'f', 1) : QStringLiteral("–"); }
QString milliseconds(double seconds) { return QString("%1 ms").arg(1000 * seconds, 0, 'g', 3); }

QLabel* wrapped(QWidget* parent, const char* name)
{
    auto* label = new QLabel(parent);
    label->setObjectName(name);
    label->setWordWrap(true);
    label->setTextFormat(Qt::PlainText);
    return label;
}

} // namespace

FocusTab::FocusTab(QWidget* parent) : QWidget(parent)
{
    auto* column = new QVBoxLayout(this);
    auto* buttons = new QHBoxLayout;
    find_ = new QPushButton("Find a star", this);
    find_->setObjectName("focusFind");
    find_->setToolTip("Tries exposures of about 30, 100 and 200 ms at the present gain, and picks a star and the exposure that show it best. "
        "Your own exposure comes back when you leave this tab.");
    done_ = new QPushButton("Done", this);
    done_->setObjectName("focusDone");
    done_->setToolTip("Closes this window and sets your own exposure again.");
    buttons->addWidget(find_);
    buttons->addStretch();
    buttons->addWidget(done_);
    column->addLayout(buttons);

    advice_ = wrapped(this, "focusAdvice");
    QFont large = advice_->font();
    large.setPointSizeF(2.2 * large.pointSizeF());
    large.setBold(true);
    advice_->setFont(large);
    column->addWidget(advice_);
    detail_ = wrapped(this, "focusDetail");
    column->addWidget(detail_);

    bar_ = new FocusBar(this);
    bar_->setObjectName("focusBar");
    bar_->setToolTip("How wide the star is. A shorter bar is a sharper star. The line marks the smallest width seen.");
    column->addWidget(bar_);
    reading_ = wrapped(this, "focusReading");
    QFont numbers = reading_->font();
    numbers.setPointSizeF(1.5 * numbers.pointSizeF());
    reading_->setFont(numbers);
    column->addWidget(reading_);

    picture_ = new QLabel(this);
    picture_->setObjectName("focusPicture");
    picture_->setAlignment(Qt::AlignCenter);
    picture_->setToolTip("The star, enlarged. Its brightness is stretched for the screen.");
    column->addWidget(picture_);
    exposure_ = wrapped(this, "focusExposure");
    column->addWidget(exposure_);
    column->addStretch();
    connect(find_, &QPushButton::clicked, this, &FocusTab::findRequested);
    connect(done_, &QPushButton::clicked, this, &FocusTab::doneRequested);
    setState({});
}

void FocusTab::setState(const State& state)
{
    const FocusGuide::View& view = state.run.guide;
    const bool possible = state.problem.isEmpty();
    find_->setEnabled(possible && !state.cameraBusy && view.say != FocusGuide::Say::Searching);
    Words words = wordsFor(view, state.exposure > 0);
    if (!possible) words = {"Not now", state.problem};
    else if (!state.run.problem.isEmpty()) words = {"That did not work", state.run.problem};
    advice_->setText(words.advice);
    detail_->setText(words.detail);
    // Pale while it is not about the lens as it is now.
    advice_->setEnabled(possible && view.say != FocusGuide::Say::Wait && view.say != FocusGuide::Say::Searching && view.say != FocusGuide::Say::SettingExposure);

    const bool following = state.active && (view.now || view.best);
    bar_->setVisible(following);
    reading_->setVisible(following);
    picture_->setVisible(following && !state.run.picture.isNull());
    if (following)
    {
        bar_->show(view);
        reading_->setText(QString("Now %1   ·   Best seen %2").arg(pixels(view.now), pixels(view.best)));
        if (!state.run.picture.isNull())
        {
            constexpr int kZoom = 5;
            QImage star = state.run.picture.scaled(kZoom * state.run.picture.size());
            if (currentUiTheme() == UiTheme::NightRed)
            {
                star = star.convertToFormat(QImage::Format_RGB32);
                QPainter painter(&star);
                painter.setCompositionMode(QPainter::CompositionMode_Multiply);
                painter.fillRect(star.rect(), QColor("#ff3030"));
            }
            picture_->setPixmap(QPixmap::fromImage(star));
        }
    }
    QString exposure;
    if (possible && state.exposure > 0)
    {
        exposure = QString("Exposure %1.").arg(milliseconds(state.exposure));
        if (state.own) exposure += QString(" Yours, %1, comes back when you leave this tab.").arg(milliseconds(*state.own));
    }
    if (following && view.overexposed)
    {
        exposure += " The star is overexposed and looks wider than it is. Smaller is still sharper.";
        if (view.canChangeExposure) exposure += " For a finer comparison near the focus, press Find a star again.";
    }
    exposure_->setText(exposure.trimmed());
}
