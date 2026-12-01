#pragma once

#include "capture/event_clip.h"
#include <QtCore/QDir>

class LocalLunarSolver;

// Writes one offline research worksheet per localized lunar flash trigger from native frames.
// When localSolver is provided, reuses its loaded NASA maps and synthetic Moon cache across clips.
// The returned note describes any failure independently of the immutable SER evidence.
QString writeFlashPhotometry(const QDir& folder, const EventClip& clip, LocalLunarSolver* localSolver = nullptr);
