#pragma once

#include <QtCore/QJsonArray>
#include <QtCore/QJsonObject>
#include <QtCore/QRect>
#include <QtCore/QString>
#include <QtCore/QStringList>

#include <cmath>
#include <functional>
#include <map>
#include <optional>

// Feature-119: small helpers shared by the files of LiveAgent.

// Why a command was not carried out. Thrown by a command, answered as "problem".
struct Refusal
{
    QString why;
};

// The words after a live command: "--name value" for the names in values, "--name"
// for those in flags, and the rest. Anything else that starts with "--" is refused.
class LiveOptions
{
public:
    LiveOptions(const QStringList& args, const QStringList& values, const QStringList& flags = {})
    {
        for (qsizetype i = 0; i < args.size(); ++i)
        {
            const QString& arg = args[i];
            if (!arg.startsWith("--")) { rest << arg; continue; }
            if (flags.contains(arg)) { given_[arg] = {}; continue; }
            if (!values.contains(arg))
                throw Refusal{"Unknown option " + arg + ". Known here: " + (values + flags).join(", ") + "."};
            if (i + 1 >= args.size()) throw Refusal{arg + " needs a value."};
            given_[arg] = args[++i];
        }
    }
    [[nodiscard]] bool has(const QString& name) const { return given_.contains(name); }
    [[nodiscard]] std::optional<QString> text(const QString& name) const
    {
        const auto found = given_.find(name);
        return found == given_.end() ? std::nullopt : std::optional(found->second);
    }
    [[nodiscard]] std::optional<double> number(const QString& name, double low, double high) const
    {
        const auto value = text(name);
        if (!value) return std::nullopt;
        bool ok = false;
        const double number = value->toDouble(&ok);
        if (!ok || !std::isfinite(number) || number < low || number > high)
            throw Refusal{QString("%1 must be between %2 and %3.").arg(name).arg(low, 0, 'g', 8).arg(high, 0, 'g', 8)};
        return number;
    }

    QStringList rest;

private:
    std::map<QString, QString> given_;
};

// "X,Y,W,H" in frame pixels, which must lie inside a frame of this size.
[[nodiscard]] inline QRect liveBox(const QString& text, QSize frame)
{
    const QStringList parts = text.split(',');
    QList<int> values;
    for (const QString& part : parts)
    {
        bool ok = false;
        values << part.trimmed().toInt(&ok);
        if (!ok) values.clear();
        if (!ok) break;
    }
    if (values.size() != 4) throw Refusal{"An area is written X,Y,W,H in frame pixels, for example 200,300,120,80. This is not one: " + text};
    const QRect box(values[0], values[1], values[2], values[3]);
    if (box.isEmpty() || !QRect(QPoint(0, 0), frame).contains(box))
        throw Refusal{QString("The area %1 is not inside the frame of %2 x %3 pixels.").arg(text).arg(frame.width()).arg(frame.height())};
    return box;
}

[[nodiscard]] inline QJsonArray liveBoxJson(const QRect& box) { return {box.x(), box.y(), box.width(), box.height()}; }
[[nodiscard]] inline double liveRound(double value, int decimals)
{
    const double scale = std::pow(10, decimals);
    return std::round(value * scale) / scale;
}
[[nodiscard]] inline double livePercent(double share) { return liveRound(100 * share, 2); }

using LivePoll = std::function<std::optional<QJsonObject>()>;
// Runs work on another thread; the poll gives its answer.
[[nodiscard]] LivePoll liveOnWorker(std::function<QJsonObject()> work);
// Runs first until it has an answer, then the poll that next makes from it.
[[nodiscard]] LivePoll liveChain(LivePoll first, std::function<LivePoll(QJsonObject)> next);
// An answer that is there already.
[[nodiscard]] inline LivePoll liveAnswer(QJsonObject answer) { return [answer] { return std::optional(answer); }; }
