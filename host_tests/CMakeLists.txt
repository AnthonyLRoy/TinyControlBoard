cmake_minimum_required(VERSION 3.20)

project(TinyControlBoardHostTests LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

enable_testing()

add_executable(tiny_control_board_host_tests
    test_logic.cpp
    host_test_action_stubs.cpp
    ../lib/protocol/uartProtocol.cpp
    ../lib/protocol/commandCatalog.cpp
    ../lib/app/ActionFactory.cpp
    ../lib/app/ActionUartDispatcher.cpp
    ../lib/app/ControlBoardActionRegistry.cpp
    ../lib/app/ControlBoardInputDispatcher.cpp
)

target_include_directories(tiny_control_board_host_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../lib
    ${CMAKE_CURRENT_SOURCE_DIR}/../lib/app
    ${CMAKE_CURRENT_SOURCE_DIR}/../lib/protocol
)

add_test(NAME tiny_control_board_host_tests COMMAND tiny_control_board_host_tests)

find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
    add_test(
        NAME validate_protocol_ids
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/../scripts/validate_protocol_ids.py
    )
endif()