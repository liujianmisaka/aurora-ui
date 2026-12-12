add_library(device_controls STATIC)
target_compile_features(device_controls PUBLIC cxx_std_23)
target_sources(device_controls PUBLIC FILE_SET CXX_MODULES FILES device.controls.ixx)
target_link_libraries(device_controls PUBLIC Aurora::core Aurora::ui)
