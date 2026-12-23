#pragma once

#include "tests/watch_scenario_sky.h"

#include <QtCore/QString>
#include <QtCore/QStringList>

#include <optional>

// Feature-97: what a scenario's sky must lead to, and the comparison with what
// the group and every station wrote. Everything is read from the files of a
// finished run, so a run can also be examined again later.

struct PlannedFlash
{
    ScenarioFlash flash;
    QString tier; // What the group must make of it, in the server's words.
};

struct ScenarioPlan
{
    QList<ScenarioTelescope> telescopes;
    QList<PlannedFlash> flashes;

    // Empty when every outcome follows from the plan and none from chance.
    [[nodiscard]] QString problem() const;
    [[nodiscard]] bool save(const QString& folder) const;
    [[nodiscard]] static std::optional<ScenarioPlan> load(const QString& folder);
};

struct CheckedFact
{
    bool ok{false};
    QString station; // Empty for the group.
    QString flash;   // Empty when it is about the whole watch.
    QString what;
    QString found;   // Why it failed.
};

struct ScenarioResult
{
    QList<CheckedFact> facts;
    QStringList notValid; // The PC could not keep up. The facts then say nothing.

    [[nodiscard]] int failed() const;
    // result.html: a row for each flash, a column for each station.
    [[nodiscard]] bool savePage(const ScenarioPlan& plan, const QString& folder) const;
};

// secrets are texts that must not be in any file, such as the invite codes.
[[nodiscard]] ScenarioResult checkScenario(const ScenarioPlan& plan, const QString& folder, const QStringList& secrets);
