cmake_minimum_required(VERSION 3.20)
project(LDGFF7Stage LANGUAGES C CXX)
if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
 message(FATAL_ERROR "LDGFF7Stage requires Windows PE32 x86")
endif()
# Use one CRT variant for the plugin AND its statically linked MinHook.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
include(FetchContent)
FetchContent_Declare(minhook GIT_REPOSITORY https://github.com/TsudaKageyu/minhook.git
  GIT_TAG c3fcafdc10146beb5919319d0683e44e3c30d537)
FetchContent_MakeAvailable(minhook)
add_library(LDGFF7Stage SHARED f7_stage.cpp LDGFF7Stage.def)
target_compile_features(LDGFF7Stage PRIVATE cxx_std_17)
target_link_libraries(LDGFF7Stage PRIVATE minhook bcrypt d3d9)
target_compile_definitions(LDGFF7Stage PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
set_property(TARGET LDGFF7Stage PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set_target_properties(LDGFF7Stage PROPERTIES OUTPUT_NAME LDGFF7Stage)
if(MSVC)
 target_compile_options(LDGFF7Stage PRIVATE /W4 /permissive-)
endif()

# Offline native test of the same receipt staging and Win32 event code.
add_executable(C18ReceiptWakeTest EXCLUDE_FROM_ALL c18_receipt_wake_test.cpp)
target_compile_features(C18ReceiptWakeTest PRIVATE cxx_std_17)
target_compile_definitions(C18ReceiptWakeTest PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)

add_executable(C20DrawTest EXCLUDE_FROM_ALL c20_test.cpp)
target_compile_features(C20DrawTest PRIVATE cxx_std_17)
target_compile_definitions(C20DrawTest PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)

add_executable(C21IdentityTest EXCLUDE_FROM_ALL c21_test.cpp)
target_compile_features(C21IdentityTest PRIVATE cxx_std_17)
target_compile_definitions(C21IdentityTest PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
