# Scope the default to CTest and its children, including scripted probes.
if(NOT "$ENV{AURORA_TEST_WINDOW_MODE}" STREQUAL "interactive")
    set(ENV{AURORA_TEST_WINDOW_MODE} background)
endif()
