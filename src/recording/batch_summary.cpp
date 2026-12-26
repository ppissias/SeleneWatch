#include "recording/batch_summary.h"

#include <QtCore/QCryptographicHash>
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QSaveFile>

#include <algorithm>
#include <cmath>

QString normalizePathKey(const QString& path)
{
    const QFileInfo info(path);
    const QString canonical = info.canonicalFilePath();
    QString resolved = canonical.isEmpty() ? QDir::cleanPath(info.absoluteFilePath()) : QDir::cleanPath(canonical);
#ifdef Q_OS_WIN
    resolved = resolved.toLower();
#endif
    return resolved;
}

BatchFileIdentity batchFileIdentity(const QString& path)
{
    const QFileInfo info(path);
    const QDateTime modified = info.lastModified();
    if (!info.isFile() || !modified.isValid()) return {normalizePathKey(path)};
    return {normalizePathKey(path), info.size(), modified.toMSecsSinceEpoch()};
}

void writeBatchFileIdentity(QJsonObject& json, const BatchFileIdentity& identity)
{
    json.insert(QStringLiteral("canonical_key"), identity.canonicalKey);
    json.insert(QStringLiteral("file_size_bytes"), identity.sizeBytes);
    json.insert(QStringLiteral("file_modified_utc_ms"), identity.modifiedUtcMs);
}

BatchFileIdentity readBatchFileIdentity(const QJsonObject& json, const QString& fallbackPath)
{
    QString key = json.value(QStringLiteral("canonical_key")).toString();
    if (key.isEmpty())
    {
        const QString sourcePath = !json.value(QStringLiteral("input_path")).toString().isEmpty()
            ? json.value(QStringLiteral("input_path")).toString()
            : fallbackPath;
        if (!sourcePath.isEmpty()) key = normalizePathKey(sourcePath);
    }
    return {
        key,
        json.value(QStringLiteral("file_size_bytes")).toInteger(-1),
        json.value(QStringLiteral("file_modified_utc_ms")).toInteger(0),
    };
}

bool readBatchKRows(const QString& path, std::map<QString, BatchKRow>& rowsOut,
    QString* sha256HexOut, QString& error, bool allowMissingStatus)
{
    rowsOut.clear();
    if (sha256HexOut) sha256HexOut->clear();
    error.clear();

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        error = QString("Could not read --k-from file %1: %2").arg(path, file.errorString());
        return false;
    }
    const QByteArray bytes = file.readAll();
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(bytes, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()
        || !doc.object().value(QStringLiteral("recordings")).isArray())
    {
        error = QString("--k-from file %1 must be a batch summary JSON with a 'recordings' array.").arg(path);
        return false;
    }
    if (sha256HexOut)
        *sha256HexOut = QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());

    for (const QJsonValue& value : doc.object().value(QStringLiteral("recordings")).toArray())
    {
        const QJsonObject row = value.toObject();
        const QString status = row.value(QStringLiteral("status")).toString();
        if (allowMissingStatus)
        {
            if (!status.isEmpty() && status != QStringLiteral("ok")) continue;
        }
        else
        {
            if (status != QStringLiteral("ok")) continue;
        }
        const double usedK = row.value(QStringLiteral("used_k")).toDouble(0.0);
        if (!std::isfinite(usedK) || usedK <= 0.0) continue;
        const QString inputPath = row.value(QStringLiteral("input_path")).toString();
        const BatchFileIdentity identity = readBatchFileIdentity(row, inputPath);
        if (identity.canonicalKey.isEmpty()) continue;
        rowsOut[identity.canonicalKey] = BatchKRow{inputPath, identity, usedK,
            row.value(QStringLiteral("tuned_min_pixels")).toInt(0)};
    }
    return true;
}

bool writeBatchKRows(const QString& path, const std::vector<BatchKRow>& rows, QString& error)
{
    error.clear();
    std::vector<BatchKRow> sorted = rows;
    std::sort(sorted.begin(), sorted.end(), [](const BatchKRow& a, const BatchKRow& b) {
        return a.identity.canonicalKey < b.identity.canonicalKey;
    });

    QJsonArray array;
    for (const BatchKRow& entry : sorted)
    {
        QJsonObject obj{
            {QStringLiteral("input_path"), entry.inputPath},
            {QStringLiteral("status"), QStringLiteral("ok")},
            {QStringLiteral("used_k"), entry.usedK},
            {QStringLiteral("tuned_min_pixels"), entry.tunedMinPixels},
        };
        writeBatchFileIdentity(obj, entry.identity);
        array.append(obj);
    }

    QSaveFile file(path);
    const QByteArray bytes = QJsonDocument(QJsonObject{{QStringLiteral("recordings"), array}})
        .toJson(QJsonDocument::Indented);
    if (!file.open(QIODevice::WriteOnly))
    {
        error = QString("Could not open %1 for writing: %2").arg(path, file.errorString());
        return false;
    }
    if (file.write(bytes) != bytes.size())
    {
        error = QString("Failed writing %1: %2").arg(path, file.errorString());
        file.cancelWriting();
        return false;
    }
    if (!file.commit())
    {
        error = QString("Could not commit %1: %2").arg(path, file.errorString());
        return false;
    }
    return true;
}

std::optional<BatchKRow> matchBatchKRow(const std::map<QString, BatchKRow>& rows, const BatchFileIdentity& identity)
{
    const auto it = rows.find(identity.canonicalKey);
    if (it == rows.end()) return std::nullopt;
    const BatchKRow& entry = it->second;
    if (entry.identity.sizeBytes >= 0
        && (entry.identity.sizeBytes != identity.sizeBytes || entry.identity.modifiedUtcMs != identity.modifiedUtcMs))
        return std::nullopt;
    return entry;
}

bool readBatchSummaryRows(const QString& path, std::map<QString, BatchSummaryRow>& rowsOut, QString& error)
{
    rowsOut.clear();
    error.clear();

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        error = QString("Could not read %1: %2").arg(path, file.errorString());
        return false;
    }
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()
        || !doc.object().value(QStringLiteral("recordings")).isArray())
    {
        error = QString("%1 is not a readable batch summary JSON.").arg(path);
        return false;
    }

    for (const QJsonValue& entry : doc.object().value(QStringLiteral("recordings")).toArray())
    {
        const QJsonObject obj = entry.toObject();
        const QString inputPath = obj.value(QStringLiteral("input_path")).toString();
        const BatchFileIdentity identity = readBatchFileIdentity(obj, inputPath);
        if (identity.canonicalKey.isEmpty()) continue;
        rowsOut[identity.canonicalKey] = BatchSummaryRow{
            inputPath,
            identity,
            obj.value(QStringLiteral("status")).toString(),
            obj.value(QStringLiteral("candidate_count")).toInt(0),
            obj.value(QStringLiteral("clips_saved")).toInt(0),
            obj.value(QStringLiteral("used_k")).toDouble(0.0),
            obj.value(QStringLiteral("tuned_min_pixels")).toInt(0),
            obj.value(QStringLiteral("reused_k")).toBool(false),
            obj.value(QStringLiteral("auto_tune_note")).toString(),
            obj.value(QStringLiteral("error")).toString(),
            obj.value(QStringLiteral("faint_count")).toInt(0),
        };
    }
    return true;
}
