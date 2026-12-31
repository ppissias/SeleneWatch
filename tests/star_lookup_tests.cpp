#include "settings/gaia_account.h"
#include "sky/star_lookup.h"
#include "ui/star_lookup_client.h"

#include <QtCore/QElapsedTimer>
#include <QtCore/QSettings>
#include <QtCore/QTemporaryDir>
#include <QtCore/QTimer>
#include <QtCore/QUrlQuery>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>
#include <QtTest/QSignalSpy>
#include <QtTest/QTest>

#include <algorithm>
#include <cstring>

// Feature-144: the names of stars, the questions to the catalogues and their answers. The
// answers here are copies of real ones, and no test asks the internet, except the last one
// when it is asked for.

namespace {

const QByteArray kSimbad = "main_id,ra,dec,pmra,pmdec,G,V\n\"HD  95735\",165.8341450816425,35.96988227279361,-580.057,-4776.589,6.551172,7.52\n";
const QByteArray kSimbadBright = "main_id,ra,dec,pmra,pmdec,G,V\n\"* alf Ori\",88.79293899077537,7.407063995272694,27.54,11.3,,0.42\n";
const QByteArray kSimbadUnknown = "main_id,ra,dec,pmra,pmdec,G,V\n";
const QByteArray kVizierUcac = "#\n#   VizieR Astronomical Server vizier.idia.ac.za\n#\n\nUCAC4\tRAJ2000\tDEJ2000\tpmRA\tpmDE\tf.mag\n"
    " \tdeg\tdeg\tmas/yr\tmas/yr\tmag\n----------\t-----------\t-----------\t-------\t-------\t------\n"
    "380-168166\t348.9507606\t-14.0188092\t   32.9\t   -0.3\t12.996\n\n";
const QByteArray kVizierUnknown = "#\n#   VizieR Astronomical Server vizier.idia.ac.za\n#INFO\tserver_software=VizieR/7.6.1\n";
const QByteArray kGaia = "source_id,ra,dec,pmra,pmdec,phot_g_mean_mag\n"
    "2411718557265043968,348.95090062648,-14.01880723166,32.298,-0.870,12.954286\n"
    "2411718557265043970,348.95200062648,-14.01880723166,1.0,1.0,16.1\n"
    "2411718557265043971,348.95190062648,-14.01880723166,,,17.5\n";

// Answers on the event loop, or never.
class Reply : public QNetworkReply
{
public:
    Reply(const QNetworkRequest& request, QByteArray body, int status, QObject* parent) : QNetworkReply(parent), body_(std::move(body))
    {
        setRequest(request);
        setUrl(request.url());
        setAttribute(QNetworkRequest::HttpStatusCodeAttribute, status);
        open(QIODevice::ReadOnly | QIODevice::Unbuffered);
        if (status) QTimer::singleShot(0, this, [this, status] {
            if (status != 200) setError(ContentNotFoundError, "simulated");
            finish();
        });
    }
    void abort() override
    {
        if (isFinished()) return;
        setError(OperationCanceledError, "aborted");
        finish();
    }
    qint64 bytesAvailable() const override { return body_.size() - at_ + QIODevice::bytesAvailable(); }

protected:
    qint64 readData(char* data, qint64 most) override
    {
        const qint64 count = std::min<qint64>(most, body_.size() - at_);
        if (count == 0) return -1;
        std::memcpy(data, body_.constData() + at_, static_cast<size_t>(count));
        at_ += count;
        return count;
    }

private:
    void finish()
    {
        if (isFinished()) return;
        setFinished(true);
        emit finished();
    }
    QByteArray body_;
    qint64 at_{0};
};

// The catalogues: for each part of an address its answer. Status 0 never answers.
class Network : public QNetworkAccessManager
{
public:
    struct Answer
    {
        QString address;
        int status{200};
        QByteArray body;
    };
    std::vector<Answer> answers;
    QStringList asked;
    QList<QByteArray> forms;
    QByteArray agent;

protected:
    QNetworkReply* createRequest(Operation, const QNetworkRequest& request, QIODevice* data) override
    {
        const QString address = request.url().toString(QUrl::FullyEncoded);
        asked << address;
        forms << (data ? data->readAll() : QByteArray());
        agent = request.rawHeader("User-Agent");
        for (const Answer& answer : answers)
            if (address.contains(answer.address)) return new Reply(request, answer.body, answer.status, this);
        return new Reply(request, {}, 404, this);
    }
};

std::chrono::system_clock::time_point newYear2016() { return std::chrono::sys_days{std::chrono::year{2016} / 1 / 1}; }

} // namespace

class StarLookupTest : public QObject
{
    Q_OBJECT

private slots:
    void namesAreUnderstood_data();
    void namesAreUnderstood();
    void coordinatesAreUnderstood_data();
    void coordinatesAreUnderstood();
    void answersAreRead();
    void gaiaGivesPlaceAndNeighbours();
    void aBrightStarKeepsItsName();
    void theDatabaseHelpsWithoutGaia();
    void aFastStarIsWhereItIsTonight();
    void theNextCopyIsAskedWhenOneIsSlow();
    void withoutAnAnswerTheReasonIsShown();
    void aNewQuestionEndsTheOldOne();
    void theGaiaAccountIsUsedForEsaOnly();
    void theRealCataloguesAnswer();
};

void StarLookupTest::namesAreUnderstood_data()
{
    QTest::addColumn<QString>("written");
    QTest::addColumn<QString>("name"); // Empty: no name.
    QTest::newRow("ucac") << "UCAC4 380-168166" << "UCAC4 380-168166";
    QTest::newRow("ucac short") << " 4UC 80-1681 " << "UCAC4 080-001681";
    QTest::newRow("tycho") << "TYC 0129-01873-1" << "TYC 129-1873-1";
    QTest::newRow("tycho number") << "129-1873-1" << "TYC 129-1873-1";
    QTest::newRow("hip") << "hip54035" << "HIP 54035";
    QTest::newRow("gaia") << "Gaia DR3 2411718557265043968" << "Gaia DR3 2411718557265043968";
    QTest::newRow("gaia number") << "2411718557265043968" << "Gaia DR3 2411718557265043968";
    QTest::newRow("proper") << "betelgeuse" << "betelgeuse";
    QTest::newRow("bayer") << "alf Ori" << "alf Ori";
    QTest::newRow("nothing") << "  " << "";
    QTest::newRow("a number") << "12345" << "";
}

void StarLookupTest::namesAreUnderstood()
{
    QFETCH(QString, written);
    QFETCH(QString, name);
    const auto read = readStarName(written);
    QCOMPARE(read.has_value(), !name.isEmpty());
    if (!read) return;
    QCOMPARE(read->text, name);
    const auto questions = nameQuestions(*read);
    QVERIFY(questions.size() >= 3);
    for (const auto& question : questions) QVERIFY(question.url.isValid() && question.url.scheme() == "https" && !question.who.isEmpty());
}

void StarLookupTest::coordinatesAreUnderstood_data()
{
    QTest::addColumn<QString>("written");
    QTest::addColumn<bool>("valid");
    QTest::newRow("spaces") << "23 15 48.18 -14 01 07.7" << true;
    QTest::newRow("colons") << "23:15:48.18 -14:01:07.7" << true;
    QTest::newRow("units") << "23h 15m 48.18s, -14° 01' 07.7\"" << true;
    QTest::newRow("typographic") << QString::fromUtf8("23h 15m 48.18s  −14° 01′ 07.7″") << true;
    QTest::newRow("J2000") << "J2000 23 15 48.18 -14 01 07.7" << true;
    QTest::newRow("minutes") << "23 15.803 -14 01.128" << true;
    QTest::newRow("degrees") << "348.95075 -14.01881" << true;
    QTest::newRow("half") << "23 15 48.18" << false;
    QTest::newRow("too far north") << "23 15 48.18 +94 01 07.7" << false;
    QTest::newRow("too many minutes") << "23 65 48.18 -14 01 07.7" << false;
    QTest::newRow("two whole numbers") << "380 168166" << false;
}

void StarLookupTest::coordinatesAreUnderstood()
{
    QFETCH(QString, written);
    QFETCH(bool, valid);
    const auto place = readCoordinates(written);
    QCOMPARE(place.has_value(), valid);
    if (!valid) return;
    QVERIFY2(arcsecBetween(*place, {348.95075, -14.01881}) < 1, qPrintable(coordinatesText(*place)));
    // What is written can be read again. A declination just south of the equator keeps its sign.
    const auto again = readCoordinates(coordinatesText(*place));
    QVERIFY(again && arcsecBetween(*place, *again) < 0.2);
    QVERIFY(readCoordinates("12 00 00 -00 30 00")->decDeg == -0.5);
    QCOMPARE(coordinatesText({359.99999999, 0}), QString::fromUtf8("00h 00m 00.00s  +00° 00′ 00.0″"));
}

void StarLookupTest::answersAreRead()
{
    const auto simbad = readStarTable(kSimbad);
    QVERIFY(simbad && simbad->size() == 1);
    const auto star = namedStar(*readStarName("HIP 54035"), *simbad);
    QVERIFY(star);
    QCOMPARE(star->name, std::string("HIP 54035"));
    QCOMPARE(star->catalogue, std::string("HD 95735"));
    QCOMPARE(*star->magnitude, 6.551172); // Gaia's comes first.
    QCOMPARE(star->motionDec, -4776.589);

    const auto ucac = readStarTable(kVizierUcac);
    QVERIFY(ucac && ucac->size() == 1);
    const auto faint = namedStar(*readStarName("UCAC4 380-168166"), *ucac);
    QVERIFY(faint);
    QCOMPARE(faint->raDeg, 348.9507606);
    QCOMPARE(*faint->magnitude, 12.996);

    // An unknown name is an answer. An error page is none.
    QVERIFY(readStarTable(kSimbadUnknown) && readStarTable(kSimbadUnknown)->empty());
    QVERIFY(readStarTable(kVizierUnknown) && readStarTable(kVizierUnknown)->empty());
    QVERIFY(!readStarTable("<html><body>404</body></html>"));
    QVERIFY(!readStarTable("<?xml version=\"1.0\"?>\n<VOTABLE><INFO name=\"QUERY_STATUS\" value=\"ERROR\">no</INFO></VOTABLE>"));
    QVERIFY(!readStarTable(""));
}

void StarLookupTest::gaiaGivesPlaceAndNeighbours()
{
    const auto star = withGaia(*namedStar(*readStarName("UCAC4 380-168166"), *readStarTable(kVizierUcac)), *readStarTable(kGaia));
    QCOMPARE(star.name, std::string("UCAC4 380-168166"));
    QCOMPARE(star.catalogue, std::string("Gaia DR3 2411718557265043968"));
    QCOMPARE(star.year, 2016.0);
    QCOMPARE(star.raDeg, 348.95090062648);
    QCOMPARE(*star.magnitude, 12.954286);
    // The one of magnitude 17.5 adds only 1.5% and is left out.
    QCOMPARE(star.neighbours->size(), size_t{1});
    QVERIFY(std::abs(star.neighbours->front().arcsec - 3.842) < 0.01);

    // Nothing at that place: the star of the first catalogue stays as it is.
    KnownStar other = *namedStar(*readStarName("HIP 54035"), *readStarTable(kSimbad));
    QCOMPARE(withGaia(other, *readStarTable(kGaia)).catalogue, other.catalogue);
}

void StarLookupTest::aBrightStarKeepsItsName()
{
    // Gaia does not have the brightest stars, but faint ones close to them.
    const auto star = *namedStar(*readStarName("Betelgeuse"), *readStarTable(kSimbadBright));
    QCOMPARE(*star.magnitude, 0.42);
    const QByteArray beside = "source_id,ra,dec,pmra,pmdec,phot_g_mean_mag\n1,88.7931,7.4072,0,0,14.5\n";
    const auto after = withGaia(star, *readStarTable(beside));
    QCOMPARE(after.catalogue, std::string("* alf Ori"));
    QVERIFY(after.neighbours && after.neighbours->empty());
}

void StarLookupTest::theDatabaseHelpsWithoutGaia()
{
    const std::vector<CatalogueStar> around{{vectorTo({348.95098366, -14.01880940}), 12.9}, {vectorTo({348.9521, -14.0188}), 14.0},
        {vectorTo({348.95, -14.10}), 8}};
    const auto star = withDatabase(*namedStar(*readStarName("UCAC4 380-168166"), *readStarTable(kVizierUcac)), around);
    QCOMPARE(star.raDeg, 348.9507606); // Its own catalogue has the motion.
    QCOMPARE(*star.magnitude, 12.996);
    QCOMPARE(star.neighbours->size(), size_t{1}); // The bright one is five minutes away.
    KnownStar typed;
    typed.raDeg = 348.9508;
    typed.decDeg = -14.0189;
    typed = withDatabase(typed, around);
    QVERIFY(typed.magnitude == 12.9 && std::abs(typed.raDeg - 348.95098366) < 1e-9 && typed.year == 2025);

    // Only when the real database is there: the look-up without any internet.
    const std::filesystem::path astap = "C:/Program Files/astap";
    if (!std::filesystem::exists(astap / "d50_0101.1476")) return;
    Network network;
    StarLookupClient client(nullptr, &network);
    client.setDatabase(astap);
    QSignalSpy found(&client, &StarLookupClient::found);
    client.lookUp("23 15 48.18 -14 01 07.7");
    QTRY_COMPARE_WITH_TIMEOUT(found.size(), 1, 5000);
    const auto real = found.front().front().value<KnownStar>();
    QVERIFY(real.magnitude && std::abs(*real.magnitude - 13.4) < 0.11 && real.neighbours && real.neighbours->empty());
    QVERIFY(found.front()[1].toString().contains("star database of ASTAP"));
}

void StarLookupTest::aFastStarIsWhereItIsTonight()
{
    // Lalande 21185 moves 4.8 arcseconds a year. Gaia DR3 has it at 165.83095967, +35.94865303 in 2016.
    const auto star = *namedStar(*readStarName("HIP 54035"), *readStarTable(kSimbad));
    QVERIFY2(arcsecBetween(placeOf(star, newYear2016()), {165.83095967, 35.94865303}) < 0.3,
        qPrintable(QString::number(arcsecBetween(placeOf(star, newYear2016()), {165.83095967, 35.94865303}))));
    QVERIFY(arcsecBetween(placeOf(star, newYear2016() + std::chrono::days{3653}), placeOf(star, newYear2016())) > 48);
    QVERIFY(std::abs(yearOf(newYear2016()) - 2016) < 0.002);
}

void StarLookupTest::theNextCopyIsAskedWhenOneIsSlow()
{
    Network network;
    // The first copies are slow, broken and slow; the others answer.
    network.answers = {{"simbad.idia", 0, {}}, {"simbad.cfa", 404, "<html>"}, {"simbad.cds", 200, kSimbad},
        {"vizier.cds", 0, {}}, {"gea.esac", 200, "source_id,ra,dec,pmra,pmdec,phot_g_mean_mag\n9,165.83095967,35.94865303,-580.057,-4776.589,6.551\n"}};
    StarLookupClient client(nullptr, &network);
    client.setPatience(30, 2000);
    QSignalSpy found(&client, &StarLookupClient::found), failed(&client, &StarLookupClient::failed), progress(&client, &StarLookupClient::progress);
    client.lookUp("HIP 54035");
    QVERIFY(client.busy());
    QTRY_COMPARE_WITH_TIMEOUT(found.size(), 1, 2000);
    QVERIFY(!client.busy());
    QCOMPARE(failed.size(), 0);
    const auto star = found.front().front().value<KnownStar>();
    QCOMPARE(star.catalogue, std::string("Gaia DR3 9"));
    QCOMPARE(star.source, std::string("ESA"));
    QVERIFY(found.front()[1].toString().isEmpty());
    QCOMPARE(network.asked.size(), 5);
    QVERIFY(progress.front().front().toString().contains("SIMBAD in South Africa"));
    // Only the star is sent, and no name of a person or a computer.
    QCOMPARE(network.agent, QByteArray("SeleneWatch"));
    QVERIFY(network.forms.front().contains("HIP%2054035"));
    QTest::qWait(80);
    QCOMPARE(found.size(), 1); // The slow ones are given up.
}

void StarLookupTest::withoutAnAnswerTheReasonIsShown()
{
    Network network;
    StarLookupClient client(nullptr, &network);
    client.setPatience(10, 150);
    QSignalSpy found(&client, &StarLookupClient::found), failed(&client, &StarLookupClient::failed);
    client.lookUp("HIP 54035"); // All copies are broken.
    QTRY_COMPARE_WITH_TIMEOUT(failed.size(), 1, 1000);
    QVERIFY(failed.back().front().toString().contains("No star catalogue answered"));
    network.answers = {{"simbad", 0, {}}}; // All are silent.
    client.lookUp("HIP 54035");
    QTRY_COMPARE_WITH_TIMEOUT(failed.size(), 2, 1000);
    network.answers = {{"simbad", 200, kSimbadUnknown}, {"vizier", 200, kVizierUnknown}};
    client.lookUp("TYC 129-1873-1"); // Unknown to both.
    QTRY_COMPARE_WITH_TIMEOUT(failed.size(), 3, 1000);
    QVERIFY(failed.back().front().toString().contains("do not know"));
    client.lookUp("?");
    QVERIFY(client.busy());
    QTRY_COMPARE_WITH_TIMEOUT(failed.size(), 4, 1000);
    QCOMPARE(found.size(), 0);

    // Coordinates are enough by themselves, also without any internet.
    network.answers = {};
    client.lookUp("23 15 48.18 -14 01 07.7");
    QTRY_COMPARE_WITH_TIMEOUT(found.size(), 1, 1000);
    const auto star = found.front().front().value<KnownStar>();
    QVERIFY(!star.neighbours && star.catalogue.empty() && std::abs(star.raDeg - 348.95075) < 1e-5);
    QVERIFY(found.front()[1].toString().contains("could not be asked"));
}

void StarLookupTest::aNewQuestionEndsTheOldOne()
{
    Network network;
    network.answers = {{"simbad", 0, {}}, {"viz-bin/asu-tsv?-source=I%2F322A", 200, kVizierUcac}, {"viz-bin/asu-tsv?-source=I%2F355", 200, kVizierUnknown}};
    StarLookupClient client(nullptr, &network);
    client.setPatience(10, 5000);
    QSignalSpy found(&client, &StarLookupClient::found), failed(&client, &StarLookupClient::failed);
    client.lookUp("HIP 54035");
    QTest::qWait(30);
    client.lookUp("UCAC4 380-168166");
    QTRY_COMPARE_WITH_TIMEOUT(found.size(), 1, 1000);
    QCOMPARE(found.front().front().value<KnownStar>().name, std::string("UCAC4 380-168166"));
    QVERIFY(found.front()[1].toString().contains("does not have this star"));
    client.lookUp("HIP 54035");
    client.cancel();
    QVERIFY(!client.busy());
    QTest::qWait(50);
    QCOMPARE(found.size() + failed.size(), 1);
}

void StarLookupTest::theGaiaAccountIsUsedForEsaOnly()
{
    Network network;
    network.answers = {{"vizier", 200, kVizierUcac}, {"tap-server/login", 200, "ok"}, {"tap-server/logout", 200, "ok"}, {"tap-server/tap", 200, kGaia}};
    StarLookupClient client(nullptr, &network);
    client.setGaiaAccount({"an observer", "p&ss=wörd"});
    QSignalSpy found(&client, &StarLookupClient::found), checked(&client, &StarLookupClient::accountChecked);
    client.lookUp("UCAC4 380-168166");
    QTRY_COMPARE_WITH_TIMEOUT(found.size(), 1, 2000);
    QCOMPARE(found.back()[0].value<KnownStar>().source, std::string("ESA"));
    QVERIFY(found.back()[1].toString().isEmpty());
    // VizieR for the name, and then only ESA: in, the question, out.
    QCOMPARE(network.asked.size(), 4);
    QVERIFY(network.asked[1].endsWith("gea.esac.esa.int/tap-server/login") && network.asked[2].contains("/tap/sync") && network.asked[3].endsWith("/logout"));
    QCOMPARE(network.forms[1], QByteArray("username=an%20observer&password=p%26ss%3Dw%C3%B6rd"));
    for (const QString& address : network.asked) QVERIFY(address.startsWith("https://") && !address.contains("p%26ss") && !address.contains("observer"));
    for (const int i : {0, 2, 3}) QVERIFY(!network.forms[i].contains("p%26ss"));

    // Not accepted: the question is asked without the account, and the observer is told.
    network.asked.clear();
    network.answers[1].status = 401;
    client.lookUp("UCAC4 380-168166");
    QTRY_COMPARE_WITH_TIMEOUT(found.size(), 2, 2000);
    QCOMPARE(found.back()[0].value<KnownStar>().source, std::string("ESA"));
    QVERIFY(found.back()[1].toString().contains("did not accept your account"));
    QCOMPARE(network.asked.filter("logout").size(), 0);

    client.checkAccount({"a", "b"});
    QTRY_COMPARE_WITH_TIMEOUT(checked.size(), 1, 1000);
    QVERIFY(!checked.back()[0].toBool());
    network.answers[1].status = 200;
    client.checkAccount({"a", "b"});
    QTRY_COMPARE_WITH_TIMEOUT(checked.size(), 2, 1000);
    QVERIFY(checked.back()[0].toBool() && network.asked.back().endsWith("/logout"));

    // Kept encrypted, and in the settings of the tests only.
    QCoreApplication::setOrganizationName("SeleneWatchTests");
    QCoreApplication::setApplicationName("StarLookup");
    QTemporaryDir folder;
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, folder.path());
    QVERIFY(saveGaiaAccount({"an observer", "p&ss=wörd"}));
    QCOMPARE(savedGaiaAccount(), (GaiaAccount{"an observer", "p&ss=wörd"}));
    const QByteArray kept = QSettings().value("gaiaArchive/password").toByteArray();
    QVERIFY(!kept.isEmpty() && !kept.contains("p&ss") && !QByteArray::fromBase64(kept).contains("p&ss"));
    QVERIFY(saveGaiaAccount({}) && savedGaiaAccount() == GaiaAccount{});
}

// Only when SELENEWATCH_TEST_STAR_CATALOGUES is set: asks the real ones for four public stars.
void StarLookupTest::theRealCataloguesAnswer()
{
    if (!qEnvironmentVariableIsSet("SELENEWATCH_TEST_STAR_CATALOGUES")) QSKIP("Set SELENEWATCH_TEST_STAR_CATALOGUES to ask the real star catalogues.");
    const QStringList names{"UCAC4 380-168166", "TYC 129-1873-1", "HIP 54035", "2411718557265043968"};
    std::vector<std::unique_ptr<StarLookupClient>> clients;
    std::vector<std::unique_ptr<QSignalSpy>> found;
    QElapsedTimer clock;
    clock.start();
    for (const QString& name : names)
    {
        clients.push_back(std::make_unique<StarLookupClient>());
        clients.back()->setDatabase("C:/Program Files/astap");
        found.push_back(std::make_unique<QSignalSpy>(clients.back().get(), &StarLookupClient::found));
        connect(clients.back().get(), &StarLookupClient::failed, this, [name](const QString& why) { qInfo("%s: %s", qPrintable(name), qPrintable(why)); });
        connect(clients.back().get(), &StarLookupClient::found, this, [name, &clock](const KnownStar& star, const QString& remark) {
            qInfo("%s: %s from %s after %.1f s; %s; %zu neighbours. %s", qPrintable(name), star.catalogue.c_str(), star.source.c_str(),
                clock.elapsed() / 1000.0, qPrintable(coordinatesText({star.raDeg, star.decDeg})), star.neighbours ? star.neighbours->size() : 99, qPrintable(remark));
        });
        clients.back()->lookUp(name);
    }
    QTRY_VERIFY_WITH_TIMEOUT(std::ranges::none_of(clients, [](const auto& client) { return client->busy(); }), 100000);
    for (const auto& spy : found) QCOMPARE(spy->size(), 1);
}

QTEST_GUILESS_MAIN(StarLookupTest)
#include "star_lookup_tests.moc"
