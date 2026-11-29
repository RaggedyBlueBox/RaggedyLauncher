cmake_minimum_required(VERSION 3.20)
project(raggedy_core LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(raggedy_miniz STATIC
    third_party/miniz/miniz.c
    third_party/miniz/miniz_tdef.c
    third_party/miniz/miniz_tinfl.c
    third_party/miniz/miniz_zip.c
)
target_include_directories(raggedy_miniz PUBLIC third_party/miniz)
target_compile_definitions(raggedy_miniz PUBLIC MINIZ_NO_STDIO MINIZ_NO_TIME)

add_library(raggedy_core
    src/app/launcher.cpp
    src/core/target.cpp
    src/core/launch_plan.cpp
    src/core/version.cpp
    src/core/profile.cpp
    src/core/json.cpp
    src/core/paths.cpp
    src/catalog/catalog.cpp
    src/catalog/built_in.cpp
    src/auth/device_code.cpp
    src/download/queue.cpp
    src/runtime/launch_plan_builder.cpp
    src/runtime/embedded_jvm.cpp
    src/runtime/session.cpp
    src/mods/mod_plan.cpp
    src/mods/safety.cpp
    src/mods/mod_source.cpp
    src/mods/modrinth_pack.cpp
    src/mods/mrpack_index.cpp
    src/mods/mrpack_archive.cpp
    src/mods/mod_pack.cpp
    src/performance/options.cpp
    src/controller/navigation.cpp
    src/graphics/translation.cpp
    src/graphics/layer.cpp
    src/storage/settings.cpp
    src/storage/profile_store.cpp
    src/ui/device_code_view.cpp
    src/ui/screen_models.cpp
    src/diagnostics/report.cpp
    src/remote/session.cpp
    src/qr/verification_qr.cpp
    third_party/qrcodegen/qrcodegen.cpp
)

target_include_directories(raggedy_core PUBLIC include PRIVATE third_party/openjdk-jni third_party/qrcodegen)
if(WIN32)
    target_include_directories(raggedy_core PRIVATE third_party/openjdk-jni/windows)
else()
    target_include_directories(raggedy_core PRIVATE third_party/openjdk-jni/linux)
    target_link_libraries(raggedy_core PRIVATE ${CMAKE_DL_LIBS})
endif()
target_link_libraries(raggedy_core PRIVATE raggedy_miniz)

add_executable(test_core tests/core/test_core.cpp)
target_link_libraries(test_core PRIVATE raggedy_core)

add_executable(test_rewrite tests/core/test_rewrite.cpp)
target_link_libraries(test_rewrite PRIVATE raggedy_core)

add_executable(test_mrpack_archive tests/core/test_mrpack_archive.cpp)
target_link_libraries(test_mrpack_archive PRIVATE raggedy_core)

add_executable(test_full tests/core/test_full.cpp)
target_link_libraries(test_full PRIVATE raggedy_core)

enable_testing()
add_test(NAME core COMMAND test_core)
add_test(NAME rewrite COMMAND test_rewrite)
add_test(NAME full COMMAND test_full)
add_test(NAME mrpack_archive COMMAND test_mrpack_archive)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(OpenSSL REQUIRED COMPONENTS Crypto)
    target_sources(raggedy_core PRIVATE src/host/linux/process_runner.cpp src/host/linux/local_files.cpp src/host/linux/crypto.cpp)
    target_link_libraries(raggedy_core PRIVATE OpenSSL::Crypto)
    add_executable(test_embedded_jvm tests/core/test_embedded_jvm.cpp)
    target_link_libraries(test_embedded_jvm PRIVATE raggedy_core)
    add_test(NAME embedded_jvm COMMAND test_embedded_jvm)
    add_executable(test_linux_crypto tests/core/test_linux_crypto.cpp)
    target_link_libraries(test_linux_crypto PRIVATE raggedy_core)
    add_test(NAME linux_crypto COMMAND test_linux_crypto)
    add_executable(test_linux_files tests/core/test_linux_files.cpp)
    target_link_libraries(test_linux_files PRIVATE raggedy_core)
    add_test(NAME linux_files COMMAND test_linux_files)
    add_executable(test_linux_runner tests/core/test_linux_runner.cpp)
    target_link_libraries(test_linux_runner PRIVATE raggedy_core)
    add_test(NAME linux_runner COMMAND test_linux_runner)
endif()
