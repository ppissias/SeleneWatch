#include "sky/star_lookup.h"

#include <QtCore/QRegularExpression>
#include <QtCore/QStringList>
#include <QtCore/QUrlQuery>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace {

constexpr double kDegree = std::numbers::pi / 180;
constexpr double kGaiaYear = 2016;
constexpr double kDatabaseYear = 2025; // Of ASTAP's D50.
constexpr double kNeighbourArcsec = 20;
// Fainter than the star by more than this, a neighbour adds less than 3% to its light.
constexpr double kNeighbourMagnitudes = 4;
// The Gaia star has to stand this close to the expected place.
constexpr double kSameStarArcsec = 3;
// And be about as bright. Very red stars look up to 3 magnitudes different in V and in Gaia's G.
// The brightest stars are missing in Gaia, and a faint one beside them must not take their name.
constexpr double kSameStarMagnitudes = 4;

QString collapsed(const QString& text) { return text.simplified().replace(QChar(0x2212), '-'); }

// As ADQL wants a text.
QString quoted(QString text) { return "'" + text.replace('\'', "''") + "'"; }

StarQuestion tableQuestion(const QString& who, const QString& address, const QString& adql)
{
    // A plus sign in a form means a space, so it is written as a number.
    QByteArray form = "REQUEST=doQuery&LANG=ADQL&FORMAT=csv&QUERY=" + QUrl::toPercentEncoding(adql);
    return {who, QUrl(address), form};
}

// VizieR writes a table with tabs when it is asked at this address.
StarQuestion vizierQuestion(const char* country, const char* host, const std::vector<std::pair<QString, QString>>& items)
{
    QByteArray query;
    for (const auto& [key, value] : items)
        query += (query.isEmpty() ? "" : "&") + QUrl::toPercentEncoding(key) + "=" + QUrl::toPercentEncoding(value);
    QUrl url(QString("https://%1/viz-bin/asu-tsv").arg(host));
    url.setQuery(QString::fromLatin1(query), QUrl::StrictMode);
    return {QString("VizieR in ") + country, url, {}};
}

std::vector<StarQuestion> vizierQuestions(const std::vector<std::pair<QString, QString>>& items)
{
    return {vizierQuestion("France", "vizier.cds.unistra.fr", items),
        vizierQuestion("the USA", "vizier.cfa.harvard.edu", items),
        vizierQuestion("South Africa", "vizier.idia.ac.za", items)};
}

std::optional<double> number(const StarRow& row, std::initializer_list<const char*> names)
{
    for (const char* name : names)
        if (const auto found = row.constFind(name); found != row.constEnd())
        {
            bool ok = false;
            const double value = found->trimmed().toDouble(&ok);
            if (ok && std::isfinite(value)) return value;
        }
    return {};
}

std::optional<StarPosition> placeIn(const StarRow& row)
{
    const auto ra = number(row, {"ra", "ra_icrs", "raj2000", "ramdeg"}), dec = number(row, {"dec", "de_icrs", "dej2000", "demdeg"});
    if (!ra || !dec) return {};
    return StarPosition{*ra, *dec};
}

StarPosition moved(StarPosition place, double motionRa, double motionDec, double years)
{
    const double dec = place.decDeg + years * motionDec / 3.6e6;
    const double ra = place.raDeg + years * motionRa / 3.6e6 / std::max(1e-6, std::cos(place.decDeg * kDegree));
    return {std::fmod(ra + 360, 360), std::clamp(dec, -90.0, 90.0)};
}

QStringList fields(const QString& line, QChar separator)
{
    if (separator == '\t') return line.split('\t');
    QStringList out;
    QString field;
    bool inside = false;
    for (const QChar c : line)
    {
        if (c == '"') inside = !inside;
        else if (c == separator && !inside) { out << field; field.clear(); }
        else field += c;
    }
    return out << field;
}

} // namespace

std::optional<StarPosition> readCoordinates(const QString& written)
{
    QString text = collapsed(written);
    text.remove(QRegularExpression("^J2000\\s+|\\s+J2000$", QRegularExpression::CaseInsensitiveOption));
    // Units directly after a number, and the usual separators.
    text.replace(QRegularExpression("(?<=[0-9.])\\s*(?:[hmsd:°\"′″]|'+)(?![a-zA-Z])", QRegularExpression::CaseInsensitiveOption), " ");
    text.replace(QRegularExpression("[,;]"), " ");
    text.replace(QRegularExpression("([+-])\\s+(?=[0-9])"), "\\1");
    const QStringList parts = text.simplified().split(' ');
    static const QRegularExpression plain("^[+-]?[0-9]+(?:\\.[0-9]*)?$");
    if (!std::ranges::all_of(parts, [](const QString& part) { return plain.match(part).hasMatch(); })) return {};
    const auto half = parts.size() / 2;
    if (parts.size() == 2)
    {
        if (!text.contains('.')) return {}; // Two whole numbers are too vague.
    }
    else if (parts.size() != 4 && parts.size() != 6) return {};
    const auto value = [&](qsizetype from) -> std::optional<double> {
        double sum = 0, share = 1;
        for (qsizetype i = from; i < from + half; ++i, share *= 60)
        {
            const double v = std::abs(parts[i].toDouble());
            if ((i > from && (v >= 60 || parts[i][0] == '-' || parts[i][0] == '+')) || (i + 1 < from + half && parts[i].contains('.'))) return {};
            sum += v / share;
        }
        return parts[from].startsWith('-') ? -sum : sum;
    };
    auto ra = value(0);
    const auto dec = value(half);
    if (!ra || !dec) return {};
    if (half > 1) *ra *= 15; // Hours.
    if (*ra < 0 || *ra >= 360 || std::abs(*dec) > 90) return {};
    return StarPosition{*ra, *dec};
}

QString coordinatesText(StarPosition place)
{
    const auto parts = [](double value, int digits) {
        const double scale = std::pow(10, digits);
        const auto units = std::llround(std::abs(value) * 3600 * scale);
        const auto perMinute = std::llround(60 * scale);
        const auto seconds = units % perMinute, minutes = units / perMinute;
        return std::tuple{minutes / 60, minutes % 60, seconds / scale};
    };
    auto [h, m, s] = parts(place.raDeg / 15, 2);
    const auto [d, am, as] = parts(place.decDeg, 1);
    return QString("%1h %2m %3s  %4%5° %6′ %7″").arg(h % 24, 2, 10, QChar('0')).arg(m, 2, 10, QChar('0')).arg(s, 5, 'f', 2, QChar('0'))
        .arg(place.decDeg < 0 ? "−" : "+").arg(d, 2, 10, QChar('0')).arg(am, 2, 10, QChar('0')).arg(as, 4, 'f', 1, QChar('0'));
}

std::optional<StarName> readStarName(const QString& written)
{
    using Kind = StarName::Kind;
    const QString text = collapsed(written);
    if (text.isEmpty()) return {};
    if (const auto place = readCoordinates(text)) return StarName{Kind::Coordinates, coordinatesText(*place), *place};
    const auto match = [&](const char* pattern) {
        return QRegularExpression(QString("^(?:%1)$").arg(pattern), QRegularExpression::CaseInsensitiveOption).match(text);
    };
    if (const auto m = match("(?:UCAC ?-?4|4UC?) ?-?([0-9]{1,3})-([0-9]{1,6})"); m.hasMatch())
        return StarName{Kind::Ucac4, QString("UCAC4 %1-%2").arg(m.captured(1), 3, '0').arg(m.captured(2), 6, '0')};
    if (const auto m = match("(?:TYC ?)?([0-9]{1,4})-([0-9]{1,5})-([1-3])"); m.hasMatch())
        return StarName{Kind::Tycho, QString("TYC %1-%2-%3").arg(m.captured(1).toInt()).arg(m.captured(2).toInt()).arg(m.captured(3))};
    if (const auto m = match("(?:Gaia ?)?(?:E?DR3 ?)?([0-9]{13,19})"); m.hasMatch())
        return StarName{Kind::Gaia, "Gaia DR3 " + m.captured(1)};
    if (const auto m = match("(HIP|HD|HR|SAO) ?([0-9]{1,6})"); m.hasMatch())
        return StarName{Kind::Other, m.captured(1).toUpper() + ' ' + m.captured(2)};
    if (!text.contains(QRegularExpression("[A-Za-z]{2}")) || text.size() > 60) return {};
    return StarName{Kind::Other, text};
}

std::vector<StarQuestion> nameQuestions(const StarName& name)
{
    using Kind = StarName::Kind;
    const QString number = name.text.section(' ', -1);
    if (name.kind == Kind::Coordinates) return {};
    if (name.kind == Kind::Ucac4)
        return vizierQuestions({{"-source", "I/322A/out"}, {"UCAC4", number}, {"-out", "UCAC4,RAJ2000,DEJ2000,pmRA,pmDE,f.mag"}});
    if (name.kind == Kind::Gaia)
    {
        const QString adql = "SELECT source_id, ra, dec, pmra, pmdec, phot_g_mean_mag FROM gaiadr3.gaia_source WHERE source_id = " + number;
        const auto vizier = vizierQuestions({{"-source", "I/355/gaiadr3"}, {"Source", number}, {"-out", "Source,RA_ICRS,DE_ICRS,pmRA,pmDE,Gmag"}});
        return {vizier[0], tableQuestion("ESA", "https://gea.esac.esa.int/tap-server/tap/sync", adql),
            tableQuestion("the University of Heidelberg", "https://gaia.ari.uni-heidelberg.de/dr3_tap/sync", adql), vizier[1], vizier[2]};
    }
    // SIMBAD takes a name only as it writes it: a proper name as "NAME Betelgeuse", one of Bayer's as "* alf Ori".
    QStringList spellings{name.text};
    if (!name.text.contains(QRegularExpression("[0-9]")))
    {
        QStringList words = name.text.toLower().split(' ');
        for (QString& word : words) word[0] = word[0].toUpper();
        spellings << "NAME " + name.text << "NAME " + words.join(' ') << "* " + name.text;
        words = name.text.toLower().split(' ');
        words.last()[0] = words.last()[0].toUpper();
        spellings << "* " + words.join(' ');
        spellings.removeDuplicates();
    }
    for (QString& spelling : spellings) spelling = quoted(spelling);
    const QString adql = "SELECT DISTINCT b.main_id, b.ra, b.dec, b.pmra, b.pmdec, f.G, f.V FROM basic AS b "
        "JOIN ident AS i ON i.oidref = b.oid LEFT JOIN allfluxes AS f ON f.oidref = b.oid WHERE i.id IN ("
        + spellings.join(", ") + ")";
    return {tableQuestion("SIMBAD in South Africa", "https://simbad.idia.ac.za/simbad/sim-tap/sync", adql),
        tableQuestion("SIMBAD in the USA", "https://simbad.cfa.harvard.edu/simbad/sim-tap/sync", adql),
        tableQuestion("SIMBAD in France", "https://simbad.cds.unistra.fr/simbad/sim-tap/sync", adql)};
}

std::vector<StarQuestion> secondNameQuestions(const StarName& name)
{
    if (name.kind != StarName::Kind::Tycho) return {};
    const QStringList parts = name.text.section(' ', -1).split('-');
    return vizierQuestions({{"-source", "I/259/tyc2"}, {"TYC1", parts[0]}, {"TYC2", parts[1]}, {"TYC3", parts[2]},
        {"-out", "RAmdeg,DEmdeg,pmRA,pmDE,VTmag"}});
}

std::vector<StarQuestion> gaiaQuestions(StarPosition place)
{
    const QString ra = QString::number(place.raDeg, 'f', 7), dec = QString::number(place.decDeg, 'f', 7);
    const QString adql = QString("SELECT TOP 200 source_id, ra, dec, pmra, pmdec, phot_g_mean_mag FROM gaiadr3.gaia_source "
        "WHERE 1 = CONTAINS(POINT('ICRS', ra, dec), CIRCLE('ICRS', %1, %2, %3)) ORDER BY phot_g_mean_mag")
        .arg(ra, dec).arg(kNeighbourArcsec / 3600, 0, 'f', 8);
    const auto vizier = vizierQuestions({{"-source", "I/355/gaiadr3"}, {"-c", ra + ' ' + (place.decDeg < 0 ? "" : "+") + dec},
        {"-c.rs", QString::number(kNeighbourArcsec)}, {"-sort", "Gmag"}, {"-out.max", "200"}, {"-out", "Source,RA_ICRS,DE_ICRS,pmRA,pmDE,Gmag"}});
    return {vizier[0], tableQuestion("ESA", "https://gea.esac.esa.int/tap-server/tap/sync", adql),
        tableQuestion("the University of Heidelberg", "https://gaia.ari.uni-heidelberg.de/dr3_tap/sync", adql), vizier[1], vizier[2]};
}

std::optional<std::vector<StarRow>> readStarTable(const QByteArray& answer)
{
    const QString text = QString::fromUtf8(answer);
    QStringList lines;
    for (const QString& line : text.split(QRegularExpression("\\r?\\n")))
        if (!line.trimmed().isEmpty() && !line.startsWith('#')) lines << line;
    // VizieR answers with its comments alone when there is no such star.
    if (lines.isEmpty()) return text.contains("VizieR") && !text.contains("#***") ? std::optional(std::vector<StarRow>{}) : std::nullopt;
    const QChar separator = lines.front().contains('\t') ? '\t' : ',';
    QStringList names = fields(lines.front(), separator);
    for (QString& name : names) name = name.trimmed().toLower();
    if (lines.front().trimmed().startsWith('<') || !names.indexOf(QRegularExpression("^(ra|ra_icrs|raj2000|ramdeg)$")) < 0) return {};
    std::vector<StarRow> rows;
    // VizieR has two more lines above the first star: the units and a line of dashes.
    qsizetype first = 1;
    for (qsizetype i = 1; i < std::min<qsizetype>(lines.size(), 4); ++i)
        if (lines[i].startsWith("---")) first = i + 1;
    for (qsizetype i = first; i < lines.size(); ++i)
    {
        const QStringList values = fields(lines[i], separator);
        StarRow row;
        for (qsizetype k = 0; k < std::min(names.size(), values.size()); ++k) row[names[k]] = values[k].trimmed();
        rows.push_back(std::move(row));
    }
    return rows;
}

std::optional<KnownStar> namedStar(const StarName& name, const std::vector<StarRow>& rows)
{
    for (const StarRow& row : rows)
    {
        const auto place = placeIn(row);
        if (!place) continue;
        KnownStar star;
        star.name = name.text.toStdString();
        star.raDeg = place->raDeg;
        star.decDeg = place->decDeg;
        star.year = name.kind == StarName::Kind::Gaia ? kGaiaYear : 2000;
        star.motionRa = number(row, {"pmra"}).value_or(0);
        star.motionDec = number(row, {"pmdec", "pmde"}).value_or(0);
        star.magnitude = number(row, {"phot_g_mean_mag", "gmag", "g", "v", "f.mag", "vtmag"});
        star.catalogue = row.contains("main_id") ? row["main_id"].simplified().toStdString() : star.name;
        return star;
    }
    return {};
}

namespace {

// One star near the expected place.
struct Candidate
{
    StarPosition place;
    double magnitude;
    std::optional<double> motionRa, motionDec;
    QString id;
};

// Looks for the star among the candidates, whose places hold for that year, and notes its
// neighbours. The index of the star, or empty.
std::optional<size_t> findAmong(KnownStar& star, const std::vector<Candidate>& candidates, double year)
{
    const StarPosition expected = moved({star.raDeg, star.decDeg}, star.motionRa, star.motionDec, year - star.year);
    std::optional<size_t> best;
    double least = 0;
    for (size_t i = 0; i < candidates.size(); ++i)
    {
        const double distance = arcsecBetween(candidates[i].place, expected), magnitude = candidates[i].magnitude;
        if (distance > kSameStarArcsec || std::abs(magnitude - star.magnitude.value_or(magnitude)) > kSameStarMagnitudes) continue;
        const double unlikely = distance + (star.magnitude ? std::abs(magnitude - *star.magnitude) : magnitude / 5);
        if (best && unlikely >= least) continue;
        best = i;
        least = unlikely;
    }
    const StarPosition middle = best ? candidates[*best].place : expected;
    const double faintest = (best ? candidates[*best].magnitude : star.magnitude.value_or(20)) + kNeighbourMagnitudes;
    star.neighbours.emplace();
    for (size_t i = 0; i < candidates.size(); ++i)
        if (const double distance = arcsecBetween(candidates[i].place, middle);
            i != best && distance <= kNeighbourArcsec && candidates[i].magnitude < faintest)
            star.neighbours->push_back({distance, candidates[i].magnitude});
    std::ranges::sort(*star.neighbours, {}, &KnownStar::Neighbour::arcsec);
    return best;
}

} // namespace

KnownStar withGaia(KnownStar star, const std::vector<StarRow>& rows)
{
    std::vector<Candidate> candidates;
    for (const StarRow& row : rows)
        if (const auto place = placeIn(row))
            candidates.push_back({*place, number(row, {"phot_g_mean_mag", "gmag"}).value_or(21), number(row, {"pmra"}),
                number(row, {"pmdec", "pmde"}), row.contains("source_id") ? row.value("source_id") : row.value("source")});
    if (const auto found = findAmong(star, candidates, kGaiaYear))
    {
        const Candidate& same = candidates[*found];
        star.raDeg = same.place.raDeg;
        star.decDeg = same.place.decDeg;
        star.year = kGaiaYear;
        star.motionRa = same.motionRa.value_or(star.motionRa);
        star.motionDec = same.motionDec.value_or(star.motionDec);
        star.magnitude = same.magnitude;
        star.catalogue = ("Gaia DR3 " + same.id).toStdString();
    }
    return star;
}

KnownStar withDatabase(KnownStar star, const std::vector<CatalogueStar>& around)
{
    std::vector<Candidate> candidates;
    for (const CatalogueStar& near : around)
        if (const StarPosition place = placeOf(near.direction); arcsecBetween(place, {star.raDeg, star.decDeg}) < 300)
            candidates.push_back({place, near.magnitude, {}, {}, {}});
    if (const auto found = findAmong(star, candidates, kDatabaseYear))
    {
        // A catalogue that knows the name has the better place, with its motion.
        if (star.catalogue.empty())
        {
            star.raDeg = candidates[*found].place.raDeg;
            star.decDeg = candidates[*found].place.decDeg;
            star.year = kDatabaseYear;
        }
        if (!star.magnitude) star.magnitude = candidates[*found].magnitude;
    }
    return star;
}

SkyVector vectorTo(StarPosition place)
{
    const double ra = place.raDeg * kDegree, dec = place.decDeg * kDegree;
    return {std::cos(dec) * std::cos(ra), std::cos(dec) * std::sin(ra), std::sin(dec)};
}

StarPosition placeOf(const SkyVector& v)
{
    return {std::fmod(std::atan2(v[1], v[0]) / kDegree + 360, 360), std::atan2(v[2], std::hypot(v[0], v[1])) / kDegree};
}

double yearOf(std::chrono::system_clock::time_point utc)
{
    return 2000 + std::chrono::duration<double>(utc.time_since_epoch() - std::chrono::seconds{946'728'000}).count() / (365.25 * 86400);
}

StarPosition placeOf(const KnownStar& star, std::chrono::system_clock::time_point utc)
{
    return moved({star.raDeg, star.decDeg}, star.motionRa, star.motionDec, yearOf(utc) - star.year);
}

double arcsecBetween(StarPosition a, StarPosition b)
{
    // Exact also for very small distances.
    const double dDec = (b.decDeg - a.decDeg) * kDegree / 2, dRa = (b.raDeg - a.raDeg) * kDegree / 2;
    const double h = std::pow(std::sin(dDec), 2) + std::cos(a.decDeg * kDegree) * std::cos(b.decDeg * kDegree) * std::pow(std::sin(dRa), 2);
    return 2 * std::asin(std::min(1.0, std::sqrt(h))) / kDegree * 3600;
}
