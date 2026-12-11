#include "ble/BleServerInternal.hpp"

#include "board/boardConfig.hpp"

#include "esp_log.h"
#include "host/ble_gap.h"
#include "host/ble_hs.h"

#include <cstring>

namespace
{
    uint8_t g_ownAddrType = BLE_OWN_ADDR_PUBLIC;

    int gapEventHandler(ble_gap_event *event, void *arg);
}

namespace ble
{
namespace detail
{
    void startAdvertising()
    {
        ble_hs_adv_fields adv = {};
        adv.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
        adv.uuids128 = &serviceUuid();
        adv.num_uuids128 = 1;
        adv.uuids128_is_complete = 1;

        int rc = ble_gap_adv_set_fields(&adv);
        if (rc != 0)
        {
            ESP_LOGE(k_logTag, "ble_gap_adv_set_fields: %d", rc);
            return;
        }

        ble_hs_adv_fields rsp = {};
        const char *name = board::ble::k_deviceName;
        rsp.name = reinterpret_cast<const uint8_t *>(name);
        rsp.name_len = static_cast<uint8_t>(strlen(name));
        rsp.name_is_complete = 1;

        rc = ble_gap_adv_rsp_set_fields(&rsp);
        if (rc != 0)
        {
            ESP_LOGE(k_logTag, "ble_gap_adv_rsp_set_fields: %d", rc);
            return;
        }

        ble_gap_adv_params params = {};
        params.conn_mode = BLE_GAP_CONN_MODE_UND;
        params.disc_mode = BLE_GAP_DISC_MODE_GEN;

        rc = ble_gap_adv_start(g_ownAddrType, nullptr, BLE_HS_FOREVER,
                               &params, gapEventHandler, nullptr);
        if (rc != 0 && rc != BLE_HS_EALREADY)
            ESP_LOGE(k_logTag, "ble_gap_adv_start: %d", rc);
        else
        {
            ESP_LOGI(k_logTag, "BLE advertising as \"%s\" (addr_type=%d)",
                     board::ble::k_deviceName, g_ownAddrType);
        }
    }

    void onSync()
    {
        const int rc = ble_hs_id_infer_auto(0, &g_ownAddrType);
        if (rc != 0)
        {
            ESP_LOGW(k_logTag,
                     "ble_hs_id_infer_auto failed (%d); using PUBLIC", rc);
            g_ownAddrType = BLE_OWN_ADDR_PUBLIC;
        }
        startAdvertising();
    }
} // namespace detail
} // namespace ble

namespace
{
    int gapEventHandler(ble_gap_event *event, void *)
    {
        auto &context = ble::detail::g_context;
        switch (event->type)
        {
        case BLE_GAP_EVENT_CONNECT:
            if (event->connect.status == 0)
            {
                context.connHandle = event->connect.conn_handle;
                ESP_LOGI(ble::detail::k_logTag,
                         "BLE client connected (handle=%d)", context.connHandle);
            }
            else
            {
                ESP_LOGW(ble::detail::k_logTag,
                         "BLE connect failed (status=%d)", event->connect.status);
                ble::detail::startAdvertising();
            }
            break;

        case BLE_GAP_EVENT_SUBSCRIBE:
            ble::detail::updateSubscription(
                event->subscribe.attr_handle, event->subscribe.cur_notify);
            break;

        case BLE_GAP_EVENT_DISCONNECT:
            ESP_LOGI(ble::detail::k_logTag,
                     "BLE client disconnected (reason=%d)", event->disconnect.reason);
            context.connHandle = BLE_HS_CONN_HANDLE_NONE;
            ble::detail::clearSubscriptions();
            ble::detail::startAdvertising();
            break;

        default:
            break;
        }
        return 0;
    }
}
