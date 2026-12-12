#pragma once

#include <QtCore/QSignalBlocker>
#include <QtWidgets/QCheckBox>

// Keep the same dependency in Preview and Batch scan. Only the initiating
// click should publish a settings change, with both checkboxes already set.
inline void linkShadowOption(QCheckBox* motion, QCheckBox* stabilize)
{
    motion->setObjectName("enhancedShadows");
    motion->setToolTip("Also look for faint shadows moving steadily across three aligned frames. "
        "Turns on Stabilize detection. Standard detection continues if alignment is lost. "
        "May add false triggers and processing time.");
    QObject::connect(motion, &QCheckBox::toggled, stabilize, [stabilize](bool on) {
        if (!on) return;
        const QSignalBlocker block(stabilize);
        stabilize->setChecked(true);
    });
    QObject::connect(stabilize, &QCheckBox::toggled, motion, [motion](bool on) {
        if (on) return;
        const QSignalBlocker block(motion);
        motion->setChecked(false);
    });
}
