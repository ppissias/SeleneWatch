#pragma once

#include <QtCore/QJsonObject>
#include <QtCore/QString>

#include <map>
#include <optional>
#include <vector>

// Shared path canonicalization, file identity, and recording K-row JSON
// serialization used by SeleneWatchCli and BatchScanDialog. Full checkpoint
// and report policy stays in cli/.

// Canonical path key used to match recording rows across batch runs and
// exclude output directories reliably (case-insensitive on Windows).
[[nodiscard]] QString normalizePathKey(const QString& path);

// File facts recorded with a batch row so a replacement at the same path
// is detected and scanned again.
struct BatchFileIdentity
{
    QString canonicalKey;
    qint64 sizeBytes{-1};
    qint64 modifiedUtcMs{0};
    bool operator==(const BatchFileIdentity&) const = default;
};

// Reads canonical key, file size, and last-modified UTC ms for path.
[[nodiscard]] BatchFileIdentity batchFileIdentity(const QString& path);

// Writes canonical_key, file_size_bytes, and file_modified_utc_ms into json.
void writeBatchFileIdentity(QJsonObject& json, const BatchFileIdentity& identity);

// Reads canonical_key, file_size_bytes, and file_modified_utc_ms from json,
// falling back to input_path or fallbackPath when canonical_key is absent.
[[nodiscard]] BatchFileIdentity readBatchFileIdentity(const QJsonObject& json, const QString& fallbackPath = {});

// The K one recording was scanned with, the minimum patch that was measured
// with it (0: none was) and the file's identity, for reuse (--k-from).
struct BatchKRow
{
    QString inputPath;
    BatchFileIdentity identity;
    double usedK{0.0};
    int tunedMinPixels{0};
};

// Summary fields of one recording row from batch_summary.json.
struct BatchSummaryRow
{
    QString inputPath;
    BatchFileIdentity identity;
    QString status;
    int candidateCount{0};
    int clipsSaved{0};
    double usedK{0.0};
    int tunedMinPixels{0};
    bool reusedK{false};
    QString autoTuneNote;
    QString error;
    int faintCount{0};
};

// Reads reusable K rows from a batch_summary.json or dialog-written K list.
// When allowMissingStatus is true (CLI --k-from legacy compatibility), rows
// without a status field are accepted; otherwise status must be "ok".
[[nodiscard]] bool readBatchKRows(const QString& path, std::map<QString, BatchKRow>& rowsOut,
    QString* sha256HexOut, QString& error, bool allowMissingStatus = true);

// Atomically writes reusable K rows to path as { "recordings": [ ... ] }.
[[nodiscard]] bool writeBatchKRows(const QString& path, const std::vector<BatchKRow>& rows, QString& error);

// Returns the matching row for identity if present and its recorded file
// size and modification timestamp (when supplied) still match.
[[nodiscard]] std::optional<BatchKRow> matchBatchKRow(const std::map<QString, BatchKRow>& rows,
    const BatchFileIdentity& identity);

// Reads all recording summary rows from batch_summary.json keyed by canonical_key.
[[nodiscard]] bool readBatchSummaryRows(const QString& path, std::map<QString, BatchSummaryRow>& rowsOut, QString& error);
