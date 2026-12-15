#pragma once

#include "core/capture_settings.h"

#include <QtCore/QString>

#include <cstdint>
#include <functional>
#include <optional>

// Feature-17: single remembered output root and fixed subfolders underneath.
// Everything SeleneWatch writes lives under one root:
//   <root>/events/moon/
//   <root>/events/sky/
//   <root>/recordings/
//   <root>/timelapses/
inline constexpr int kCurrentSettingsVersion = 1;

// Ensures a shared journal or parent directory exists. May wait for competing writers.
[[nodiscard]] bool ensureOutputFolder(const QString& root);

// Claims a fresh directory, retrying collisions as name-2, name-3, ...
// May wait for a concurrent parent creation. Never call on the source thread.
[[nodiscard]] QString createUniqueOutputFolder(const QString& root, const QString& stamp, QString& error);

[[nodiscard]] QString eventsFolder(const QString& root, Target target);
[[nodiscard]] QString recordingsFolder(const QString& root);
[[nodiscard]] QString timelapsesFolder(const QString& root);

// Non-cloud-synced local default for first run (for example %USERPROFILE%\SeleneWatch).
[[nodiscard]] QString defaultOutputFolder();

// True when path appears to sit inside OneDrive, Dropbox, Google Drive, or iCloud Drive.
[[nodiscard]] bool isCloudSyncedPath(const QString& path);

// Validation outcome for an output root folder: drive presence, writability,
// free disk space, and whether the Disk reserve safety margin is satisfied.
struct OutputFolderCheck
{
    bool ok{false};
    bool mountMissing{false};
    bool folderMissing{false};
    bool notWritable{false};
    bool belowReserve{false};
    std::optional<uint64_t> freeBytes;
    QString error;
};

using FreeSpaceQuery = std::function<std::optional<uint64_t>(const QString& folder)>;

// Validates that root exists (or creates it when createFolder is true), can be
// written, and checks free space against reserveBytes. Never silently falls
// back to another drive or directory.
[[nodiscard]] OutputFolderCheck checkOutputFolder(const QString& root, uint64_t reserveBytes,
    bool createFolder = false, const FreeSpaceQuery& freeSpace = {});

// Migrates QSettings keys to kCurrentSettingsVersion (e.g., removing legacy
// Feature-14 recording/folder overrides).
void migrateOutputSettings();

// Single owner for output/* QSettings keys (Design-7).
[[nodiscard]] QString savedOutputFolder();
void saveOutputFolder(const QString& folder);
[[nodiscard]] bool legacyOutputNoticeShown();
void markLegacyOutputNoticeShown();
[[nodiscard]] QString savedLegacyRecordingFolder();
