#pragma once

#include "app/ControlBoardInputDispatcher.hpp"
#include "input/actions/buttonAction.hpp"
#include <memory>
#include <vector>

namespace controlSystem
{
    class ControlBoardActionRegistry
    {
    public:
        /// Constructs one action source per button and writes them into rActionMap.
        /// Owned action sources live for the lifetime of this registry object.
        // Populates the button-to-action map with the board's configured action sources.
        bool populate(ControlBoardInputDispatcher::ActionMap &rActionMap);
        // Verifies complete, unique button coverage and that each registered
        // command has a recognized route.
        static bool validateRegistrationTable();
        // Resets any action state that persists across button activity cycles.
        void resetActionStates();

    private:
        std::vector<std::unique_ptr<actions::IActionSource>> m_ownedActions;
    };
}