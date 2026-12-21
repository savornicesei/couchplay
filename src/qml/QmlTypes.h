// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 CouchPlay Contributors

#pragma once

#include <QtQml/qqmlregistration.h>

#include "core/ApplicationController.h"
#include "core/AudioManager.h"
#include "core/DeviceManager.h"
#include "core/GamescopeInstance.h"
#include "core/HeroicConfigManager.h"
#include "core/HostStatus.h"
#include "core/MonitorManager.h"
#include "core/PairingSession.h"
#include "core/PlayerStore.h"
#include "core/PresetManager.h"
#include "core/SessionManager.h"
#include "core/SessionRunner.h"
#include "core/SettingsManager.h"
#include "core/SteamConfigManager.h"
#include "core/SteamShortcutManager.h"
#include "core/StreamManager.h"
#include "core/UpdateChecker.h"
#include "core/WindowManager.h"

// Keep QML names and singleton lifetime in the GUI; the runtime only exposes Qt meta-objects.
struct ApplicationControllerQml {
    Q_GADGET
    QML_FOREIGN(ApplicationController)
    QML_NAMED_ELEMENT(ApplicationController)
    QML_UNCREATABLE("Provided by the application")
};

struct AudioManagerQml {
    Q_GADGET
    QML_FOREIGN(AudioManager)
    QML_NAMED_ELEMENT(AudioManager)
};

struct DeviceManagerQml {
    Q_GADGET
    QML_FOREIGN(DeviceManager)
    QML_NAMED_ELEMENT(DeviceManager)
};

struct GamescopeInstanceQml {
    Q_GADGET
    QML_FOREIGN(GamescopeInstance)
    QML_NAMED_ELEMENT(GamescopeInstance)
};

struct HeroicConfigManagerQml {
    Q_GADGET
    QML_FOREIGN(HeroicConfigManager)
    QML_NAMED_ELEMENT(HeroicConfigManager)
};

struct HostStatusQml {
    Q_GADGET
    QML_FOREIGN(HostStatus)
    QML_NAMED_ELEMENT(HostStatus)
};

struct MonitorManagerQml {
    Q_GADGET
    QML_FOREIGN(MonitorManager)
    QML_NAMED_ELEMENT(MonitorManager)
};

struct PairingSessionQml {
    Q_GADGET
    QML_FOREIGN(PairingSession)
    QML_NAMED_ELEMENT(PairingSession)
};

struct PlayerStoreQml {
    Q_GADGET
    QML_FOREIGN(PlayerStore)
    QML_NAMED_ELEMENT(PlayerStore)
};

struct PresetManagerQml {
    Q_GADGET
    QML_FOREIGN(PresetManager)
    QML_NAMED_ELEMENT(PresetManager)
};

struct SessionManagerQml {
    Q_GADGET
    QML_FOREIGN(SessionManager)
    QML_NAMED_ELEMENT(SessionManager)
};

struct SessionRunnerQml {
    Q_GADGET
    QML_FOREIGN(SessionRunner)
    QML_NAMED_ELEMENT(SessionRunner)
};

struct SettingsManagerQml {
    Q_GADGET
    QML_FOREIGN(SettingsManager)
    QML_NAMED_ELEMENT(SettingsManager)
};

struct SteamConfigManagerQml {
    Q_GADGET
    QML_FOREIGN(SteamConfigManager)
    QML_NAMED_ELEMENT(SteamConfigManager)
};

struct SteamShortcutManagerQml {
    Q_GADGET
    QML_FOREIGN(SteamShortcutManager)
    QML_NAMED_ELEMENT(SteamShortcutManager)
};

struct StreamManagerQml {
    Q_GADGET
    QML_FOREIGN(StreamManager)
    QML_NAMED_ELEMENT(StreamManager)
};

struct UpdateCheckerQml {
    Q_GADGET
    QML_FOREIGN(UpdateChecker)
    QML_NAMED_ELEMENT(UpdateChecker)
};

struct WindowManagerQml {
    Q_GADGET
    QML_FOREIGN(WindowManager)
    QML_NAMED_ELEMENT(WindowManager)
    QML_SINGLETON
};
