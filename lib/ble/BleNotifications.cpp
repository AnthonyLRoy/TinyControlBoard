#include "ble/BleServerInternal.hpp"

#include "app/SystemState.hpp"
#include "protocol/uartProtocol.hpp"

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "host/ble_hs.h"

#include <cstring>

namespace
{
    bool notifyBytes(uint16_t valHandle, const void *data, size_t len, const char *what)
    {
        auto &context = ble::detail::g_context;
        if (context.connHandle == BLE_HS_CONN_HANDLE_NONE || valHandle == 0)
            return false;

        os_mbuf *om = ble_hs_mbuf_from_flat(data, len);
        if (!om)
        {
            ESP_LOGW(ble::detail::k_logTag, "%s: ble_hs_mbuf_from_flat returned NULL",
                     what);
            return false;
        }

        const int rc = ble_gatts_notify_custom(context.connHandle, valHandle, om);
        if (rc != 0)
        {
            ESP_LOGW(ble::detail::k_logTag,
                     "%s notify failed: %d (conn=%u val=%u)",
                     what, rc, context.connHandle, valHandle);
        }
        return rc == 0;
    }

    bool pushStatusNotification()
    {
        auto *state = ble::detail::g_context.state;
        if (!state)
            return false;
        const auto powerState = static_cast<uint8_t>(state->powerState.load());
        const uint16_t bitmask = state->buttonLedBitmask.load();
        const uint8_t buf[3] = {
            powerState,
            static_cast<uint8_t>(bitmask & 0xFF),
            static_cast<uint8_t>((bitmask >> 8) & 0xFF),
        };
        const bool ok = notifyBytes(ble::detail::g_context.statusValHandle,
                                    buf, sizeof(buf), "status");
        if (ok)
        {
            ESP_LOGI(ble::detail::k_logTag,
                     "Status notification sent: powerState=%u bitmask=0x%04X",
                     powerState, bitmask);
        }
        return ok;
    }

    bool pushNowPlayingNotification()
    {
        auto *state = ble::detail::g_context.state;
        if (!state)
            return false;
        return notifyBytes(ble::detail::g_context.nowPlayingValHandle,
                           state->nowPlayingText, strlen(state->nowPlayingText),
                           "now-playing");
    }

    bool pushTrackProgressNotification()
    {
        auto *state = ble::detail::g_context.state;
        if (!state)
            return false;
        const auto progress = ble::detail::readTrackProgress(*state);
        const uint8_t buf[5] = {
            static_cast<uint8_t>(progress.elapsedSeconds & 0xFF),
            static_cast<uint8_t>(progress.elapsedSeconds >> 8),
            static_cast<uint8_t>(progress.durationSeconds & 0xFF),
            static_cast<uint8_t>(progress.durationSeconds >> 8),
            static_cast<uint8_t>(progress.isPlaying),
        };
        return notifyBytes(ble::detail::g_context.trackProgressValHandle,
                           buf, sizeof(buf), "track-progress");
    }

    void statusNotifyTask(void *)
    {
        auto &context = ble::detail::g_context;
        uint16_t lastBitmask = 0xFFFF;
        uint8_t lastPowerState = 0xFF;
        uint8_t lastNowPlayingVersion = 0xFF;
        uint8_t lastTrackProgressVersion = 0xFF;
        bool wasSubscribed = false;

        while (true)
        {
            vTaskDelay(pdMS_TO_TICKS(200));

            if (!context.state
                || !(context.statusSubscribed
                     || context.nowPlayingSubscribed
                     || context.trackProgressSubscribed))
            {
                continue;
            }

            if (!wasSubscribed)
            {
                wasSubscribed = true;
                vTaskDelay(pdMS_TO_TICKS(100));
                lastBitmask = 0xFFFF;
                lastPowerState = 0xFF;
                lastNowPlayingVersion = 0xFF;
                lastTrackProgressVersion = 0xFF;
                ESP_LOGI(ble::detail::k_logTag,
                         "Subscription confirmed — sending initial status");
            }

            const auto powerState =
                static_cast<uint8_t>(context.state->powerState.load());
            const uint16_t bitmask = context.state->buttonLedBitmask.load();
            const uint8_t nowPlayingVersion =
                context.state->nowPlayingVersion.load(std::memory_order_acquire);
            const uint8_t trackProgressVersion =
                context.state->trackProgressVersion.load(std::memory_order_acquire);

            if (context.statusSubscribed
                && (powerState != lastPowerState || bitmask != lastBitmask))
            {
                ESP_LOGI(ble::detail::k_logTag,
                         "Pushing status: powerState=%u bitmask=0x%04X",
                         powerState, bitmask);
                if (pushStatusNotification())
                {
                    lastPowerState = powerState;
                    lastBitmask = bitmask;
                }
            }

            if (context.nowPlayingSubscribed
                && nowPlayingVersion != lastNowPlayingVersion)
            {
                ESP_LOGI(ble::detail::k_logTag, "Pushing now-playing: %s",
                         context.state->nowPlayingText);
                if (pushNowPlayingNotification())
                    lastNowPlayingVersion = nowPlayingVersion;
            }

            if (context.trackProgressSubscribed
                && trackProgressVersion != lastTrackProgressVersion)
            {
                if (pushTrackProgressNotification())
                    lastTrackProgressVersion = trackProgressVersion;
            }

            if (!(context.statusSubscribed
                  || context.nowPlayingSubscribed
                  || context.trackProgressSubscribed))
            {
                wasSubscribed = false;
            }
        }
    }
}

namespace ble
{
namespace detail
{
    TrackProgressSnapshot readTrackProgress(controlSystem::SystemState &state)
    {
        TrackProgressSnapshot snapshot{};
        do
        {
            while (state.trackProgressUpdating.load(std::memory_order_acquire))
            {
            }
            snapshot.elapsedSeconds =
                state.trackElapsedSeconds.load(std::memory_order_relaxed);
            snapshot.durationSeconds =
                state.trackDurationSeconds.load(std::memory_order_relaxed);
            snapshot.isPlaying =
                state.trackIsPlaying.load(std::memory_order_relaxed);
        } while (state.trackProgressUpdating.load(std::memory_order_acquire));
        return snapshot;
    }

    void startNotificationTask()
    {
        xTaskCreate(statusNotifyTask, "ble_status", 4096, nullptr, 3, nullptr);
    }
} // namespace detail

void notifyLibraryEntry(const UartMessage &rMsg)
{
    uint8_t buf[protocol::k_libraryEntryMaxPayloadSize];
    buf[0] = rMsg.libraryEntryType;
    buf[1] = static_cast<uint8_t>(rMsg.libraryEntryIndex & 0xFF);
    buf[2] = static_cast<uint8_t>(rMsg.libraryEntryIndex >> 8);
    buf[3] = static_cast<uint8_t>(rMsg.libraryEntryTotal & 0xFF);
    buf[4] = static_cast<uint8_t>(rMsg.libraryEntryTotal >> 8);
    buf[5] = rMsg.libraryEntryNameLen;
    memcpy(buf + 6, rMsg.libraryEntryName, rMsg.libraryEntryNameLen);

    uint8_t offset = 6 + rMsg.libraryEntryNameLen;
    buf[offset] = rMsg.libraryEntryAlbumLen;
    memcpy(buf + offset + 1, rMsg.libraryEntryAlbum, rMsg.libraryEntryAlbumLen);
    offset += 1 + rMsg.libraryEntryAlbumLen;

    buf[offset] = rMsg.libraryEntryArtHashLen;
    memcpy(buf + offset + 1, rMsg.libraryEntryArtHash,
           rMsg.libraryEntryArtHashLen);
    offset += 1 + rMsg.libraryEntryArtHashLen;

    notifyBytes(detail::g_context.libraryValHandle, buf, offset, "library-entry");
}

void notifyPlaylistResult(const UartMessage &rMsg)
{
    uint8_t buf[1 + protocol::k_maxLibraryNameLen];
    buf[0] = rMsg.playlistResultOk ? 1 : 0;
    memcpy(buf + 1, rMsg.playlistResultMessage, rMsg.playlistResultMessageLen);

    notifyBytes(detail::g_context.playlistResultValHandle, buf,
                1 + rMsg.playlistResultMessageLen, "playlist-result");
}
} // namespace ble
