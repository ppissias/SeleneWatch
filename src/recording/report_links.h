#pragma once

#include <QtCore/QString>

#include <optional>

// Feature-46: links in a nightly report that open a clip's files with the
// observer's own programs. A browser does not hand a local file to a desktop
// program; it copies it into Downloads instead, which for a SER is hundreds
// of megabytes. The report therefore links to
//     selenewatch:open?file=<the file's file:/// URL>
// (and selenewatch:show?file=... to show the file in Explorer). After the
// browser asks, Windows hands the link to `SeleneWatch.exe --open-link
// <link>`, which opens the file with its associated program and exits.
// Feature-89 adds selenewatch:view?file=... for SER recordings: the same
// entry point opens SeleneWatch's own recording viewer and GIF exporter.
//
// Any web page can make such a link, so only what a monitoring session holds
// or a batch scan recorded is opened:
// - An existing file of a few known types (SER, AVI, PNG, GIF, JPEG, MP4, text)
//   inside a watch folder (one with a candidates.txt at most three levels up).
// - An existing SER or AVI recording listed in the batch_summary.json named by
//   the link's optional `batch` query parameter.
// View is accepted only for SER files. Nothing is run and no argument is passed on.

enum class ReportLinkAction { Open, Show, View };

// Validated local file target and action parsed from a selenewatch: report link.
struct ReportLinkTarget
{
    ReportLinkAction action{ReportLinkAction::Open};
    // The file's canonical path.
    QString path;
};

// What a selenewatch: link asks for, or nothing, with why, when refused.
[[nodiscard]] std::optional<ReportLinkTarget> reportLinkTarget(const QString& link, QString& error);

// Makes selenewatch: links run this program for the current Windows user,
// without administrator rights. Does nothing on other systems. False, with
// why, when the registry cannot be written.
bool registerReportLinks(const QString& program, QString& error);
