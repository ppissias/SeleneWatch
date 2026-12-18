#pragma once

#include "recording/clip_groups.h"
#include "recording/event_metadata.h"

#include <QtCore/QDir>
#include <QtCore/QMap>
#include <QtCore/QString>
#include <QtCore/QStringList>

#include <cstdint>
#include <vector>

class QTextStream;

// Feature-86: one finding card, one click from its evidence, in every offline
// report (nightly, CLI batch and meteor review). A card keeps the overview
// picture, a row of small display thumbnails linking each existing evidence
// item, the links line, the measurements with their event.txt context and the
// evidence summary. Thumbnails are derived display copies (JPEG, longest side
// about 320 px) written beside the clips under thumbs/; the originals are never
// changed and stay the linked files.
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
    bool absoluteUrls{false}; // links are absolute file URLs (meteor review outside the watch)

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
    QMap<ClipGroup, int> counts;
    QList<FilteredClip> filtered;
    int likely{0};
    int review{0};
    bool flashReport{false};
    bool shadowsOnly{false};
};

Gallery buildGallery(const QDir& root);

QString pictureHtml(const Assets& assets, const Clip& clip);
void writeClipEvidenceSummary(QTextStream& out, const Assets& assets, const Clip& clip);
void writeClipThumbnails(QTextStream& out, const Assets& assets, const Clip& clip);
void writeClipLinks(QTextStream& out, const Assets& assets, const Clip& clip);
void writeClipTriggers(QTextStream& out, const Assets& assets, const Clip& clip);
void writeClipFiles(QTextStream& out, const Assets& assets, const Clip& clip);
void writeClipDetails(QTextStream& out, const Assets& assets, const Clip& clip, bool includeInlineGif = true);

// The top report's findings index (one row per event, jumping to its card).
void writeFindingsIndex(QTextStream& out, const Assets& assets, const Gallery& gallery,
    const QString& idPrefix = QStringLiteral("event-"));

// The cards: one gallery for a lunar flash watch (strong candidates first,
// sensor-hit events folded), or group blocks with their headings for the
// other watches.
void writeGallery(QTextStream& out, const Assets& assets, const Gallery& gallery,
    const QString& idPrefix = QStringLiteral("event-"), const QString& groupIdPrefix = QStringLiteral("group-"));

void writeEventCard(QTextStream& out, const Assets& assets, const Gallery& gallery, const Event& event,
    int index, const QString& idPrefix = QStringLiteral("event-"));
} // namespace ReportCards
