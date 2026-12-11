#include "ble/BleServerInternal.hpp"

#include "app/SystemState.hpp"
#include "app/actionProcessor.hpp"
#include "protocol/uartProtocol.hpp"

#include "esp_log.h"
#include "os/os_mbuf.h"

#include <cstring>

namespace
{
    const ble_uuid128_t k_svcUuid =
        BLE_UUID128_INIT(0x0e, 0x9d, 0x8c, 0x7b, 0x6a, 0x5f, 0x3e, 0x1d,
                         0x2c, 0x4b, 0x9a, 0x8f, 0x7d, 0x6e, 0x5c, 0x4a);

    const ble_uuid128_t k_cmdChrUuid =
        BLE_UUID128_INIT(0x01, 0x9d, 0x8c, 0x7b, 0x6a, 0x5f, 0x3e, 0x1d,
                         0x2c, 0x4b, 0x9a, 0x8f, 0x7d, 0x6e, 0x5c, 0x4a);

    const ble_uuid128_t k_statusChrUuid =
        BLE_UUID128_INIT(0x02, 0x9d, 0x8c, 0x7b, 0x6a, 0x5f, 0x3e, 0x1d,
                         0x2c, 0x4b, 0x9a, 0x8f, 0x7d, 0x6e, 0x5c, 0x4a);

    const ble_uuid128_t k_nowPlayingChrUuid =
        BLE_UUID128_INIT(0x03, 0x9d, 0x8c, 0x7b, 0x6a, 0x5f, 0x3e, 0x1d,
                         0x2c, 0x4b, 0x9a, 0x8f, 0x7d, 0x6e, 0x5c, 0x4a);

    const ble_uuid128_t k_trackProgressChrUuid =
        BLE_UUID128_INIT(0x04, 0x9d, 0x8c, 0x7b, 0x6a, 0x5f, 0x3e, 0x1d,
                         0x2c, 0x4b, 0x9a, 0x8f, 0x7d, 0x6e, 0x5c, 0x4a);

    const ble_uuid128_t k_libraryChrUuid =
        BLE_UUID128_INIT(0x05, 0x9d, 0x8c, 0x7b, 0x6a, 0x5f, 0x3e, 0x1d,
                         0x2c, 0x4b, 0x9a, 0x8f, 0x7d, 0x6e, 0x5c, 0x4a);

    const ble_uuid128_t k_libraryCmdChrUuid =
        BLE_UUID128_INIT(0x06, 0x9d, 0x8c, 0x7b, 0x6a, 0x5f, 0x3e, 0x1d,
                         0x2c, 0x4b, 0x9a, 0x8f, 0x7d, 0x6e, 0x5c, 0x4a);

    const ble_uuid128_t k_playlistCmdChrUuid =
        BLE_UUID128_INIT(0x07, 0x9d, 0x8c, 0x7b, 0x6a, 0x5f, 0x3e, 0x1d,
                         0x2c, 0x4b, 0x9a, 0x8f, 0x7d, 0x6e, 0x5c, 0x4a);

    const ble_uuid128_t k_playlistResultChrUuid =
        BLE_UUID128_INIT(0x08, 0x9d, 0x8c, 0x7b, 0x6a, 0x5f, 0x3e, 0x1d,
                         0x2c, 0x4b, 0x9a, 0x8f, 0x7d, 0x6e, 0x5c, 0x4a);

    int cmdChrAccess(uint16_t conn, uint16_t attr,
                     ble_gatt_access_ctxt *ctxt, void *arg);
    int statusChrAccess(uint16_t conn, uint16_t attr,
                        ble_gatt_access_ctxt *ctxt, void *arg);
    int nowPlayingChrAccess(uint16_t conn, uint16_t attr,
                            ble_gatt_access_ctxt *ctxt, void *arg);
    int trackProgressChrAccess(uint16_t conn, uint16_t attr,
                               ble_gatt_access_ctxt *ctxt, void *arg);
    int libraryChrAccess(uint16_t conn, uint16_t attr,
                         ble_gatt_access_ctxt *ctxt, void *arg);
    int libraryCmdChrAccess(uint16_t conn, uint16_t attr,
                            ble_gatt_access_ctxt *ctxt, void *arg);
    int playlistCmdChrAccess(uint16_t conn, uint16_t attr,
                             ble_gatt_access_ctxt *ctxt, void *arg);
    int playlistResultChrAccess(uint16_t conn, uint16_t attr,
                                ble_gatt_access_ctxt *ctxt, void *arg);

    const ble_gatt_svc_def k_gattSvcs[] = {
        {
            .type            = BLE_GATT_SVC_TYPE_PRIMARY,
            .uuid            = &k_svcUuid.u,
            .characteristics = (ble_gatt_chr_def[]){
                {
                    .uuid      = &k_cmdChrUuid.u,
                    .access_cb = cmdChrAccess,
                    .flags     = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_NO_RSP,
                },
                {
                    .uuid       = &k_statusChrUuid.u,
                    .access_cb  = statusChrAccess,
                    .flags      = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_NOTIFY,
                    .val_handle = &ble::detail::g_context.statusValHandle,
                },
                {
                    .uuid       = &k_nowPlayingChrUuid.u,
                    .access_cb  = nowPlayingChrAccess,
                    .flags      = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_NOTIFY,
                    .val_handle = &ble::detail::g_context.nowPlayingValHandle,
                },
                {
                    .uuid       = &k_trackProgressChrUuid.u,
                    .access_cb  = trackProgressChrAccess,
                    .flags      = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_NOTIFY,
                    .val_handle = &ble::detail::g_context.trackProgressValHandle,
                },
                {
                    .uuid       = &k_libraryChrUuid.u,
                    .access_cb  = libraryChrAccess,
                    .flags      = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_NOTIFY,
                    .val_handle = &ble::detail::g_context.libraryValHandle,
                },
                {
                    .uuid      = &k_libraryCmdChrUuid.u,
                    .access_cb = libraryCmdChrAccess,
                    .flags     = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_NO_RSP,
                },
                {
                    .uuid      = &k_playlistCmdChrUuid.u,
                    .access_cb = playlistCmdChrAccess,
                    .flags     = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_NO_RSP,
                },
                {
                    .uuid       = &k_playlistResultChrUuid.u,
                    .access_cb  = playlistResultChrAccess,
                    .flags      = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_NOTIFY,
                    .val_handle = &ble::detail::g_context.playlistResultValHandle,
                },
                { 0 },
            },
        },
        { 0 },
    };

    int cmdChrAccess(uint16_t, uint16_t, ble_gatt_access_ctxt *ctxt, void *)
    {
        if (ctxt->op != BLE_GATT_ACCESS_OP_WRITE_CHR)
            return 0;
        const uint16_t pktLen = OS_MBUF_PKTLEN(ctxt->om);
        if (pktLen < 2)
            return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;

        uint16_t cmdId = 0;
        os_mbuf_copydata(ctxt->om, 0, sizeof(cmdId), &cmdId);

        uint16_t releaseMs = 0;
        if (pktLen >= 4)
            os_mbuf_copydata(ctxt->om, 2, sizeof(releaseMs), &releaseMs);

        ESP_LOGI(ble::detail::k_logTag, "BLE command received: 0x%04X releaseMs=%u",
                 cmdId, releaseMs);
        if (ble::detail::g_context.processor)
        {
            ble::detail::g_context.processor->injectCommand(
                static_cast<CommandId>(cmdId), releaseMs);
        }
        return 0;
    }

    int statusChrAccess(uint16_t, uint16_t, ble_gatt_access_ctxt *ctxt, void *)
    {
        auto *state = ble::detail::g_context.state;
        if (ctxt->op != BLE_GATT_ACCESS_OP_READ_CHR || !state)
            return BLE_ATT_ERR_UNLIKELY;

        const auto powerState = static_cast<uint8_t>(state->powerState.load());
        const uint16_t bitmask = state->buttonLedBitmask.load();
        const uint8_t buf[3] = {
            powerState,
            static_cast<uint8_t>(bitmask & 0xFF),
            static_cast<uint8_t>((bitmask >> 8) & 0xFF),
        };
        os_mbuf_append(ctxt->om, buf, sizeof(buf));
        return 0;
    }

    int nowPlayingChrAccess(uint16_t, uint16_t, ble_gatt_access_ctxt *ctxt, void *)
    {
        auto *state = ble::detail::g_context.state;
        if (ctxt->op != BLE_GATT_ACCESS_OP_READ_CHR || !state)
            return BLE_ATT_ERR_UNLIKELY;
        os_mbuf_append(ctxt->om, state->nowPlayingText,
                       strlen(state->nowPlayingText));
        return 0;
    }

    int trackProgressChrAccess(uint16_t, uint16_t, ble_gatt_access_ctxt *ctxt, void *)
    {
        auto *state = ble::detail::g_context.state;
        if (ctxt->op != BLE_GATT_ACCESS_OP_READ_CHR || !state)
            return BLE_ATT_ERR_UNLIKELY;

        const auto progress = ble::detail::readTrackProgress(*state);
        const uint8_t buf[5] = {
            static_cast<uint8_t>(progress.elapsedSeconds & 0xFF),
            static_cast<uint8_t>(progress.elapsedSeconds >> 8),
            static_cast<uint8_t>(progress.durationSeconds & 0xFF),
            static_cast<uint8_t>(progress.durationSeconds >> 8),
            static_cast<uint8_t>(progress.isPlaying),
        };
        os_mbuf_append(ctxt->om, buf, sizeof(buf));
        return 0;
    }

    int libraryChrAccess(uint16_t, uint16_t, ble_gatt_access_ctxt *ctxt, void *)
    {
        return ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR ? 0 : BLE_ATT_ERR_UNLIKELY;
    }

    int libraryCmdChrAccess(uint16_t, uint16_t, ble_gatt_access_ctxt *ctxt, void *)
    {
        if (ctxt->op != BLE_GATT_ACCESS_OP_WRITE_CHR)
            return 0;
        if (OS_MBUF_PKTLEN(ctxt->om) < 4)
            return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;

        uint8_t payload[4] = {};
        os_mbuf_copydata(ctxt->om, 0, sizeof(payload), payload);
        const uint16_t cmdId = static_cast<uint16_t>(payload[0])
                             | (static_cast<uint16_t>(payload[1]) << 8);
        const uint16_t param = static_cast<uint16_t>(payload[2])
                             | (static_cast<uint16_t>(payload[3]) << 8);
        ESP_LOGI(ble::detail::k_logTag,
                 "BLE library command received: cmd=0x%04X param=%u", cmdId, param);

        if (ble::detail::g_context.onLibraryCommand)
            ble::detail::g_context.onLibraryCommand(cmdId, param);
        return 0;
    }

    int playlistCmdChrAccess(uint16_t, uint16_t, ble_gatt_access_ctxt *ctxt, void *)
    {
        if (ctxt->op != BLE_GATT_ACCESS_OP_WRITE_CHR)
            return 0;
        const uint16_t pktLen = OS_MBUF_PKTLEN(ctxt->om);
        if (pktLen < 2)
            return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;

        uint8_t cmdBytes[2] = {};
        os_mbuf_copydata(ctxt->om, 0, sizeof(cmdBytes), cmdBytes);
        const uint16_t cmdId = static_cast<uint16_t>(cmdBytes[0])
                             | (static_cast<uint16_t>(cmdBytes[1]) << 8);

        uint8_t nameBuf[protocol::k_maxLibraryNameLen];
        uint8_t nameLen = static_cast<uint8_t>(pktLen - 2);
        if (nameLen > protocol::k_maxLibraryNameLen)
            nameLen = protocol::k_maxLibraryNameLen;
        if (nameLen > 0)
            os_mbuf_copydata(ctxt->om, 2, nameLen, nameBuf);
        ESP_LOGI(ble::detail::k_logTag,
                 "BLE playlist command received: cmd=0x%04X nameLen=%u", cmdId, nameLen);

        if (ble::detail::g_context.onPlaylistCommand)
            ble::detail::g_context.onPlaylistCommand(cmdId, nameBuf, nameLen);
        return 0;
    }

    int playlistResultChrAccess(uint16_t, uint16_t, ble_gatt_access_ctxt *ctxt, void *)
    {
        return ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR ? 0 : BLE_ATT_ERR_UNLIKELY;
    }
}

namespace ble
{
namespace detail
{
    const ble_gatt_svc_def *gattServices()
    {
        return k_gattSvcs;
    }

    const ble_uuid128_t &serviceUuid()
    {
        return k_svcUuid;
    }

    void updateSubscription(uint16_t attrHandle, bool subscribed)
    {
        struct SubscribableChar
        {
            const uint16_t *valHandle;
            volatile bool *subscribedFlag;
        };
        const SubscribableChar subscribableChars[] = {
            { &g_context.statusValHandle, &g_context.statusSubscribed },
            { &g_context.nowPlayingValHandle, &g_context.nowPlayingSubscribed },
            { &g_context.trackProgressValHandle, &g_context.trackProgressSubscribed },
            { &g_context.libraryValHandle, &g_context.librarySubscribed },
            { &g_context.playlistResultValHandle, &g_context.playlistResultSubscribed },
        };
        for (const auto &characteristic : subscribableChars)
        {
            if (attrHandle == *characteristic.valHandle)
                *characteristic.subscribedFlag = subscribed;
        }
    }

    void clearSubscriptions()
    {
        g_context.statusSubscribed = false;
        g_context.nowPlayingSubscribed = false;
        g_context.trackProgressSubscribed = false;
        g_context.librarySubscribed = false;
        g_context.playlistResultSubscribed = false;
    }
} // namespace detail
} // namespace ble
