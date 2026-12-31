#pragma once

#include "core/known_star.h"
#include "sky/plate_solve.h"
#include "sky/star_catalogue.h"

#include <QtCore/QByteArray>
#include <QtCore/QHash>
#include <QtCore/QString>
#include <QtCore/QUrl>

#include <chrono>

// Feature-144: from the name of a star in a prediction to its place. This file knows the
// names, the questions to the star catalogues and their answers. It asks nobody itself:
// that is the job of ui/star_lookup_client. A question holds the name or the place of the
// star and nothing else.

// What the observer wrote.
struct StarName
{
    enum class Kind
    {
        Coordinates,
        Ucac4,  // SIMBAD does not know these numbers, VizieR does.
        Tycho,
        Gaia,
        Other   // HIP, HD and others, and proper names: SIMBAD knows them.
    };
    Kind kind{Kind::Other};
    QString text;          // In the way that the catalogues write it.
    StarPosition place{};  // Of Coordinates.
};
// Empty when it can be neither a name nor coordinates.
[[nodiscard]] std::optional<StarName> readStarName(const QString& written);
// "23 15 48.2 -14 01 07.7", "23:15:48.2 -14:01:07.7", "23h15m48.2s -14°01'07.7"" or degrees: "348.951 -14.019".
[[nodiscard]] std::optional<StarPosition> readCoordinates(const QString& written);
[[nodiscard]] QString coordinatesText(StarPosition place);

// The same question to one of several copies of a catalogue.
struct StarQuestion
{
    QString who;      // "SIMBAD in South Africa"
    QUrl url;
    QByteArray form;  // To be sent as a form. Empty: a plain request.
};
// In the order in which SpacePixels asks them. Empty for coordinates.
[[nodiscard]] std::vector<StarQuestion> nameQuestions(const StarName& name);
// A second catalogue for names that the first does not know. Often empty.
[[nodiscard]] std::vector<StarQuestion> secondNameQuestions(const StarName& name);
// The stars of Gaia DR3 within 20 arcseconds.
[[nodiscard]] std::vector<StarQuestion> gaiaQuestions(StarPosition place);

using StarRow = QHash<QString, QString>;
// The rows of an answer, with the columns' names in small letters. Empty when it is not a
// table at all, such as an error page: then another copy should be asked.
[[nodiscard]] std::optional<std::vector<StarRow>> readStarTable(const QByteArray& answer);
// The star of a name question. Empty when the catalogue does not know the name.
[[nodiscard]] std::optional<KnownStar> namedStar(const StarName& name, const std::vector<StarRow>& rows);
// Takes over the place, motion and brightness from Gaia when one of its stars is the
// expected one, and notes the neighbours that are bright enough to matter.
[[nodiscard]] KnownStar withGaia(KnownStar star, const std::vector<StarRow>& rows);
// The same from the star database of ASTAP on this computer, which was made from Gaia DR3
// but has no names and no motions: for an evening when no copy of Gaia answers. Its
// magnitudes are the blue ones, for most stars some tenths fainter than Gaia's own.
[[nodiscard]] KnownStar withDatabase(KnownStar star, const std::vector<CatalogueStar>& around);

// Where the star is at that time, with its own motion.
[[nodiscard]] StarPosition placeOf(const KnownStar& star, std::chrono::system_clock::time_point utc);
[[nodiscard]] double yearOf(std::chrono::system_clock::time_point utc);
// On the sky, in arcseconds.
[[nodiscard]] double arcsecBetween(StarPosition a, StarPosition b);
[[nodiscard]] SkyVector vectorTo(StarPosition place);
[[nodiscard]] StarPosition placeOf(const SkyVector& direction);
