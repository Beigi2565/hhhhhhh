#pragma once

#include <QString>

namespace masiauto {

struct CapabilityStatus {
    bool supported = false;
    QString name;
    QString detail;
};

struct CapabilityReport {
    CapabilityStatus screenCapture;
    CapabilityStatus mouseControl;
    CapabilityStatus keyboardControl;
    CapabilityStatus clipboardAccess;
    CapabilityStatus uiaBackground;
    CapabilityStatus parallelDesktop;
    CapabilityStatus processElevation;

    bool allCoreCapabilitiesAvailable() const;
    QString summaryText() const;
};

class CapabilityChecker {
public:
    static CapabilityReport probeAll();
    static CapabilityStatus probeScreenCapture();
    static CapabilityStatus probeMouseControl();
    static CapabilityStatus probeKeyboardControl();
    static CapabilityStatus probeClipboardAccess();
    static CapabilityStatus probeUiaBackground();
    static CapabilityStatus probeParallelDesktop();
    static CapabilityStatus probeProcessElevation();
};

} // namespace masiauto
