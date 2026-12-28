#pragma once

#include "recording/clip_groups.h"
#include "recording/event_metadata.h"

#include <QtCore/QDir>
#include <QtCore/QMap>
#include <QtCore/QSet>
#include <QtCore/QString>
#include <QtCore/QStringList>

#include <cstdint>
#include <vector>

class QTextStream;

// Feature-86, reworked by Feature-88: every offline report (nightly and CLI
// batch) shows each event as a compact card in a grid: the overview, the
// facts, one summary line and an Event details button. The event's own page,
// written under the watch's events/ folder, holds the evidence: the trigger
// frames at full size, each trigger's measurements and Flash Analysis, the
// motion, the pictures, the recording and the files, with Previous and Next.
// Thumbnails and display copies are derived files under thumbs/; the
// originals are never changed and stay the linked files.
namespace ReportCards {
using EventMetadata::Clip;

QString h(const QString& text);
QString url(const QString& path);
QString humanSize(qint64 bytes);
QString readableTime(const QString& iso);
QString shortTime(const QString& iso, const QString& format = QStringLiteral("HH:mm:ss"));
QString timeOf(const Clip& clip);
QStringList artifactLabels(const QString& trigger);
QString spotTitle(const QString& label);
QString badge(ClipGroup group);
QString groupMeaning(ClipGroup group);

// Where one report page sits relative to the watch folder it shows.
struct Assets
{
    QString watchRoot;   // absolute watch folder that holds clips/
    QString thumbsDir;   // absolute folder for generated display thumbnails
    QString watchHref;   // raw href prefix from the page to watchRoot ("" or ending '/')
    QString thumbsHref;  // raw href prefix from the page to thumbsDir (ending '/')
    // The report page that holds the cards. Event pages link back to it
    // under reportName.
    QString reportPath;
    QString reportName{QStringLiteral("Report")};
    // The report with the list of possible faint flashes, when reportPath has none.
    QString faintListPath;

    [[nodiscard]] QString fileHref(const QString& watchRelative) const;
    [[nodiscard]] QString thumbHref(const QString& clipName, const QString& stem) const;
    [[nodiscard]] bool exists(const QString& watchRelative) const;
};

// The derived display thumbnail of one clip file, under watchRoot/thumbs/.
QString thumbFileName(const QString& clipName, const QString& stem);
void ensureClipThumbnails(const Assets& assets, const Clip& clip);

// Links to a watch file, always opening in a new tab.
QString fileLink(const Assets& assets, const QString& watchRelative, const QString& title);
QString openLink(const Assets& assets, const QString& watchRelative, const QString& action, const QString& title);

// One filtered clip with its display name, path and reason it was left out.
struct FilteredClip
{
    QString name;
    QString path;
    QString reason;
};

// Feature-46: one or more consecutive clips of one event, with its group.
struct Event
{
    std::vector<size_t> clips;
    ClipDescription description;
    QStringList tags;
    QStringList flashViews; // Multiple matches share a single card.
    // Feature-92: how many of its flash triggers fall in each view, and the
    // facts of the lines across the watch that pass through it.
    QMap<QString, int> viewTriggers;
    QStringList lines;
    // Feature-104: the possible faint flashes (their numbers in faint.txt)
    // that its clips hold. They are no triggers.
    QStringList faintIds;
    // Faint IDs attached only via result=held (no separate kind=faint trigger line).
    QSet<QString> heldFaintIds;
    // The clip whose trigger was strongest, for the picture.
    size_t shown{0};
};

// Everything the reports read from one watch's clips: the same grouping as
// the nightly report, reused by the CLI batch report.
struct Gallery
{
    QList<Clip> clips;
    std::vector<ClipSpan> spans;
    std::vector<ClipDescription> described;
    std::vector<Event> events;
    // Feature-104: the event with the clip of each possible faint flash.
    QMap<QString, size_t> faintEvents;
    QMap<ClipGroup, int> counts;
    QList<FilteredClip> filtered;
    int likely{0};
    int uncertain{0};
    bool flashReport{false};
    bool shadowsOnly{false};
};

Gallery buildGallery(const QDir& root);

// The top report's findings index (one row per event, jumping to its card).
void writeFindingsIndex(QTextStream& out, const Assets& assets, const Gallery& gallery,
    const QString& idPrefix = QStringLiteral("event-"));

// The cards: one gallery for a lunar flash watch (strong candidates first,
// sensor-hit events folded), or group blocks with their headings for the
// other watches. Each card links to its event page.
void writeGallery(QTextStream& out, const Assets& assets, const Gallery& gallery,
    const QString& idPrefix = QStringLiteral("event-"), const QString& groupIdPrefix = QStringLiteral("group-"));

void writeEventCard(QTextStream& out, const Assets& assets, const Gallery& gallery, size_t event,
    const QString& idPrefix = QStringLiteral("event-"));

// One page per event in watchRoot/events/ (event-0001.html, numbered in time
// order), with Previous and Next in the order of the gallery. Pages of events
// that no longer exist are removed. Needs assets.reportPath.
bool writeEventPages(const Assets& assets, const Gallery& gallery, QString& error);
} // namespace ReportCards
