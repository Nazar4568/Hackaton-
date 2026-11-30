include(FetchContent)

if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()

set(eye_deps_dir "${CMAKE_CURRENT_SOURCE_DIR}/.deps")
find_package(Git REQUIRED)

function(eye_fetch_component name version sha256)
    set(component "espressif__${name}")
    set(archive "${component}-v${version}.zip")
    set(url "https://components-file.espressif.com/components/espressif/${name}/${version}/${archive}")
    if(DEFINED ENV{EYE_COMPONENT_ARCHIVE_DIR} AND NOT "$ENV{EYE_COMPONENT_ARCHIVE_DIR}" STREQUAL "")
        file(TO_CMAKE_PATH "$ENV{EYE_COMPONENT_ARCHIVE_DIR}" archive_dir)
        set(url "${archive_dir}/${archive}")
    endif()

    set(stamp "${component}")
    set(patch_args)
    if(name STREQUAL "esp-dl")
        set(patch "${CMAKE_CURRENT_SOURCE_DIR}/patches/esp-dl.patch")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${patch}")
        file(SHA256 "${patch}" patch_sha256)
        string(SUBSTRING "${patch_sha256}" 0 12 patch_id)
        set(stamp "${stamp}-${patch_id}")
        set(patch_args PATCH_COMMAND "${CMAKE_COMMAND}" -E env "GIT_CEILING_DIRECTORIES=${eye_deps_dir}"
            "${GIT_EXECUTABLE}" apply --ignore-space-change "${patch}")
    endif()

    FetchContent_Populate("${component}"
        URL "${url}"
        URL_HASH "SHA256=${sha256}"
        TLS_VERIFY ON
        SUBBUILD_DIR "${eye_deps_dir}/populate/${stamp}"
        BINARY_DIR "${eye_deps_dir}/cmake/${stamp}"
        SOURCE_DIR "${eye_deps_dir}/${component}"
        ${patch_args})
endfunction()

eye_fetch_component(esp-dl 3.3.14 26a4ee2d4b06a9ca94c620be2aac7a873a89b0b4ad3f63c6b9e3b1fbf1053dcf)
eye_fetch_component(pedestrian_detect 0.3.2 e6985d335d426133f8b34069b08808f485869bf3d28f17ffa684cfb3a014972d)
eye_fetch_component(dl_fft 0.8.0 cedcd03d08a9d2884e5b01c7eb746ee9649d3d1b017f64b299de43b3914ffb0b)
eye_fetch_component(esp_new_jpeg 1.0.2 8e2e3b728db2b21bdeb1d406a3e9eb8c63a23b2ea412c170f5ee765f5e03cacb)
eye_fetch_component(esp32-camera 2.1.6 d0796ac1f559f37b519eb63c3c65641ffdd846eaa531af3a12c3b762dcc7e13f)
eye_fetch_component(esp_jpeg 1.3.2 a90782a04062b5803275443b6598c4475bca2f215482e8d401ea58c9ff1ede65)

set(model_name pedestrian_detect_pico_s8_v1.espdl)
file(SHA256 "${CMAKE_CURRENT_SOURCE_DIR}/models/${model_name}" local_model_hash)
file(SHA256 "${eye_deps_dir}/espressif__pedestrian_detect/models/s3/${model_name}" registry_model_hash)
if(NOT local_model_hash STREQUAL registry_model_hash)
    message(FATAL_ERROR "The bundled Pico model does not match the pinned Espressif release.")
endif()
