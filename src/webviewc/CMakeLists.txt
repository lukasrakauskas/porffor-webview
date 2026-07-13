cmake_minimum_required(VERSION 3.16)
project(porffor-webview LANGUAGES C CXX)

include(FetchContent)

FetchContent_Declare(
  webview
  GIT_REPOSITORY https://github.com/webview/webview
  GIT_TAG 0.12.0)

set(WEBVIEW_BUILD_SHARED_LIBRARY OFF)
set(WEBVIEW_BUILD_STATIC_LIBRARY ON)
set(WEBVIEW_BUILD_EXAMPLES OFF)
set(WEBVIEW_BUILD_TESTS OFF)

FetchContent_MakeAvailable(webview)

add_library(porffor-webview SHARED porffor-webview.c)
target_include_directories(porffor-webview PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(porffor-webview PRIVATE webview::core_static)

if(APPLE)
  target_link_libraries(porffor-webview PRIVATE
    "-framework Cocoa" "-framework WebKit" "-framework Foundation")
  target_compile_options(porffor-webview PRIVATE -x objective-c)
elseif(WIN32)
  target_link_libraries(porffor-webview PRIVATE
    "ole32" "oleaut32")
elseif(UNIX)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(WEBKIT2GTK REQUIRED webkit2gtk-4.1)
  target_include_directories(porffor-webview PRIVATE ${WEBKIT2GTK_INCLUDE_DIRS})
  target_link_libraries(porffor-webview PRIVATE ${WEBKIT2GTK_LIBRARIES})
endif()
