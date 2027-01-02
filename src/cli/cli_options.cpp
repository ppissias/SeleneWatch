#include "cli/cli_options.h"

#include "detection/target_defaults.h"
#include "settings/detection_profiles.h"
#include "settings/watch_settings.h"

#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>

namespace {

constexpr uint64_t kMiB = uint64_t{1024} * 1024;
constexpr uint64_t kGiB = uint64_t{1024} * 1024 * 1024;

bool isSameOrSubpath(const QString& candidateKey, const QString& rootKey)
{
    if (rootKey.isEmpty()) return false;
    if (candidateKey == rootKey) return true;
    const QString prefix = rootKey.endsWith('/') ? rootKey : rootKey + '/';
    return candidateKey.startsWith(prefix);
}

bool hasSupportedExtension(const QFileInfo& info)
{
    const QString suffix = info.suffix().toLower();
    return suffix == QStringLiteral("ser") || suffix == QStringLiteral("avi");
}

bool isSeleneWatchOutputDir(const QDir& dir)
{
    return QFileInfo::exists(dir.filePath(QStringLiteral("event.txt")))
        || QFileInfo::exists(dir.filePath(QStringLiteral("session.txt")));
}

bool parseDoubleArg(const QString& flag, const QString& text, double& out, QString& error)
{
    bool ok = false;
    const double value = text.toDouble(&ok);
    if (!ok || !std::isfinite(value))
    {
        error = QString("Invalid numeric value for %1: %2").arg(flag, text);
        return false;
    }
    out = value;
    return true;
}

bool parseIntArg(const QString& flag, const QString& text, int& out, QString& error)
{
    bool ok = false;
    const int value = text.toInt(&ok);
    if (!ok)
    {
        error = QString("Invalid integer value for %1: %2").arg(flag, text);
        return false;
    }
    out = value;
    return true;
}

bool loadJsonConfig(const QString& configPath, Watch watch, DetectionSettings& detection, CaptureSettings& capture,
    QString& error)
{
    QFile file(configPath);
    if (!file.open(QIODevice::ReadOnly))
    {
        error = QString("Could not open config file %1: %2").arg(configPath, file.errorString());
        return false;
    }
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject())
    {
        error = QString("Config file %1 is not valid JSON: %2").arg(configPath, parseError.errorString());
        return false;
    }
    const QJsonObject root = doc.object();
    const auto invalid = [&](const QString& field, const QString& reason) {
        error = QString("Invalid config file %1. %2 %3.").arg(configPath, field, reason);
        return false;
    };
    const QJsonValue detectionSection = root.value(QStringLiteral("detection"));
    if (!detectionSection.isUndefined() && !detectionSection.isObject())
        return invalid(QStringLiteral("detection"), QStringLiteral("must be an object"));
    QJsonObject fields = detectionSection.isObject() ? detectionSection.toObject() : root;
    if (detectionSection.isUndefined()) fields.remove(QStringLiteral("capture"));
    // Accept friendly snake_case aliases alongside watch_settings camelCase keys.
    const auto alias = [&](const char* from, const char* to) {
        const QString f = QString::fromLatin1(from);
        const QString t = QString::fromLatin1(to);
        if (fields.contains(f) && !fields.contains(t)) fields.insert(t, fields.value(f));
        fields.remove(f);
    };
    alias("k", "sigma");
    alias("min_pixels", "minPixels");
    alias("max_pixels", "maxPixels");
    alias("max_dark_pixels", "maxDarkPixels");
    alias("max_box_ratio", "maxPatchBoxRatio");
    alias("max_dark_box_ratio", "maxDarkBoxRatio");
    alias("one_frame", "oneFrame");
    alias("enhanced_shadows", "enhancedShadows");
    alias("enhanced_flashes", "enhancedFlashes");
    alias("min_flash_score", "minFlashScore");
    alias("ref_time", "referenceTimeConstantSeconds");
    alias("min_noise_adu", "minNoiseAdu");
    alias("ignore_above", "ignoreAboveShare");
    alias("ignore_margin", "ignoreMarginPixels");
    alias("darkening_share", "darkeningShare");
    alias("brightening_share", "brighteningShare");
    alias("release_seconds", "releaseSeconds");
    alias("stabilize", "stabilizeDetection");
    alias("filter_lunar_artifacts", "filterLunarArtifacts");
    alias("star_drift", "compensateStarDrift");

    const QString maskField = QStringLiteral("mask");
    const QJsonValue maskValue = fields.contains(maskField) ? fields.take(maskField) : root.value(maskField);
    if (!maskValue.isUndefined() && !maskValue.isString())
        return invalid(maskField, QStringLiteral("must be text"));

    // Reuse the saved-field list to validate JSON types without QVariant's
    // permissive conversions (for instance text to numbers or fractional pixels).
    const QVariantMap knownFields = detectionFields(detection, watch);
    for (auto field = fields.constBegin(); field != fields.constEnd(); ++field)
    {
        const QJsonValue value = field.value();
        const QString key = field.key();
        switch (knownFields.value(key).typeId())
        {
        case QMetaType::Bool:
            if (!value.isBool()) return invalid(key, QStringLiteral("must be true or false"));
            break;
        case QMetaType::Int:
        {
            const double number = value.toDouble();
            if (!value.isDouble() || std::trunc(number) != number
                || number < std::numeric_limits<int>::min() || number > std::numeric_limits<int>::max())
                return invalid(key, QStringLiteral("must be a whole number in range"));
            break;
        }
        case QMetaType::Double:
            if (!value.isDouble()) return invalid(key, QStringLiteral("must be a number"));
            break;
        default:
            return invalid(key, QStringLiteral("is not a detection field for this watch"));
        }
    }

    // A JSON config's oneFrame value is explicit for crossings.
    if (watch == Watch::MoonShadows && fields.contains(QStringLiteral("oneFrame")))
        fields.insert(QStringLiteral("oneFrameSinceFeature49"), true);
    detection = readDetectionFields(fields.toVariantMap(), watch);
    const QString maskText = maskValue.toString().trimmed();
    if (!maskText.isEmpty())
    {
        detection.mask = DetectionMask::fromText(maskText.toStdString());
        if (detection.mask.empty() || !detection.mask.valid())
            return invalid(maskField, QStringLiteral("must contain a valid mask"));
    }
    if (const char* problem = detection.invalidSetting(false))
    {
        error = QString("Invalid config file %1. %2.").arg(configPath, QString::fromLatin1(problem));
        return false;
    }

    const QJsonValue captureSection = root.value(QStringLiteral("capture"));
    if (!captureSection.isUndefined() && !captureSection.isObject())
        return invalid(QStringLiteral("capture"), QStringLiteral("must be an object"));
    const QJsonObject capObj = captureSection.toObject();
    for (auto field = capObj.constBegin(); field != capObj.constEnd(); ++field)
    {
        const QString key = field.key();
        const QJsonValue value = field.value();
        if (!value.isDouble()) return invalid(key, QStringLiteral("must be a number"));
        if (key == QStringLiteral("historySeconds")) capture.historySeconds = value.toDouble();
        else if (key == QStringLiteral("postSeconds")) capture.postSeconds = value.toDouble();
        else if (key == QStringLiteral("maxPostSeconds")) capture.maxPostSeconds = value.toDouble();
        else if (key == QStringLiteral("memoryMiB"))
        {
            const int mib = value.toInt(-1);
            if (mib < 16 || mib > 65536) return invalid(key, QStringLiteral("must be a whole number between 16 and 65536"));
            capture.memoryBytes = static_cast<size_t>(mib) * kMiB;
        }
        else if (key == QStringLiteral("diskReserveGiB"))
        {
            const int gib = value.toInt(-1);
            if (gib < 0 || gib > 100000) return invalid(key, QStringLiteral("must be a whole number between 0 and 100000"));
            capture.diskReserveBytes = static_cast<uint64_t>(gib) * kGiB;
        }
        else return invalid(key, QStringLiteral("is not a capture field"));
    }
    if (const char* problem = capture.invalidSetting(false))
    {
        error = QString("Invalid config file %1. %2.").arg(configPath, QString::fromLatin1(problem));
        return false;
    }
    return true;
}

void scanDirectory(const QDir& rootDir, const QDir& currentDir, bool recursive, const QString& excludeOutputKey,
    std::set<QString>& seenKeys, std::vector<DiscoveredRecording>& recordingsOut, QStringList& warningsOut)
{
    const QString currentKey = normalizePathKey(currentDir.absolutePath());
    if (isSameOrSubpath(currentKey, excludeOutputKey))
        return;

    if (currentDir.absolutePath() != rootDir.absolutePath() && isSeleneWatchOutputDir(currentDir))
    {
        warningsOut << QString("Skipped SeleneWatch watch/clip folder: %1")
                           .arg(QDir::toNativeSeparators(currentDir.absolutePath()));
        return;
    }

    QFileInfoList entries = currentDir.entryInfoList(
        QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot,
        QDir::Name | QDir::IgnoreCase | QDir::DirsLast);

    for (const QFileInfo& info : entries)
    {
        if (info.isDir())
        {
            if (recursive)
            {
                scanDirectory(rootDir, QDir(info.absoluteFilePath()), true, excludeOutputKey,
                    seenKeys, recordingsOut, warningsOut);
            }
            continue;
        }
        if (!info.isFile() || !hasSupportedExtension(info))
            continue;

        const QString key = normalizePathKey(info.absoluteFilePath());
        if (isSameOrSubpath(key, excludeOutputKey))
            continue;
        if (!seenKeys.insert(key).second)
            continue;

        recordingsOut.push_back(DiscoveredRecording{
            QDir::cleanPath(info.absoluteFilePath()),
            rootDir.relativeFilePath(info.absoluteFilePath())
        });
    }
}

} // namespace

QString cliUsageText()
{
    return QStringLiteral(
        "SeleneWatchCli — Offline recording scanner for SeleneWatch\n"
        "\n"
        "Usage:\n"
        "  SeleneWatchCli scan <file-or-folder>... [options]\n"
        "  SeleneWatchCli tune <file-or-folder>... [options]\n"
        "  SeleneWatchCli inspect <file-or-folder>... [--recursive]\n"
        "  SeleneWatchCli profiles [--watch <watch>]\n"
        "  SeleneWatchCli live --code <code> <question>...\n"
        "  SeleneWatchCli --help | --version\n"
        "\n"
        "Commands:\n"
        "  scan      Run detection on one or more .ser/.avi recordings or folders.\n"
        "  tune      Only measure the noise level, and print the K that stays just above it.\n"
        "  inspect   List recording metadata as JSON without running detection.\n"
        "  profiles  List named detection profiles saved in the SeleneWatch GUI.\n"
        "  live      Experimental. Ask the open SeleneWatch window, or change its settings before a\n"
        "            watch. The code comes from the window's Ask my agent. 'live help' lists the rest.\n"
        "\n"
        "Watch & Input Options:\n"
        "  -w, --watch <name>         Watch: flashes (moon-flashes), crossings (shadows/transits),\n"
        "                             sky, or sky-slow. Default: flashes.\n"
        "  -r, --recursive            Scan folders recursively (skips --output and existing\n"
        "                             SeleneWatch watch/clip folders containing event.txt/session.txt).\n"
        "  --input-list <file.json>    Add paths from a UTF-8 JSON array of strings.\n"
        "  -o, --output <dir>         Output directory for batch reports and full-mode watch folders.\n"
        "  --scan-only                Report candidates without writing .ser clips, overviews, or\n"
        "                             per-recording watch folders.\n"
        "  --keep-empty               In full mode, keep watch folders for 0-candidate recordings.\n"
        "  --stop-file <path>          Stop a scan between recordings when this file appears.\n"
        "  --resume, --skip-existing  Reuse completed, unchanged recordings when settings\n"
        "                             match the batch checkpoint. Retry failed recordings.\n"
        "  --fallback-fps <fps>       Nominal FPS when a recording lacks timestamps/rate (default: 30).\n"
        "  --no-clip-video            In full mode, save the evidence of each clip (report, pictures,\n"
        "                             measurements) without a .ser copy of its frames. Keep the recording.\n"
        "  --clip-video               Save the .ser of each clip (default; overrides --use-saved).\n"
        "  --faint-search             Flashes and sky, full mode: also list flashes or meteors too faint for\n"
        "                             the detector, and save a clip of each (experimental).\n"
        "  --point-width <px>         Flashes, full mode: how wide a point of light is in the recording (full\n"
        "                             width at half height, 1-50). Used by --faint-search and the check for\n"
        "                             sensor hits, and by --auto-tune-patch in every mode. Without it, both\n"
        "                             assume 5.5 px.\n"
        "  --no-lunar-solve           Skip offline NASA lunar plate solving on Flash Analysis pages.\n"
        "  --no-warmup                Disable the initial detector learning period (Feature-52).\n"
        "\n"
        "Settings Base (read-only; at most one):\n"
        "  --use-saved                Start from the saved GUI settings for --watch.\n"
        "  --profile <name>           Start from a named GUI detection profile for --watch.\n"
        "  --config <file.json>       Start from a JSON config file.\n"
        "\n"
        "Detection & Object Overrides:\n"
        "  --k, --sigma <value>       Threshold K in noise units. With --auto-tune-k, only for a recording\n"
        "                             whose noise cannot be measured.\n"
        "  --min-pixels <n>           Minimum connected patch area in pixels.\n"
        "  --max-pixels <n>           Maximum patch area (dark patch max for crossings).\n"
        "  --max-box-ratio <r>        Maximum bounding-box / pixel-count ratio.\n"
        "  --enhanced-shadows / --no-enhanced-shadows  Experimental motion check (crossings, enables stabilization).\n"
        "  --enhanced-flashes / --no-enhanced-flashes  Experimental spatial fits (Flashes only).\n"
        "  --min-flash-score N       Minimum fit score (default 20, independent of K).\n"
        "  --one-frame / --two-frame  Trigger on one passing frame or two consecutive frames.\n"
        "  --ref-time <sec>           Background reference learning time constant (seconds).\n"
        "  --min-noise-adu <adu>      Minimum per-pixel noise floor in ADU.\n"
        "  --ignore-above <0..1>      Flashes only: ignore background brighter than this share.\n"
        "  --ignore-margin <px>       Flashes only: also ignore this many pixels around it (0-30, default 8).\n"
        "  --darkening-share <0..1>   Crossings only: large-darkening frame share (0 = off).\n"
        "  --stabilize / --no-stabilize     Moon only: enable/disable shift stabilization (starts on for flashes).\n"
        "  --filter-lunar-artifacts / --keep-lunar-artifacts\n"
        "                             Crossings only: discard (default), or save and label patches explained by\n"
        "                             the view's edge, the lunar limb or ground moved by the seeing.\n"
        "  --brightening-share <0..1>       Sky only: large-brightening frame share.\n"
        "  --release-seconds <sec>          Sky only: release persistent patches after N seconds.\n"
        "  --star-drift / --no-star-drift   Sky only: enable/disable star-drift compensation.\n"
        "  --mask <text-or-file>            Camera-fixed mask text or path to mask file (any watch).\n"
        "\n"
        "Auto-Tune Options:\n"
        "  --auto-tune-k              Measure each recording's noise level and scan it with a K just above it.\n"
        "                             Flashes and other events in the recording do not raise K.\n"
        "  --auto-tune-patch          Flashes: also choose --min-pixels (4-8) for the faintest flash.\n"
        "  --auto-tune-seconds <sec>  Measurement span after background learning (default: 20).\n"
        "  --tune-once                Measure the first recording that is long enough and use its\n"
        "                             values for the batch.\n"
        "  --tune-from <file>         Measure a reference recording and use its values for the batch.\n"
        "  --k-from <file.json>       Reuse each unchanged recording's measured values from a prior\n"
        "                             batch_summary.json, without measuring those files again.\n"
        "\n"
        "Clip & Output Controls:\n"
        "  --history-seconds <sec>    Pre-trigger ring history (seconds).\n"
        "  --post-seconds <sec>       Quiet tail after last trigger (seconds).\n"
        "  --max-post-seconds <sec>   Maximum clip tail length (seconds).\n"
        "  --memory-mib <mib>         Shared RAM ceiling in MiB (16..65536).\n"
        "  --disk-reserve-gib <gib>   Minimum free disk space reserve in GiB (0..100000).\n"
        "  -q, --quiet                Suppress per-recording progress lines.\n"
        "  --json                     Print final batch_summary.json to stdout.\n"
        "\n"
        "Exit Codes:\n"
        "  0  Completed cleanly (all recordings ok or skipped).\n"
        "  1  One or more recordings failed to open/process, or output write failed.\n"
        "  2  Invalid command-line arguments.\n"
        "  4  Stopped between recordings. Completed results were saved.\n");
}

std::optional<Watch> parseWatchName(const QString& text)
{
    const QString key = text.trimmed().toLower();
    if (key == QStringLiteral("flashes") || key == QStringLiteral("moon-flashes") || key == QStringLiteral("moon_flashes"))
        return Watch::MoonFlashes;
    if (key == QStringLiteral("crossings") || key == QStringLiteral("shadows") || key == QStringLiteral("transits")
        || key == QStringLiteral("moon-shadows") || key == QStringLiteral("moon_shadows"))
        return Watch::MoonShadows;
    if (key == QStringLiteral("sky") || key == QStringLiteral("sky-fast") || key == QStringLiteral("sky_fast"))
        return Watch::Sky;
    if (key == QStringLiteral("sky-slow") || key == QStringLiteral("sky_slow"))
        return Watch::SkySlow;
    return std::nullopt;
}

bool parseCliArguments(const QStringList& args, CliOptions& out, QString& error)
{
    out = CliOptions{};
    error.clear();

    if (args.size() <= 1)
    {
        out.command = CliCommand::Help;
        return true;
    }

    int idx = 1;
    const QString first = args[idx];
    if (first == QStringLiteral("--help") || first == QStringLiteral("-h") || first == QStringLiteral("help"))
    {
        out.command = CliCommand::Help;
        return true;
    }
    if (first == QStringLiteral("--version") || first == QStringLiteral("-v") || first == QStringLiteral("version"))
    {
        out.command = CliCommand::Version;
        return true;
    }

    if (first == QStringLiteral("scan") || first == QStringLiteral("detect") || first == QStringLiteral("analyze"))
    {
        out.command = CliCommand::Scan;
        ++idx;
    }
    else if (first == QStringLiteral("tune"))
    {
        out.command = CliCommand::Tune;
        out.autoTuneK = true;
        ++idx;
    }
    else if (first == QStringLiteral("inspect"))
    {
        out.command = CliCommand::Inspect;
        ++idx;
    }
    else if (first == QStringLiteral("profiles"))
    {
        out.command = CliCommand::Profiles;
        ++idx;
    }
    else if (first == QStringLiteral("live"))
    {
        out.command = CliCommand::Live;
        out.liveArgs = args.mid(2);
        const auto code = out.liveArgs.indexOf(QStringLiteral("--code"));
        if (code < 0 || code + 1 >= out.liveArgs.size())
        {
            error = "live needs --code with the code from the prompt that Ask my agent gives in the SeleneWatch window.";
            return false;
        }
        out.liveCode = out.liveArgs[code + 1];
        out.liveArgs.remove(code, 2);
        return true;
    }
    else
    {
        error = QString("Unknown command: %1. Use 'scan', 'tune', 'inspect', 'profiles', 'live', or --help.").arg(first);
        return false;
    }

    bool positionalOnly = false;
    auto needValue = [&](const QString& flag, QString& valueOut) -> bool {
        if (idx + 1 >= args.size())
        {
            error = QString("Missing value for %1").arg(flag);
            return false;
        }
        valueOut = args[++idx];
        return true;
    };

    for (; idx < args.size(); ++idx)
    {
        const QString arg = args[idx];
        if (!positionalOnly && arg == QStringLiteral("--"))
        {
            positionalOnly = true;
            continue;
        }
        if (positionalOnly || !arg.startsWith('-'))
        {
            out.inputs << arg;
            continue;
        }

        // Split --flag=value form cleanly when present.
        QString flag = arg;
        std::optional<QString> inlineVal;
        if (arg.startsWith(QStringLiteral("--")))
        {
            const qsizetype eq = arg.indexOf('=');
            if (eq > 2)
            {
                flag = arg.left(eq);
                inlineVal = arg.mid(eq + 1);
            }
        }
        auto takeValue = [&](QString& valueOut) -> bool {
            if (inlineVal)
            {
                valueOut = *inlineVal;
                return true;
            }
            return needValue(flag, valueOut);
        };
        auto rejectInline = [&]() -> bool {
            if (inlineVal)
            {
                error = QString("Option %1 does not take a value").arg(flag);
                return false;
            }
            return true;
        };

        QString val;
        if (flag == QStringLiteral("-h") || flag == QStringLiteral("--help"))
        {
            out.command = CliCommand::Help;
            return true;
        }
        else if (flag == QStringLiteral("-v") || flag == QStringLiteral("--version"))
        {
            out.command = CliCommand::Version;
            return true;
        }
        else if (flag == QStringLiteral("-r") || flag == QStringLiteral("--recursive"))
        {
            if (!rejectInline()) return false;
            out.recursive = true;
        }
        else if (flag == QStringLiteral("-w") || flag == QStringLiteral("--watch"))
        {
            if (!takeValue(val)) return false;
            const auto parsed = parseWatchName(val);
            if (!parsed)
            {
                error = QString("Unknown watch '%1'. Expected: flashes, crossings, sky, or sky-slow.").arg(val);
                return false;
            }
            out.watch = *parsed;
            out.watchExplicit = true;
        }
        else if (flag == QStringLiteral("-o") || flag == QStringLiteral("--output"))
        {
            if (!takeValue(val)) return false;
            out.outputDir = val;
        }
        else if (flag == QStringLiteral("--input-list"))
        {
            if (!takeValue(val)) return false;
            QFile list(val);
            if (!list.open(QIODevice::ReadOnly))
            {
                error = QString("Could not read input list %1: %2").arg(val, list.errorString());
                return false;
            }
            const auto paths = QJsonDocument::fromJson(list.readAll());
            if (!paths.isArray())
            {
                error = QString("Input list %1 must be a JSON array of path strings.").arg(val);
                return false;
            }
            const QDir base(QFileInfo(list).absolutePath());
            for (const auto& entry : paths.array())
            {
                const QString path = entry.toString();
                if (path.trimmed().isEmpty() || path.contains(QChar::Null))
                {
                    error = QString("Input list %1 contains an invalid path.").arg(val);
                    return false;
                }
                out.inputs << base.absoluteFilePath(path);
            }
        }
        else if (flag == QStringLiteral("--stop-file"))
        {
            if (!takeValue(val)) return false;
            if (val.trimmed().isEmpty())
            {
                error = QStringLiteral("--stop-file needs a path.");
                return false;
            }
            out.stopFile = val;
        }
        else if (flag == QStringLiteral("--scan-only"))
        {
            if (!rejectInline()) return false;
            out.scanOnly = true;
        }
        else if (flag == QStringLiteral("--keep-empty"))
        {
            if (!rejectInline()) return false;
            out.keepEmpty = true;
        }
        else if (flag == QStringLiteral("--resume") || flag == QStringLiteral("--skip-existing"))
        {
            if (!rejectInline()) return false;
            out.resume = true;
        }
        else if (flag == QStringLiteral("--clip-video") || flag == QStringLiteral("--no-clip-video"))
        {
            if (!rejectInline()) return false;
            out.clipVideo = flag == QStringLiteral("--clip-video");
        }
        else if (flag == QStringLiteral("--faint-search"))
        {
            if (!rejectInline()) return false;
            out.faintSearch = true;
        }
        else if (flag == QStringLiteral("--no-lunar-solve"))
        {
            if (!rejectInline()) return false;
            out.noLunarSolve = true;
        }
        else if (flag == QStringLiteral("--no-warmup"))
        {
            if (!rejectInline()) return false;
            out.noWarmup = true;
        }
        else if (flag == QStringLiteral("--fallback-fps"))
        {
            if (!takeValue(val) || !parseDoubleArg(flag, val, out.fallbackFps, error)) return false;
            if (out.fallbackFps < 1.0)
            {
                error = QStringLiteral("--fallback-fps must be at least 1.0");
                return false;
            }
        }
        else if (flag == QStringLiteral("-q") || flag == QStringLiteral("--quiet"))
        {
            if (!rejectInline()) return false;
            out.quiet = true;
        }
        else if (flag == QStringLiteral("--json"))
        {
            if (!rejectInline()) return false;
            out.jsonStdout = true;
        }
        else if (flag == QStringLiteral("--use-saved"))
        {
            if (!rejectInline()) return false;
            out.useSaved = true;
        }
        else if (flag == QStringLiteral("--profile"))
        {
            if (!takeValue(val)) return false;
            out.profileName = val;
        }
        else if (flag == QStringLiteral("--config"))
        {
            if (!takeValue(val)) return false;
            out.configPath = val;
        }
        else if (flag == QStringLiteral("--k") || flag == QStringLiteral("--sigma"))
        {
            double v = 0;
            if (!takeValue(val) || !parseDoubleArg(flag, val, v, error)) return false;
            out.sigma = v;
        }
        else if (flag == QStringLiteral("--min-pixels"))
        {
            int v = 0;
            if (!takeValue(val) || !parseIntArg(flag, val, v, error)) return false;
            out.minPixels = v;
        }
        else if (flag == QStringLiteral("--max-pixels"))
        {
            int v = 0;
            if (!takeValue(val) || !parseIntArg(flag, val, v, error)) return false;
            out.maxPixels = v;
        }
        else if (flag == QStringLiteral("--max-box-ratio"))
        {
            double v = 0;
            if (!takeValue(val) || !parseDoubleArg(flag, val, v, error)) return false;
            out.maxBoxRatio = v;
        }
        else if (flag == "--enhanced-flashes" || flag == "--no-enhanced-flashes")
        {
            if (!rejectInline()) return false;
            out.enhancedFlashes = flag == "--enhanced-flashes";
        }
        else if (flag == "--enhanced-shadows" || flag == "--no-enhanced-shadows")
        {
            if (!rejectInline()) return false;
            out.enhancedShadows = flag == "--enhanced-shadows";
        }
        else if (flag == "--point-width")
        {
            double v = 0;
            if (!takeValue(val) || !parseDoubleArg(flag, val, v, error)) return false;
            if (v < 1 || v > 50)
            {
                error = "--point-width must be from 1 to 50 pixels.";
                return false;
            }
            out.pointWidthPixels = v;
        }
        else if (flag == "--min-flash-score")
        {
            double v = 0;
            if (!takeValue(val) || !parseDoubleArg(flag, val, v, error)) return false;
            out.minFlashScore = v;
        }
        else if (flag == QStringLiteral("--one-frame"))
        {
            if (!rejectInline()) return false;
            out.oneFrame = true;
        }
        else if (flag == QStringLiteral("--two-frame"))
        {
            if (!rejectInline()) return false;
            out.oneFrame = false;
        }
        else if (flag == QStringLiteral("--ref-time"))
        {
            double v = 0;
            if (!takeValue(val) || !parseDoubleArg(flag, val, v, error)) return false;
            out.refTimeSeconds = v;
        }
        else if (flag == QStringLiteral("--min-noise-adu"))
        {
            double v = 0;
            if (!takeValue(val) || !parseDoubleArg(flag, val, v, error)) return false;
            out.minNoiseAdu = v;
        }
        else if (flag == QStringLiteral("--ignore-above"))
        {
            double v = 0;
            if (!takeValue(val) || !parseDoubleArg(flag, val, v, error)) return false;
            out.ignoreAboveShare = v;
        }
        else if (flag == QStringLiteral("--ignore-margin"))
        {
            int v = 0;
            if (!takeValue(val) || !parseIntArg(flag, val, v, error)) return false;
            out.ignoreMarginPixels = v;
        }
        else if (flag == QStringLiteral("--darkening-share"))
        {
            double v = 0;
            if (!takeValue(val) || !parseDoubleArg(flag, val, v, error)) return false;
            out.darkeningShare = v;
        }
        else if (flag == QStringLiteral("--stabilize"))
        {
            if (!rejectInline()) return false;
            out.stabilizeDetection = true;
        }
        else if (flag == QStringLiteral("--filter-lunar-artifacts") || flag == QStringLiteral("--keep-lunar-artifacts"))
        {
            if (!rejectInline()) return false;
            out.filterLunarArtifacts = flag == QStringLiteral("--filter-lunar-artifacts");
        }
        else if (flag == QStringLiteral("--no-stabilize"))
        {
            if (!rejectInline()) return false;
            out.stabilizeDetection = false;
        }
        else if (flag == QStringLiteral("--brightening-share"))
        {
            double v = 0;
            if (!takeValue(val) || !parseDoubleArg(flag, val, v, error)) return false;
            out.brighteningShare = v;
        }
        else if (flag == QStringLiteral("--release-seconds"))
        {
            double v = 0;
            if (!takeValue(val) || !parseDoubleArg(flag, val, v, error)) return false;
            out.releaseSeconds = v;
        }
        else if (flag == QStringLiteral("--star-drift"))
        {
            if (!rejectInline()) return false;
            out.compensateStarDrift = true;
        }
        else if (flag == QStringLiteral("--no-star-drift"))
        {
            if (!rejectInline()) return false;
            out.compensateStarDrift = false;
        }
        else if (flag == QStringLiteral("--mask"))
        {
            if (!takeValue(val)) return false;
            out.maskSpec = val;
        }
        else if (flag == QStringLiteral("--auto-tune-k"))
        {
            if (!rejectInline()) return false;
            out.autoTuneK = true;
        }
        else if (flag == QStringLiteral("--auto-tune-patch"))
        {
            if (!rejectInline()) return false;
            out.autoTunePatch = true;
            out.autoTuneK = true;
        }
        else if (flag == QStringLiteral("--auto-tune-seconds"))
        {
            if (!takeValue(val) || !parseDoubleArg(flag, val, out.autoTuneSeconds, error)) return false;
            if (out.autoTuneSeconds <= 0.0)
            {
                error = QStringLiteral("--auto-tune-seconds must be positive");
                return false;
            }
        }
        else if (flag == QStringLiteral("--tune-once"))
        {
            if (!rejectInline()) return false;
            out.tuneOnce = true;
            out.autoTuneK = true;
        }
        else if (flag == QStringLiteral("--tune-from"))
        {
            if (!takeValue(val)) return false;
            out.tuneFromPath = val;
            out.autoTuneK = true;
        }
        else if (flag == QStringLiteral("--k-from"))
        {
            if (!takeValue(val)) return false;
            if (val.trimmed().isEmpty())
            {
                error = QStringLiteral("--k-from needs a path.");
                return false;
            }
            out.kFromPath = val;
        }
        else if (flag == QStringLiteral("--history-seconds"))
        {
            double v = 0;
            if (!takeValue(val) || !parseDoubleArg(flag, val, v, error)) return false;
            out.historySeconds = v;
        }
        else if (flag == QStringLiteral("--post-seconds"))
        {
            double v = 0;
            if (!takeValue(val) || !parseDoubleArg(flag, val, v, error)) return false;
            out.postSeconds = v;
        }
        else if (flag == QStringLiteral("--max-post-seconds"))
        {
            double v = 0;
            if (!takeValue(val) || !parseDoubleArg(flag, val, v, error)) return false;
            out.maxPostSeconds = v;
        }
        else if (flag == QStringLiteral("--memory-mib"))
        {
            int v = 0;
            if (!takeValue(val) || !parseIntArg(flag, val, v, error)) return false;
            if (v < 16 || v > 65536)
            {
                error = QStringLiteral("--memory-mib must be between 16 and 65536");
                return false;
            }
            out.memoryMiB = v;
        }
        else if (flag == QStringLiteral("--disk-reserve-gib"))
        {
            int v = 0;
            if (!takeValue(val) || !parseIntArg(flag, val, v, error)) return false;
            if (v < 0 || v > 100000)
            {
                error = QStringLiteral("--disk-reserve-gib must be between 0 and 100000");
                return false;
            }
            out.diskReserveGiB = v;
        }
        else
        {
            error = QString("Unknown option: %1").arg(flag);
            return false;
        }
    }

    const int baseSources = (out.useSaved ? 1 : 0) + (!out.profileName.isEmpty() ? 1 : 0) + (!out.configPath.isEmpty() ? 1 : 0);
    if (baseSources > 1)
    {
        error = QStringLiteral("Specify at most one of --use-saved, --profile, or --config.");
        return false;
    }

    if (out.command != CliCommand::Profiles && out.inputs.isEmpty())
    {
        error = QStringLiteral("No input recording or folder given.");
        return false;
    }
    if (out.command != CliCommand::Scan && !out.stopFile.isEmpty())
    {
        error = QStringLiteral("--stop-file applies only to 'scan'.");
        return false;
    }
    if (out.command != CliCommand::Scan && !out.kFromPath.isEmpty())
    {
        error = QStringLiteral("--k-from applies only to 'scan'.");
        return false;
    }
    if (out.command == CliCommand::Profiles && !out.inputs.isEmpty())
    {
        error = QStringLiteral("'profiles' does not accept input paths.");
        return false;
    }
    if (out.command == CliCommand::Tune && !out.tuneFromPath.isEmpty())
    {
        error = QStringLiteral("--tune-from applies only to 'scan'.");
        return false;
    }
    if (out.tuneOnce && !out.tuneFromPath.isEmpty())
    {
        error = QStringLiteral("Use either --tune-once or --tune-from, not both.");
        return false;
    }
    return true;
}

bool resolveCliSettings(const CliOptions& opts, DetectionSettings& detection, CaptureSettings& capture,
    QString& settingsSource, QString& error)
{
    error.clear();
    detection = defaultDetectionSettings(opts.watch);
    capture = defaultCaptureSettings(opts.watch);
    settingsSource = QString("defaults (%1)").arg(QString::fromLatin1(watchName(opts.watch)));

    if (opts.useSaved)
    {
        detection = savedDetectionSettings(opts.watch);
        capture = savedCaptureSettings(opts.watch);
        settingsSource = QString("saved GUI settings (%1)").arg(QString::fromLatin1(watchName(opts.watch)));
    }
    else if (!opts.profileName.isEmpty())
    {
        const auto profiles = loadSavedDetectionProfiles(opts.watch);
        const auto found = std::find_if(profiles.begin(), profiles.end(), [&](const SavedDetectionProfile& p) {
            return p.name.compare(opts.profileName, Qt::CaseInsensitive) == 0;
        });
        if (found == profiles.end())
        {
            error = QString("Saved profile '%1' was not found for watch '%2'.")
                        .arg(opts.profileName, QString::fromLatin1(watchName(opts.watch)));
            return false;
        }
        detection = found->settings;
        if (found->hasMask) detection.mask = found->mask;
        settingsSource = QString("saved profile '%1' (%2)").arg(found->name, QString::fromLatin1(watchName(opts.watch)));
    }
    else if (!opts.configPath.isEmpty())
    {
        if (!loadJsonConfig(opts.configPath, opts.watch, detection, capture, error)) return false;
        settingsSource = QString("config '%1' (%2)")
                             .arg(QFileInfo(opts.configPath).fileName(), QString::fromLatin1(watchName(opts.watch)));
    }

    // Reject watch-incompatible flags explicitly rather than silently ignoring them.
    if (opts.ignoreAboveShare && opts.watch != Watch::MoonFlashes)
    {
        error = QStringLiteral("--ignore-above is only valid for --watch flashes.");
        return false;
    }
    if (opts.faintSearch && opts.watch != Watch::MoonFlashes && opts.watch != Watch::Sky)
    {
        error = QStringLiteral("--faint-search is only valid for --watch flashes and --watch sky.");
        return false;
    }
    if (opts.autoTunePatch && opts.watch != Watch::MoonFlashes)
    {
        error = QStringLiteral("--auto-tune-patch is only valid for --watch flashes.");
        return false;
    }
    if (opts.pointWidthPixels && !opts.autoTunePatch
        && (opts.watch != Watch::MoonFlashes || opts.scanOnly || opts.command != CliCommand::Scan))
    {
        error = QStringLiteral("--point-width is for the evidence of flashes and for --auto-tune-patch. Use it with 'scan --watch flashes' "
            "and without --scan-only, or with --auto-tune-patch.");
        return false;
    }
    if (opts.faintSearch && (opts.scanOnly || opts.command != CliCommand::Scan))
    {
        error = QStringLiteral("--faint-search writes its list beside the evidence report. Use it with 'scan' and without --scan-only.");
        return false;
    }
    if (opts.ignoreMarginPixels && opts.watch != Watch::MoonFlashes)
    {
        error = QStringLiteral("--ignore-margin is only valid for --watch flashes.");
        return false;
    }
    if (opts.darkeningShare && opts.watch != Watch::MoonShadows)
    {
        error = QStringLiteral("--darkening-share is only valid for --watch crossings.");
        return false;
    }
    if ((opts.enhancedFlashes || opts.minFlashScore) && opts.watch != Watch::MoonFlashes)
    {
        error = QStringLiteral("Enhanced flash options are only valid for --watch flashes.");
        return false;
    }
    if (opts.enhancedShadows && opts.watch != Watch::MoonShadows)
    {
        error = QStringLiteral("Enhanced shadow options are only valid for --watch crossings.");
        return false;
    }
    if (opts.enhancedShadows == true && opts.stabilizeDetection == false)
    {
        error = QStringLiteral("--enhanced-shadows requires stabilization. Omit --no-stabilize.");
        return false;
    }
    if (opts.filterLunarArtifacts && opts.watch != Watch::MoonShadows)
    {
        error = QStringLiteral("Lunar artifact filtering is only available for the crossings watch.");
        return false;
    }
    if (opts.stabilizeDetection && watchTarget(opts.watch) != Target::Moon)
    {
        error = QStringLiteral("--stabilize / --no-stabilize is only valid for Moon watches (flashes or crossings).");
        return false;
    }
    if ((opts.brighteningShare || opts.releaseSeconds || opts.compensateStarDrift)
        && watchTarget(opts.watch) != Target::Sky)
    {
        error = QStringLiteral("--brightening-share, --release-seconds, and --star-drift are only valid for Sky watches.");
        return false;
    }

    // Apply explicit CLI overrides.
    if (opts.sigma) detection.sigma = *opts.sigma;
    if (opts.minPixels) detection.minPixels = *opts.minPixels;
    if (opts.maxPixels)
    {
        if (looksForFalls(opts.watch)) detection.maxDarkPixels = *opts.maxPixels;
        else detection.maxPixels = *opts.maxPixels;
    }
    if (opts.maxBoxRatio)
    {
        if (looksForFalls(opts.watch)) detection.maxDarkBoxRatio = *opts.maxBoxRatio;
        else detection.maxPatchBoxRatio = *opts.maxBoxRatio;
    }
    if (opts.oneFrame) detection.oneFrame = *opts.oneFrame;
    if (opts.enhancedFlashes) detection.enhancedFlashes = *opts.enhancedFlashes;
    if (opts.minFlashScore) detection.minFlashScore = *opts.minFlashScore;
    if (opts.refTimeSeconds) detection.referenceTimeConstantSeconds = *opts.refTimeSeconds;
    if (opts.minNoiseAdu) detection.minNoiseAdu = *opts.minNoiseAdu;
    if (opts.ignoreAboveShare) detection.ignoreAboveShare = *opts.ignoreAboveShare;
    if (opts.ignoreMarginPixels) detection.ignoreMarginPixels = *opts.ignoreMarginPixels;
    if (opts.darkeningShare) detection.darkeningShare = *opts.darkeningShare;
    if (opts.stabilizeDetection) detection.stabilizeDetection = *opts.stabilizeDetection;
    if (opts.enhancedShadows) detection.enhancedShadows = *opts.enhancedShadows;
    if (opts.stabilizeDetection == false) detection.enhancedShadows = false;
    if (opts.filterLunarArtifacts) detection.filterLunarArtifacts = *opts.filterLunarArtifacts;
    if (opts.brighteningShare) detection.brighteningShare = *opts.brighteningShare;
    if (opts.releaseSeconds) detection.releaseSeconds = *opts.releaseSeconds;
    if (opts.compensateStarDrift) detection.compensateStarDrift = *opts.compensateStarDrift;
    if (opts.maskSpec)
    {
        QString text = *opts.maskSpec;
        if (QFileInfo::exists(text) && QFileInfo(text).isFile())
        {
            QFile maskFile(text);
            if (!maskFile.open(QIODevice::ReadOnly | QIODevice::Text))
            {
                error = QString("Could not open mask file %1: %2").arg(text, maskFile.errorString());
                return false;
            }
            text = QString::fromUtf8(maskFile.readAll()).trimmed();
        }
        const DetectionMask mask = DetectionMask::fromText(text.toStdString());
        if (!mask.valid() || (!text.trimmed().isEmpty() && mask.empty()))
        {
            error = QString("Invalid --mask specification: %1").arg(*opts.maskSpec);
            return false;
        }
        detection.mask = mask;
    }

    detection = settingsForWatch(detection, opts.watch);
    if (const char* problem = detection.invalidSetting())
    {
        error = QString("Invalid detection settings. %1.").arg(QString::fromLatin1(problem));
        return false;
    }

    capture.target = watchTarget(opts.watch);
    if (opts.historySeconds) capture.historySeconds = *opts.historySeconds;
    if (opts.postSeconds) capture.postSeconds = *opts.postSeconds;
    if (opts.maxPostSeconds) capture.maxPostSeconds = *opts.maxPostSeconds;
    else if (opts.postSeconds && capture.maxPostSeconds < capture.postSeconds) capture.maxPostSeconds = capture.postSeconds;
    if (opts.memoryMiB) capture.memoryBytes = static_cast<size_t>(*opts.memoryMiB) * kMiB;
    if (opts.diskReserveGiB) capture.diskReserveBytes = static_cast<uint64_t>(*opts.diskReserveGiB) * kGiB;
    if (opts.clipVideo) capture.recordingClipVideo = *opts.clipVideo;
    if (const char* problem = capture.invalidSetting())
    {
        error = QString("Invalid capture settings. %1.").arg(QString::fromLatin1(problem));
        return false;
    }
    return true;
}

bool discoverRecordings(const QStringList& inputs, bool recursive, const QString& excludeOutputDir,
    std::vector<DiscoveredRecording>& recordingsOut, QStringList& warningsOut, QString& error)
{
    recordingsOut.clear();
    warningsOut.clear();
    error.clear();

    const QString excludeKey = excludeOutputDir.trimmed().isEmpty() ? QString() : normalizePathKey(excludeOutputDir);
    std::set<QString> seenKeys;

    for (const QString& rawInput : inputs)
    {
        const QFileInfo info(rawInput);
        if (!info.exists())
        {
            error = QString("Input path does not exist: %1").arg(rawInput);
            return false;
        }
        if (info.isFile())
        {
            if (!hasSupportedExtension(info))
            {
                error = QString("Unsupported input file '%1': SeleneWatch supports .ser and uncompressed .avi recordings.").arg(rawInput);
                return false;
            }
            const QString key = normalizePathKey(info.absoluteFilePath());
            if (seenKeys.insert(key).second)
            {
                recordingsOut.push_back(DiscoveredRecording{
                    QDir::cleanPath(info.absoluteFilePath()),
                    info.fileName()
                });
            }
        }
        else if (info.isDir())
        {
            const QDir rootDir(info.absoluteFilePath());
            scanDirectory(rootDir, rootDir, recursive, excludeKey, seenKeys, recordingsOut, warningsOut);
        }
        else
        {
            error = QString("Input path is neither a file nor a directory: %1").arg(rawInput);
            return false;
        }
    }

    std::sort(recordingsOut.begin(), recordingsOut.end(), [](const DiscoveredRecording& a, const DiscoveredRecording& b) {
        return QString::compare(a.absolutePath, b.absolutePath, Qt::CaseInsensitive) < 0;
    });
    return true;
}
