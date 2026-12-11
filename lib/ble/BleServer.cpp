#include "ble/BleServerInternal.hpp"

#include "board/boardConfig.hpp"

#include "esp_log.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

#include <utility>

namespace
{
    void bleHostTask(void *)
    {
        nimble_port_run();
        nimble_port_freertos_deinit();
    }

    void hostSyncCallback()
    {
        ble::detail::onSync();
    }
}

namespace ble
{
namespace detail
{
    ServerContext g_context;
    const char k_logTag[] = "BLE_Server";
} // namespace detail

void BleServer::start(
    controlSystem::ActionProcessor &processor,
    controlSystem::SystemState &state,
    std::function<void(uint16_t cmdId, uint16_t param)> onLibraryCommand,
    std::function<void(uint16_t cmdId, const uint8_t *p_name, uint8_t nameLen)>
        onPlaylistCommand)
{
    detail::g_context.processor = &processor;
    detail::g_context.state = &state;
    detail::g_context.onLibraryCommand = std::move(onLibraryCommand);
    detail::g_context.onPlaylistCommand = std::move(onPlaylistCommand);

    int rc = nimble_port_init();
    if (rc != ESP_OK)
    {
        ESP_LOGE(detail::k_logTag, "nimble_port_init failed: %d", rc);
        return;
    }

    ble_svc_gap_init();
    ble_svc_gatt_init();

    rc = ble_gatts_count_cfg(detail::gattServices());
    if (rc != 0)
    {
        ESP_LOGE(detail::k_logTag, "ble_gatts_count_cfg: %d", rc);
        return;
    }

    rc = ble_gatts_add_svcs(detail::gattServices());
    if (rc != 0)
    {
        ESP_LOGE(detail::k_logTag, "ble_gatts_add_svcs: %d", rc);
        return;
    }

    ESP_LOGI(detail::k_logTag, "GATT services registered — status val_handle=%u",
             detail::g_context.statusValHandle);

    ble_hs_cfg.sync_cb = hostSyncCallback;
    ble_svc_gap_device_name_set(board::ble::k_deviceName);

    nimble_port_freertos_init(bleHostTask);
    detail::startNotificationTask();

    ESP_LOGI(detail::k_logTag, "BLE server initialised");
}
} // namespace ble
