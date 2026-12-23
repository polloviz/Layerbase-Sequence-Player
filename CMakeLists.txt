cmake_minimum_required(VERSION 3.21)

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE AND DEFINED ENV{VCPKG_ROOT})
    set(CMAKE_TOOLCHAIN_FILE "$ENV{VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake" CACHE STRING "")
endif()
if(NOT DEFINED VCPKG_TARGET_TRIPLET)
    set(VCPKG_TARGET_TRIPLET "x64-windows-static" CACHE STRING "")
endif()

project(SequencePlayer VERSION 1.10.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Static CRT: single self-contained exe, no DLL loading at startup.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

find_package(OpenEXR CONFIG REQUIRED)
find_package(OpenColorIO CONFIG REQUIRED)
find_package(imgui CONFIG REQUIRED)
find_package(TIFF REQUIRED)
find_package(GLEW REQUIRED)
find_package(yaml-cpp CONFIG REQUIRED)
find_package(ZLIB REQUIRED)
find_package(zstd CONFIG REQUIRED)   # already linked through TIFF; used directly by the disk cache
find_path(STB_INCLUDE_DIRS "stb_image.h" REQUIRED)

configure_file(src/Version.h.in ${CMAKE_BINARY_DIR}/generated/Version.h @ONLY)

add_executable(SequencePlayer WIN32
    src/main.cpp
    src/App.cpp
    src/App.h
    src/AboutUI.cpp
    src/BatchUI.cpp
    src/Deliveries.cpp
    src/Deliveries.h
    src/DeliveryIO.cpp
    src/DeliveryIO.h
    src/DeliveryQueue.h
    src/DeliveryUI.cpp
    src/Bloom.cpp
    src/Bloom.h
    src/BloomPreview.cpp
    src/BloomPreview.h
    src/BurnIn.cpp
    src/BurnIn.h
    src/CompareUI.cpp
    src/CommandUI.cpp
    src/CommandSearch.h
    src/DirWatcher.cpp
    src/DirWatcher.h
    src/InfoUI.cpp
    src/Metadata.cpp
    src/Metadata.h
    src/QcUI.cpp
    src/SequenceUI.cpp
    src/UI.cpp
    src/ColorAgx.cpp
    src/CryptoUI.cpp
    src/Denoise.cpp
    src/Defirefly.cpp
    src/Defirefly.h
    src/Denoise.h
    src/DiskCache.cpp
    src/DiskCache.h
    src/DiskCacheUI.cpp
    src/FrameDiskCache.cpp
    src/FrameDiskCache.h
    src/DenoiseOptix.cpp
    src/ColorManager.cpp
    src/ColorManager.h
    src/AnimatedExport.cpp
    src/AnimatedExport.h
    src/Export.cpp
    src/Export.h
    src/ExportUI.cpp
    src/ImageSequenceExport.cpp
    src/ImageExportResume.cpp
    src/ImageExportResume.h
    src/GLDither.cpp
    src/Dither.h
    src/ImageExportUI.cpp
    src/ExrLayers.cpp
    src/ExrLayers.h
    src/FilterUI.cpp
    src/Motion.cpp
    src/Motion.h
    src/MotionBlurUI.cpp
    src/MotionFlow.cpp
    src/MotionFlow.h
    src/FrameCache.cpp
    src/FrameCache.h
    src/FrameUI.cpp
    src/GLViewer.cpp
    src/GLFinishing.cpp
    src/Grade.h
    src/GradeShader.h
    src/GradeMath.h
    src/GradeUI.cpp
    src/FilterMask.h
    src/FilterMask.cpp
    src/MaskUI.cpp src/DualScreen.cpp src/ReframeUI.cpp src/Reframe.h
    src/Finishing.h
    src/FinishingUI.cpp
    src/FilterWidgets.h
    src/FilterSettings.h
    src/EditHistory.h
    src/HistoryUI.cpp
    src/ProjectUI.cpp
    src/ProjectIO.cpp
    src/GLViewer.h
    src/I18n.cpp
    src/I18n.h
    src/Image.h
    src/ImageIO.cpp
    src/ImageIO.h
    src/Platform.cpp
    src/Platform.h
    src/Sequence.cpp
    src/Sequence.h
    src/Settings.cpp
    src/Settings.h
    src/StackUI.cpp
    src/TextureUploader.cpp
    src/TextureUploader.h
    src/SceneCuts.cpp
    src/SceneCuts.h
    src/SceneCutsIO.cpp
    src/SceneCutsIO.h
    src/SceneCutsRun.cpp
    src/SceneCutsRun.h
    src/ShotsUI.cpp
    src/Deflicker.cpp
    src/Deflicker.h
    src/DeflickerSettings.h
    src/DeflickerIO.cpp
    src/DeflickerIO.h
    src/DeflickerRun.cpp
    src/DeflickerRun.h
    src/DeflickerUI.cpp
    src/ThumbCore.h
    src/TimelineThumbsUI.cpp
    src/Thumbnails.cpp
    src/Thumbnails.h
    src/UpdateCheck.cpp
    src/UpdateCheck.h
    src/UpdateUI.cpp
    res/app.rc
    res/app.manifest
)

# Layerbase Bloom&Glare: only the plugin's C interface; the DLL is loaded at run time when present.
target_include_directories(SequencePlayer PRIVATE src ${CMAKE_BINARY_DIR}/generated ${STB_INCLUDE_DIRS} third_party/layerbase_bloom)
target_compile_definitions(SequencePlayer PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
target_compile_options(SequencePlayer PRIVATE /utf-8 /W3 /MP $<$<CONFIG:Release>:/O2 /GL>)
target_link_options(SequencePlayer PRIVATE $<$<CONFIG:Release>:/LTCG /OPT:REF /OPT:ICF>)
# Loaded on first use only, never at startup: download verification and the OptiX driver lookup.
target_link_options(SequencePlayer PRIVATE /DELAYLOAD:bcrypt.dll /DELAYLOAD:cfgmgr32.dll)

# OptiX denoiser: NVIDIA's SDK headers are fetched by tools/get_optix.ps1 (not redistributable, not
# in git). OptiX itself is part of the NVIDIA driver. Without the headers the engine is unavailable.
set(OPTIX_INCLUDE_DIR "${CMAKE_SOURCE_DIR}/third_party/optix/include")
if(EXISTS "${OPTIX_INCLUDE_DIR}/optix_stubs.h")
    # NVIDIA Optical Flow SDK headers (BSD 3-clause, in git): motion estimation for the temporal mode.
    target_include_directories(SequencePlayer PRIVATE ${OPTIX_INCLUDE_DIR} third_party/cuda_shim third_party/nvof)
    target_compile_definitions(SequencePlayer PRIVATE SP_HAVE_OPTIX)
else()
    message(WARNING "OptiX headers not found (run tools/get_optix.ps1): building without the OptiX denoiser")
endif()
target_link_libraries(SequencePlayer PRIVATE
    yaml-cpp::yaml-cpp
    ZLIB::ZLIB
    zstd::libzstd_static
    OpenEXR::OpenEXR
    OpenColorIO::OpenColorIO
    imgui::imgui
    TIFF::TIFF
    GLEW::GLEW
    opengl32 dwmapi shlwapi shell32 ole32 uuid comctl32 delayimp
)

option(SP_BUILD_GPU_TESTS "Build the finishing GPU integration tests (requires OpenGL 4.1)" OFF)
if(SP_BUILD_GPU_TESTS)
    enable_testing()
    add_executable(FinishingTests tools/test_finishing.cpp src/GLViewer.cpp src/GLFinishing.cpp src/GLDither.cpp src/TextureUploader.cpp src/ColorManager.cpp src/ColorAgx.cpp)
    target_include_directories(FinishingTests PRIVATE src)
    target_compile_definitions(FinishingTests PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_compile_options(FinishingTests PRIVATE /utf-8)
    target_link_libraries(FinishingTests PRIVATE OpenColorIO::OpenColorIO Imath::Imath GLEW::GLEW opengl32)
    add_test(NAME finishing_gpu COMMAND FinishingTests)
    add_executable(DefireflyTests tools/test_defirefly.cpp src/Defirefly.cpp)
    target_include_directories(DefireflyTests PRIVATE src)
    target_compile_options(DefireflyTests PRIVATE /utf-8)
    target_link_libraries(DefireflyTests PRIVATE Imath::Imath)
    add_test(NAME defirefly COMMAND DefireflyTests)
    add_executable(HistoryTests tools/test_history.cpp)
    target_include_directories(HistoryTests PRIVATE src)
    target_compile_options(HistoryTests PRIVATE /utf-8)
    add_test(NAME edit_history COMMAND HistoryTests)
    add_executable(ImageWriterTests tools/test_image_writer.cpp src/ImageSequenceExport.cpp)
    target_include_directories(ImageWriterTests PRIVATE src)
    target_compile_definitions(ImageWriterTests PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_compile_options(ImageWriterTests PRIVATE /utf-8)
    target_link_libraries(ImageWriterTests PRIVATE OpenEXR::OpenEXR TIFF::TIFF ZLIB::ZLIB)
    add_test(NAME image_writer COMMAND ImageWriterTests)
    add_executable(FilterMaskTests tools/test_filter_masks.cpp src/FilterMask.cpp)
    target_include_directories(FilterMaskTests PRIVATE src)
    target_compile_options(FilterMaskTests PRIVATE /utf-8)
    target_link_libraries(FilterMaskTests PRIVATE Imath::Imath)
    add_test(NAME filter_masks COMMAND FilterMaskTests)
    add_executable(ThumbnailTests tools/test_thumbnails.cpp)
    target_include_directories(ThumbnailTests PRIVATE src)
    target_compile_options(ThumbnailTests PRIVATE /utf-8)
    target_link_libraries(ThumbnailTests PRIVATE Imath::Imath)
    add_test(NAME thumbnails COMMAND ThumbnailTests)
    add_executable(DeliveryTests tools/test_deliveries.cpp src/Deliveries.cpp)
    target_include_directories(DeliveryTests PRIVATE src)
    target_compile_options(DeliveryTests PRIVATE /utf-8)
    add_test(NAME deliveries COMMAND DeliveryTests)
    add_executable(SceneCutTests tools/test_scene_cuts.cpp src/SceneCuts.cpp src/SceneCutsIO.cpp)
    target_include_directories(SceneCutTests PRIVATE src)
    target_compile_options(SceneCutTests PRIVATE /utf-8)
    target_link_libraries(SceneCutTests PRIVATE Imath::Imath yaml-cpp::yaml-cpp)
    add_test(NAME scene_cuts COMMAND SceneCutTests)
    add_executable(MotionTests tools/test_motion.cpp src/MotionFlow.cpp src/FilterMask.cpp)
    target_include_directories(MotionTests PRIVATE src)
    target_compile_definitions(MotionTests PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_compile_options(MotionTests PRIVATE /utf-8 $<$<CONFIG:Release>:/O2>)
    target_link_libraries(MotionTests PRIVATE Imath::Imath psapi)
    add_test(NAME motion COMMAND MotionTests)
    set(SP_CACHE_TEST_SOURCES src/DiskCache.cpp src/Platform.cpp src/ImageIO.cpp src/ExrLayers.cpp)
    foreach(target DiskCacheTests DiskCacheBench)
        add_executable(${target} ${SP_CACHE_TEST_SOURCES})
        target_include_directories(${target} PRIVATE src ${CMAKE_BINARY_DIR}/generated ${STB_INCLUDE_DIRS})
        target_compile_definitions(${target} PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
        target_compile_options(${target} PRIVATE /utf-8)
        target_link_libraries(${target} PRIVATE zstd::libzstd_static OpenEXR::OpenEXR TIFF::TIFF ZLIB::ZLIB shlwapi shell32 ole32 uuid comctl32)
    endforeach()
    target_sources(DiskCacheTests PRIVATE tools/test_disk_cache.cpp)
    target_sources(DiskCacheBench PRIVATE tools/bench_disk_cache.cpp)
    add_test(NAME disk_cache COMMAND DiskCacheTests)
    add_executable(DeflickerTests tools/test_deflicker.cpp src/Deflicker.cpp src/DeflickerIO.cpp src/SceneCuts.cpp)
    target_include_directories(DeflickerTests PRIVATE src)
    target_compile_options(DeflickerTests PRIVATE /utf-8)
    target_link_libraries(DeflickerTests PRIVATE Imath::Imath yaml-cpp::yaml-cpp)
    add_test(NAME deflicker COMMAND DeflickerTests)
endif()
