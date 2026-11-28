cmake_minimum_required(VERSION 3.25)
if(POLICY CMP0207)
    cmake_policy(SET CMP0207 NEW)
endif()
project(UVROverlay VERSION 0.4.0 LANGUAGES CXX) # x-release-please-version

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(UVR_BUILD_UI "Build the Qt 6 desktop control panel executable" OFF)
option(UVR_BUILD_TESTS "Build the GoogleTest unit test suite" ON)
option(UVR_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
option(UVR_ENABLE_MSVC_ANALYZE "Enable MSVC /analyze static analysis" OFF)
option(UVR_ENABLE_ASAN "Enable MSVC AddressSanitizer" OFF)

if(MSVC)
    add_compile_options(/W4 /permissive- /Zc:__cplusplus)
    if(UVR_WARNINGS_AS_ERRORS)
        add_compile_options(/WX)
    endif()
    if(UVR_ENABLE_MSVC_ANALYZE)
        add_compile_options(/analyze /analyze:external- /external:anglebrackets /external:W0)
    endif()
    if(UVR_ENABLE_ASAN)
        string(REGEX REPLACE "/RTC(su|[1su])" "" CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")
        add_compile_options(/fsanitize=address /Zi)
        add_link_options(/INCREMENTAL:NO)
        # Avoid false-positive container annotation mismatches against prebuilt non-ASan vcpkg DLLs (e.g. gtest.dll).
        add_compile_definitions(_DISABLE_VECTOR_ANNOTATION _DISABLE_STRING_ANNOTATION)
    endif()
    add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

# External dependencies (resolved via vcpkg manifest mode)
find_package(Eigen3 CONFIG REQUIRED)
find_package(imgui CONFIG REQUIRED)

find_path(OPENVR_INCLUDE_DIR openvr.h REQUIRED)
find_library(OPENVR_LIBRARY NAMES openvr_api REQUIRED)
add_library(openvr::openvr UNKNOWN IMPORTED)
set_target_properties(openvr::openvr PROPERTIES
    IMPORTED_LOCATION "${OPENVR_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${OPENVR_INCLUDE_DIR}"
)

# ---------------------------------------------------------------------------
# 1. uvr_core: Pure C++20 domain library (ZERO Qt, Win32, ImGui, or OpenVR!)
#    Eigen3 is linked PRIVATE so math headers never leak downstream.
# ---------------------------------------------------------------------------
add_library(uvr_core STATIC
    src/core/MathTypes.h
    src/core/MathTypes.cpp
    src/core/OverlayModel.h
    src/core/OverlayModel.cpp
    src/core/IVROverlayBackend.h
    src/core/ICaptureBackend.h
    src/core/InteractionController.h
    src/core/InteractionController.cpp
    src/core/OverlayController.h
    src/core/OverlayController.cpp
    src/core/VrMenuState.h
    src/core/VrMenuState.cpp
)
target_include_directories(uvr_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/core")
target_link_libraries(uvr_core PRIVATE Eigen3::Eigen)

# ---------------------------------------------------------------------------
# 2. uvr_vr_openvr: Isolated OpenVR 2.x (IVROverlay_028 + IVRInput) adapter
# ---------------------------------------------------------------------------
add_library(uvr_vr_openvr STATIC
    src/vr/openvr/OpenVRMath.h
    src/vr/openvr/OpenVRInput.h
    src/vr/openvr/OpenVRInput.cpp
    src/vr/openvr/OpenVRBackend.h
    src/vr/openvr/OpenVRBackend.cpp
)
target_include_directories(uvr_vr_openvr PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/vr/openvr")
target_link_libraries(uvr_vr_openvr
    PUBLIC uvr_core
    PRIVATE openvr::openvr
)

# ---------------------------------------------------------------------------
# 3. uvr_capture_win32: Direct3D 11 + Windows.Graphics.Capture + EnumWindows
# ---------------------------------------------------------------------------
add_library(uvr_capture_win32 STATIC
    src/capture/D3DDeviceContext.h
    src/capture/D3DDeviceContext.cpp
    src/capture/WgcCaptureBackend.h
    src/capture/WgcCaptureBackend.cpp
    src/capture/WindowEnumerator.h
    src/capture/WindowEnumerator.cpp
)
target_include_directories(uvr_capture_win32 PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/capture")
target_link_libraries(uvr_capture_win32
    PUBLIC uvr_core
    PRIVATE d3d11 dxgi dwmapi windowsapp runtimeobject
)

# ---------------------------------------------------------------------------
# 4. uvr_vrmenu: Isolated Dear ImGui + D3D11 offscreen In-VR Menu host
# ---------------------------------------------------------------------------
add_library(uvr_vrmenu STATIC
    src/vrmenu/ImGuiD3D11Surface.h
    src/vrmenu/ImGuiD3D11Surface.cpp
    src/vrmenu/VrMenuPresenter.h
    src/vrmenu/VrMenuPresenter.cpp
    src/vrmenu/VrMenuHost.h
    src/vrmenu/VrMenuHost.cpp
)
target_include_directories(uvr_vrmenu PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/vrmenu")
target_link_libraries(uvr_vrmenu
    PUBLIC uvr_core
    PRIVATE uvr_capture_win32 imgui::imgui d3d11
)

# ---------------------------------------------------------------------------
# 5. UVROverlay: Qt 6 Widgets Desktop UI, Composition Root & Packaging
# ---------------------------------------------------------------------------
if(UVR_BUILD_UI)
    find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)
    qt_standard_project_setup()

    configure_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/src/app/UVROverlay.rc.in"
        "${CMAKE_CURRENT_BINARY_DIR}/UVROverlay.rc"
        @ONLY
    )

    qt_add_executable(UVROverlay WIN32
        src/app/main.cpp
        "${CMAKE_CURRENT_BINARY_DIR}/UVROverlay.rc"
        src/ui/OverlayViewModel.h
        src/ui/OverlayViewModel.cpp
        src/ui/MainWindow.h
        src/ui/MainWindow.cpp
        src/ui/MainWindow.ui
        src/ui/WindowSelectDialog.h
        src/ui/WindowSelectDialog.cpp
        src/ui/WindowSelectDialog.ui
    )
    target_compile_definitions(UVROverlay PRIVATE
        UVR_APP_VERSION="${PROJECT_VERSION}"
    )
    target_include_directories(UVROverlay PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src/ui"
    )
    target_link_libraries(UVROverlay PRIVATE
        uvr_core
        uvr_vr_openvr
        uvr_capture_win32
        uvr_vrmenu
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
    )

    # Deploy OpenVR IVRInput manifests alongside the executable for local runs
    add_custom_command(TARGET UVROverlay POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/assets/input"
            "$<TARGET_FILE_DIR:UVROverlay>/assets/input"
        COMMENT "Deploying OpenVR IVRInput action manifests"
    )

    # Deploy Qt 6 Windows platform & style plugins when built via vcpkg
    if(DEFINED VCPKG_INSTALLED_DIR AND DEFINED VCPKG_TARGET_TRIPLET)
        set(UVR_VCPKG_ROOT "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}")
        add_custom_command(TARGET UVROverlay POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:UVROverlay>/platforms"
            COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:UVROverlay>/styles"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "$<IF:$<CONFIG:Debug>,${UVR_VCPKG_ROOT}/debug/Qt6/plugins/platforms/qwindowsd.dll,${UVR_VCPKG_ROOT}/Qt6/plugins/platforms/qwindows.dll>"
                "$<TARGET_FILE_DIR:UVROverlay>/platforms/"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "$<IF:$<CONFIG:Debug>,${UVR_VCPKG_ROOT}/debug/Qt6/plugins/styles/qmodernwindowsstyled.dll,${UVR_VCPKG_ROOT}/Qt6/plugins/styles/qmodernwindowsstyle.dll>"
                "$<TARGET_FILE_DIR:UVROverlay>/styles/"
            COMMENT "Deploying Qt 6 Windows platform and style plugins"
        )
    endif()

    # -----------------------------------------------------------------------
    # Self-contained Windows portable distribution rules (CMake install + CPack)
    # -----------------------------------------------------------------------
    set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION ".")
    set(CMAKE_INSTALL_UCRT_LIBRARIES FALSE)
    include(InstallRequiredSystemLibraries)

    if(DEFINED VCPKG_INSTALLED_DIR AND DEFINED VCPKG_TARGET_TRIPLET)
        set(UVR_RUNTIME_SEARCH_DIRS
            "$<IF:$<CONFIG:Debug>,${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/debug/bin,${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/bin>"
        )
    else()
        set(UVR_RUNTIME_SEARCH_DIRS "")
    endif()

    install(TARGETS UVROverlay
        RUNTIME_DEPENDENCY_SET uvr_runtime_deps
        RUNTIME DESTINATION "."
    )
    install(RUNTIME_DEPENDENCY_SET uvr_runtime_deps
        DESTINATION "."
        PRE_EXCLUDE_REGEXES
            "api-ms-.*"
            "ext-ms-.*"
            "hvsifiletrust\\.dll"
            "pdmutilities\\.dll"
            "azureattest.*"
        POST_EXCLUDE_REGEXES
            ".*[Ss][Yy][Ss][Tt][Ee][Mm]32/.*\\.dll"
            ".*[Ww][Ii][Nn][Dd][Oo][Ww][Ss]/.*\\.dll"
        DIRECTORIES ${UVR_RUNTIME_SEARCH_DIRS}
    )

    if(DEFINED VCPKG_INSTALLED_DIR AND DEFINED VCPKG_TARGET_TRIPLET)
        install(FILES
            "$<IF:$<CONFIG:Debug>,${UVR_VCPKG_ROOT}/debug/Qt6/plugins/platforms/qwindowsd.dll,${UVR_VCPKG_ROOT}/Qt6/plugins/platforms/qwindows.dll>"
            DESTINATION "platforms"
        )
        install(FILES
            "$<IF:$<CONFIG:Debug>,${UVR_VCPKG_ROOT}/debug/Qt6/plugins/styles/qmodernwindowsstyled.dll,${UVR_VCPKG_ROOT}/Qt6/plugins/styles/qmodernwindowsstyle.dll>"
            DESTINATION "styles"
        )
    endif()

    install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/assets/input"
        DESTINATION "assets"
    )
    install(FILES
        "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE"
        "${CMAKE_CURRENT_SOURCE_DIR}/README.md"
        DESTINATION "."
    )

    set(CPACK_GENERATOR "ZIP")
    set(CPACK_PACKAGE_NAME "UVROverlay")
    set(CPACK_PACKAGE_VENDOR "UVROverlay")
    set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
    set(CPACK_PACKAGE_FILE_NAME "UVROverlay-v${PROJECT_VERSION}-win64-portable")
    set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY ON)
    include(CPack)
endif()

# ---------------------------------------------------------------------------
# 6. uvr_tests: Headless GoogleTest suite (no SteamVR or GPU required!)
# ---------------------------------------------------------------------------
include(CTest)
if(UVR_BUILD_TESTS AND BUILD_TESTING)
    find_package(GTest CONFIG REQUIRED)

    add_executable(uvr_tests
        tests/mocks/MockVRBackend.h
        tests/mocks/MockCaptureBackend.h
        tests/MathTypesTest.cpp
        tests/OverlayModelTest.cpp
        tests/InteractionControllerTest.cpp
        tests/OverlayControllerTest.cpp
        tests/OpenVRMathTest.cpp
        tests/VrMenuStateTest.cpp
        tests/UserJourneyTest.cpp
        tests/VrMenuRenderTest.cpp
    )
    target_include_directories(uvr_tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/tests"
        "${OPENVR_INCLUDE_DIR}"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/vr/openvr"
    )
    target_link_libraries(uvr_tests PRIVATE
        uvr_core
        uvr_capture_win32
        uvr_vrmenu
        GTest::gtest_main
        d3d11
    )

    if(MSVC AND UVR_ENABLE_ASAN)
        get_filename_component(UVR_MSVC_BIN_DIR "${CMAKE_CXX_COMPILER}" DIRECTORY)
        if(EXISTS "${UVR_MSVC_BIN_DIR}/clang_rt.asan_dynamic-x86_64.dll")
            add_custom_command(TARGET uvr_tests POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${UVR_MSVC_BIN_DIR}/clang_rt.asan_dynamic-x86_64.dll"
                    "$<TARGET_FILE_DIR:uvr_tests>/"
                COMMENT "Deploying MSVC AddressSanitizer runtime DLL for uvr_tests"
            )
        endif()
    endif()

    include(GoogleTest)
    gtest_discover_tests(uvr_tests)

    if(UVR_BUILD_UI)
        add_executable(uvr_ui_tests
            src/ui/OverlayViewModel.h
            src/ui/OverlayViewModel.cpp
            src/ui/MainWindow.h
            src/ui/MainWindow.cpp
            src/ui/MainWindow.ui
            src/ui/WindowSelectDialog.h
            src/ui/WindowSelectDialog.cpp
            src/ui/WindowSelectDialog.ui
            tests/mocks/MockVRBackend.h
            tests/mocks/MockCaptureBackend.h
            tests/OverlayViewModelTest.cpp
        )
        set_target_properties(uvr_ui_tests PROPERTIES
            AUTOMOC ON
            AUTOUIC ON
        )
        target_include_directories(uvr_ui_tests PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/src/ui"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests"
        )
        target_link_libraries(uvr_ui_tests PRIVATE
            uvr_core
            Qt6::Widgets
            GTest::gtest_main
        )
        gtest_discover_tests(uvr_ui_tests)
    endif()
endif()
