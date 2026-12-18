#include "recording/report_links.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QSettings>
#include <QtCore/QStringList>
#include <QtCore/QUrl>
#include <QtCore/QUrlQuery>

namespace {

const QStringList kTypes = {"ser", "avi", "png", "gif", "jpg", "jpeg", "mp4", "txt"};
const QStringList kBatchRecordingTypes = {"ser", "avi"};
// A clip's files are two levels below its watch folder.
constexpr int kLevelsUp = 3;

bool sameCanonicalPath(const QString& a, const QString& b)
{
#ifdef Q_OS_WIN
    return a.compare(b, Qt::CaseInsensitive) == 0;
#else
    return a == b;
#endif
}

bool listedInBatchSummary(const QUrl& batchUrl, const QString& canonicalTarget, QString& error)
{
    if (!batchUrl.isLocalFile())
    {
        error = "The batch report link does not name a local batch summary.";
        return false;
    }
    const QFileInfo summaryInfo(batchUrl.toLocalFile());
    if (!summaryInfo.isFile() || summaryInfo.fileName().compare("batch_summary.json", Qt::CaseInsensitive) != 0)
    {
        error = "The batch summary was not found: " + QDir::toNativeSeparators(summaryInfo.absoluteFilePath());
        return false;
    }
    QFile file(summaryInfo.canonicalFilePath());
    if (!file.open(QIODevice::ReadOnly))
    {
        error = "Could not read batch summary: " + QDir::toNativeSeparators(summaryInfo.absoluteFilePath());
        return false;
    }
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject())
    {
        error = "The batch summary is not valid JSON: " + QDir::toNativeSeparators(summaryInfo.absoluteFilePath());
        return false;
    }
    const QJsonObject root = doc.object();
    if (!root.contains(QStringLiteral("checkpoint_version")) || !root.value(QStringLiteral("recordings")).isArray())
    {
        error = "The referenced file is not a SeleneWatch batch summary: "
            + QDir::toNativeSeparators(summaryInfo.absoluteFilePath());
        return false;
    }
    for (const QJsonValue& entry : root.value(QStringLiteral("recordings")).toArray())
    {
        const QString inputPath = entry.toObject().value(QStringLiteral("input_path")).toString();
        if (inputPath.isEmpty()) continue;
        const QString listed = QFileInfo(inputPath).canonicalFilePath();
        if (!listed.isEmpty() && sameCanonicalPath(listed, canonicalTarget)) return true;
    }
    error = "From a batch report, SeleneWatch opens only recordings listed in that batch summary, not "
        + QDir::toNativeSeparators(canonicalTarget);
    return false;
}

} // namespace

std::optional<ReportLinkTarget> reportLinkTarget(const QString& text, QString& error)
{
    const QUrl link(text);
    if (!link.isValid() || link.scheme().compare("selenewatch", Qt::CaseInsensitive) != 0)
    {
        error = "This is not a link from a SeleneWatch report.";
        return std::nullopt;
    }
    ReportLinkTarget target;
    if (link.path() == "open") target.action = ReportLinkAction::Open;
    else if (link.path() == "show") target.action = ReportLinkAction::Show;
    else if (link.path() == "view") target.action = ReportLinkAction::View;
    else
    {
        error = QString("A report link cannot ask for \"%1\".").arg(link.path());
        return std::nullopt;
    }
    const QUrlQuery query(link);
    const QUrl file(query.queryItemValue("file", QUrl::FullyDecoded));
    if (!file.isLocalFile())
    {
        error = "The link does not name a file on this computer.";
        return std::nullopt;
    }
    const QFileInfo info(file.toLocalFile());
    if (!info.isFile())
    {
        error = "The file was not found: " + QDir::toNativeSeparators(info.absoluteFilePath());
        return std::nullopt;
    }
    target.path = info.canonicalFilePath();
    const QFileInfo canonical(target.path);
    const QString suffix = canonical.suffix().toLower();
    if (!kTypes.contains(suffix))
    {
        error = "From a report, SeleneWatch opens only SER, AVI, PNG, GIF, JPEG, MP4 and text files, not "
            + QDir::toNativeSeparators(target.path);
        return std::nullopt;
    }
    if (target.action == ReportLinkAction::View && suffix != "ser")
    {
        error = "SeleneWatch's recording viewer opens only SER files, not "
            + QDir::toNativeSeparators(target.path);
        return std::nullopt;
    }
    QDir folder = canonical.dir();
    for (int up = 0; up <= kLevelsUp; ++up)
    {
        if (QFileInfo(folder.filePath("candidates.txt")).isFile()) return target;
        if (!folder.cdUp()) break;
    }
    const QString batchParam = query.queryItemValue("batch", QUrl::FullyDecoded);
    if (!batchParam.isEmpty())
    {
        if (!kBatchRecordingTypes.contains(suffix))
        {
            error = "From a batch report, SeleneWatch opens only SER and AVI recordings, not "
                + QDir::toNativeSeparators(target.path);
            return std::nullopt;
        }
        if (listedInBatchSummary(QUrl(batchParam), target.path, error)) return target;
        return std::nullopt;
    }
    error = "From a report, SeleneWatch opens only files inside a monitoring session folder, not "
        + QDir::toNativeSeparators(target.path);
    return std::nullopt;
}

bool registerReportLinks(const QString& program, QString& error)
{
#ifdef Q_OS_WIN
    // "Default" is a registry key's unnamed value.
    QSettings classes("HKEY_CURRENT_USER\\Software\\Classes\\selenewatch", QSettings::NativeFormat);
    const QString exe = QDir::toNativeSeparators(program);
    const QString command = QString("\"%1\" --open-link \"%2\"").arg(exe, "%1");
    if (classes.value("shell/open/command/Default").toString() == command) return true;
    classes.setValue("Default", "URL:SeleneWatch report link");
    classes.setValue("URL Protocol", "");
    classes.setValue("DefaultIcon/Default", "\"" + exe + "\",0");
    classes.setValue("shell/open/command/Default", command);
    classes.sync();
    if (classes.status() != QSettings::NoError)
    {
        error = "Report links could not be registered for this user.";
        return false;
    }
#else
    Q_UNUSED(program);
    Q_UNUSED(error);
#endif
    return true;
}
