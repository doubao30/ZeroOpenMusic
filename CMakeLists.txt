cmake_minimum_required(VERSION 3.21)
project(ZeroOpenMusic LANGUAGES CXX)

# 版本号唯一来源：项目根目录的 VERSION.txt（每次修改都要递增，见 README）
# 注意不能叫 VERSION：MinGW 里 <version> 是 C++ 标准头文件，同名会冲突。
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION.txt" APP_VERSION LIMIT_COUNT 1)
string(STRIP "${APP_VERSION}" APP_VERSION)
# 让 VERSION.txt 成为配置依赖：版本号一改，ninja 会自动重新运行 CMake 更新 exe 版本资源
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION.txt")
string(REPLACE "." ";" _ver_parts "${APP_VERSION}")
list(GET _ver_parts 0 APP_VERSION_MAJOR)
list(GET _ver_parts 1 APP_VERSION_MINOR)
list(GET _ver_parts 2 APP_VERSION_PATCH)
message(STATUS "Zero Open Music version: ${APP_VERSION}")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_INCLUDE_CURRENT_DIR ON)

add_compile_definitions(UNICODE _UNICODE)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2)

qt_standard_project_setup()

qt_add_executable(ZeroOpenMusic
    src/main.cpp
    src/Backend.cpp
    src/Backend.h
    src/DecryptWorker.cpp
    src/DecryptWorker.h
    src/FileNaming.cpp
    src/FileNaming.h
    src/PlatformDecrypt.cpp
    src/PlatformDecrypt.h
    src/UpdateChecker.cpp
    src/UpdateChecker.h
)

# 交叉编译环境里没有 Wine，跳过通过 Wine 运行 qmlimportscanner 的扫描步骤。
# QML 依赖是固定的 QtQuick / QtQuick.Controls / QtQuick.Layouts / QtQuick.Dialogs，
# 运行包中已随 Qt 一并部署对应的 qml 模块与插件。
set_target_properties(ZeroOpenMusic PROPERTIES QT_QML_MODULE_NO_IMPORT_SCAN TRUE)

qt_add_resources(ZeroOpenMusic "app"
    PREFIX "/"
    FILES
        assets/app.ico
        assets/zero_logo.png
        qml/Main.qml
)

target_link_libraries(ZeroOpenMusic PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Network
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
)

# MinGW 交叉编译时，Qt6EntryPoint 静态库引用了栈保护符号，需要把 libssp 放到链接行末尾；
# 部分较新的 MinGW 自带栈保护实现，没有单独的 libssp，检测不到时就不追加。
if(MINGW)
    find_library(SSP_LIBRARY NAMES ssp)
    if(SSP_LIBRARY)
        set(CMAKE_CXX_STANDARD_LIBRARIES "${CMAKE_CXX_STANDARD_LIBRARIES} -lssp")
    endif()
endif()

target_compile_definitions(ZeroOpenMusic PRIVATE APP_VERSION="${APP_VERSION}")

set_target_properties(ZeroOpenMusic PROPERTIES
    WIN32_EXECUTABLE ON
    OUTPUT_NAME "Zero Open Music"
)

# Windows 版本信息资源（文件属性里就能看到 1.0.0）
if(WIN32)
    configure_file(assets/app.rc.in "${CMAKE_CURRENT_BINARY_DIR}/app_version.rc" @ONLY)
    target_sources(ZeroOpenMusic PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/app_version.rc")
endif()

# ---------------------------------------------------------------- OpenQQmusic
# 32 位解密组件：
#   OpenQQmusic.exe  —— 本地离线宿主（直接调用 QQMusicCommon.dll，可并行开多个）
#   omc_client.dll   —— 客户端协同桥接模块（注入运行中的 32 位 QQMusic.exe）
# 主程序是 x64，两者必须是 x86，所以单独用 clang --target=i686 编译。
set(OPENQQMUSIC_CLANG "C:/Qt/Tools/llvm-mingw2217_64/bin/clang.exe"
    CACHE FILEPATH "支持 --target=i686-w64-mingw32 的 clang")
if(NOT EXISTS "${OPENQQMUSIC_CLANG}")
    foreach(_cand_dir "C:/Qt" "D:/Qt" "E:/Qt" "F:/Qt" "G:/lang/Qt")
        set(_cand "${_cand_dir}/Tools/llvm-mingw2217_64/bin/clang.exe")
        if(EXISTS "${_cand}")
            set(OPENQQMUSIC_CLANG "${_cand}" CACHE FILEPATH "支持 --target=i686-w64-mingw32 的 clang" FORCE)
            break()
        endif()
    endforeach()
endif()
if(NOT EXISTS "${OPENQQMUSIC_CLANG}")
    find_program(OPENQQMUSIC_CLANG NAMES clang clang.exe)
endif()

set(OPENQQMUSIC_OUT "${CMAKE_BINARY_DIR}/OpenQQmusic")
if(OPENQQMUSIC_CLANG)
    add_custom_target(OpenQQmusic ALL
        COMMAND ${CMAKE_COMMAND} -E make_directory "${OPENQQMUSIC_OUT}"
        COMMAND "${OPENQQMUSIC_CLANG}" --target=i686-w64-mingw32 -O3 -municode
                "${CMAKE_CURRENT_SOURCE_DIR}/src/OpenQQmusic/host.c"
                -o "${OPENQQMUSIC_OUT}/OpenQQmusic.exe" -lkernel32 -luser32
        COMMAND "${OPENQQMUSIC_CLANG}" --target=i686-w64-mingw32 -O2 -shared
                "${CMAKE_CURRENT_SOURCE_DIR}/src/OpenQQmusic/client_dll.c"
                -o "${OPENQQMUSIC_OUT}/omc_client.dll" -lkernel32
        VERBATIM)
    add_dependencies(ZeroOpenMusic OpenQQmusic)
else()
    message(WARNING "OpenQQmusic: 未找到 i686 clang，跳过 32 位解密宿主")
endif()