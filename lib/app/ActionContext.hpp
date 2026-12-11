#pragma once

#include "app/ActionUartDispatcher.hpp"
#include "power/PowerStateTransitionHandler.hpp"
#include "power/RelayController.hpp"
#include "app/SystemState.hpp"
#include "indicators/monitorBrightnessController.hpp"

namespace controlSystem
{
    /// All services that a concrete IAction::execute() implementation may need.
    /// Constructed locally in ActionProcessor::process() and passed by reference
    /// so execute() has no dependency on ActionProcessor itself.
    struct ActionContext
    {
        ActionUartDispatcher                    &uartDispatcher;
        PowerStateTransitionHandler             &powerHandler;
        IRelayController                        &relayController;
        IUartCommandSink                        &serial;
        SystemState                             &systemState;
        indicators::IMonitorBrightnessController &brightnessController;
    };
}
