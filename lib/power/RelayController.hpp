#pragma once

#include "hal/relay/relay.hpp"
#include "hal/storage/nvsStorage.hpp"
#include <driver/gpio.h>
#include <cstdint>

namespace controlSystem
{
    struct IRelayController
    {
        virtual ~IRelayController() = default;
        virtual void setRelayWithDelay(gpio_num_t pin, bool state, uint32_t delayMs) = 0;
        virtual bool handleToggleDac(bool state) = 0;
        virtual bool toggleDac() = 0;
        virtual bool shutdownRpi() = 0;
        virtual void suspendDac() = 0;
        virtual bool loadSavedDacState() const = 0;
    };

    struct ITaskDelay
    {
        virtual ~ITaskDelay() = default;
        virtual void delayMs(uint32_t valueMs) = 0;
    };

    class RelayController : public IRelayController
    {
    public:
        // Storage and delay dependencies are optional so production retains NVS/FreeRTOS
        // defaults while tests can provide deterministic implementations.
        explicit RelayController(relays::StandardRelay &rRelays,
                                 support::IUInt8Storage *pStorage = nullptr,
                                 ITaskDelay *pDelay = nullptr);

        // Sets a relay output after the requested delay, allowing power sequencing to happen safely.
        void setRelayWithDelay(gpio_num_t pin, bool state, uint32_t delayMs) override;
        // Handles DAC power toggling and returns whether the operation changed the enabled state.
        bool handleToggleDac(bool state) override;
        // Toggles the DAC power rail and reports the new on/off state.
        bool toggleDac() override;
        // Shuts down the Raspberry Pi by sequencing the board's power relay state.
        bool shutdownRpi() override;
        // Saves the DAC select state to NVS, then turns the relay off without overwriting the saved value.
        void suspendDac() override;
        // Returns the DAC select state last saved in NVS (false if none).
        bool loadSavedDacState() const override;

    private:
        relays::StandardRelay &mr_relays;
        support::NvsStorage m_ownedNvsStorage{"relay"};
        support::IUInt8Storage &mr_storage;
        ITaskDelay *mp_delay;
        bool m_dacEnabled{false};
        static constexpr const char *k_logTag = "Relay_Controller";
    };
}