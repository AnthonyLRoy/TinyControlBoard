#pragma once

#include "ble/BleServer.hpp"

#include "host/ble_gatt.h"
#include "host/ble_hs.h"
#include "host/ble_uuid.h"

#include <cstdint>
#include <functional>

namespace ble
{
namespace detail
{
    struct ServerContext
    {
        controlSystem::ActionProcessor *processor = nullptr;
        controlSystem::SystemState *state = nullptr;
        uint16_t connHandle = BLE_HS_CONN_HANDLE_NONE;
        uint16_t statusValHandle = 0;
        uint16_t nowPlayingValHandle = 0;
        uint16_t trackProgressValHandle = 0;
        uint16_t libraryValHandle = 0;
        uint16_t playlistResultValHandle = 0;
        volatile bool statusSubscribed = false;
        volatile bool nowPlayingSubscribed = false;
        volatile bool trackProgressSubscribed = false;
        volatile bool librarySubscribed = false;
        volatile bool playlistResultSubscribed = false;
        std::function<void(uint16_t, uint16_t)> onLibraryCommand;
        std::function<void(uint16_t, const uint8_t *, uint8_t)> onPlaylistCommand;
    };

    struct TrackProgressSnapshot
    {
        uint16_t elapsedSeconds;
        uint16_t durationSeconds;
        bool isPlaying;
    };

    extern ServerContext g_context;
    extern const char k_logTag[];

    const ble_gatt_svc_def *gattServices();
    const ble_uuid128_t &serviceUuid();
    TrackProgressSnapshot readTrackProgress(controlSystem::SystemState &state);
    void updateSubscription(uint16_t attrHandle, bool subscribed);
    void clearSubscriptions();
    void onSync();
    void startAdvertising();
    void startNotificationTask();

} // namespace detail
} // namespace ble
