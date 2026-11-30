#pragma once

#include "capture/event_clip.h"
#include <QtCore/QDir>

// Writes one offline research worksheet per localized lunar flash trigger from native frames.
// The returned note describes any failure independently of the immutable SER evidence.
QString writeFlashPhotometry(const QDir& folder, const EventClip& clip);
