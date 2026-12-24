#include <QtQml/qqml.h>
#include <QtQml/qqmlmoduleregistration.h>

import pulse.controller;
import pulse.hotkeys;

// Register the exported types using the QML annotations on the module interfaces.
static const QQmlModuleRegistration registration("PulseClick", [] {
    qmlRegisterTypesAndRevisions<pulse::ButtonChannel, pulse::Controller, pulse::Hotkeys>("PulseClick", 1);
    qmlRegisterModule("PulseClick", 1, 0);
});
