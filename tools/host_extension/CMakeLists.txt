cmake_minimum_required(VERSION 3.20)
project(LDGFHostExtension LANGUAGES CXX)
if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "Host extension requires Windows x64")
endif()
if(NOT DEFINED VULKAN_HEADERS OR NOT DEFINED HOST_GENERATED)
  message(FATAL_ERROR "Supply pinned Vulkan headers and generated interop/SPIR-V")
endif()
option(LDGF_HOST_WIRE_PRESENT "Research-only bounded Host native Present UID receipt (no GPU authority)" OFF)
option(LDGF_HOST_FSR_SOURCE_RECEIPT "Opt-in read-only FSR3 camera/Present receipts" OFF)
option(LDGF_HOST_FSR_GPU_SNAPSHOT "Unsafe diagnostic: opt-in single synchronous GPU color/depth snapshot" OFF)
option(LDGF_HOST_FSR_ASYNC_PRESENT "Research-only native DXVK Present color async lease owner (no FSR3)" OFF)
option(LDGF_HOST_FSR_ASYNC_MARKER_RETIRE "Research only: retire borrowed source on independent return marker fence" OFF)
option(LDGF_HOST_FSR_ASYNC_FAST_MARKER "Research only: skip DXVK busy query after both native completion fences" OFF)
option(LDGF_HOST_FSR_ASYNC_OBSERVED_WARMUP "Research only: wait for 6 existing successful paired Presents before native color borrowing" OFF)
option(LDGF_HOST_FSR_WORLD_PHASE_AUDIT "Research only: correlate producer Main/Depth/BeforeHUD claims to Present without GPU/scene authority" OFF)
option(LDGF_HOST_C03_DISPLAY_GPU "Research only: private GPU residual from F7 D3D9 dual colors" OFF)
option(LDGF_HOST_C03_SHADOW_DRAW "Unsafe opt-in: real x64 D3D9 Draw shadow black/white private RTs, no UI certification" OFF)
option(LDGF_HOST_C03_SHADOW_ALPHA_JOIN "Research only: copy a third original pre-HUD GPU image into unproven alpha shader, output masked to zero" OFF)
option(LDGF_HOST_FSR_PHASE_SURFACE "Research only: read native bound DXVK Color/Depth image identities at claimed phase markers" OFF)
if(LDGF_HOST_FSR_PHASE_SURFACE AND NOT LDGF_HOST_FSR_WORLD_PHASE_AUDIT)
  message(FATAL_ERROR "Native surface identity observation requires phase-message audit")
endif()
if(LDGF_HOST_FSR_WORLD_PHASE_AUDIT AND NOT LDGF_HOST_FSR_SOURCE_RECEIPT)
  message(FATAL_ERROR "World phase claim audit requires Host source receipt; never certifies real GPU sources")
endif()
if(LDGF_HOST_FSR_ASYNC_OBSERVED_WARMUP AND NOT LDGF_HOST_FSR_ASYNC_PRESENT)
  message(FATAL_ERROR "Observed warmup requires isolated async Present capture")
endif()
if(LDGF_HOST_FSR_ASYNC_FAST_MARKER AND NOT LDGF_HOST_FSR_ASYNC_MARKER_RETIRE)
  message(FATAL_ERROR "Fast marker retirement requires independently gated marker retirement")
endif()
if(LDGF_HOST_FSR_ASYNC_MARKER_RETIRE AND NOT LDGF_HOST_FSR_ASYNC_PRESENT)
  message(FATAL_ERROR "Marker retirement requires the isolated async Present pilot")
endif()
if(LDGF_HOST_FSR_ASYNC_PRESENT AND NOT LDGF_HOST_FSR_SOURCE_RECEIPT)
  message(FATAL_ERROR "Async Present requires LDGF_HOST_FSR_SOURCE_RECEIPT=ON")
endif()
if(LDGF_HOST_FSR_GPU_SNAPSHOT AND LDGF_HOST_FSR_ASYNC_PRESENT)
  message(FATAL_ERROR "Do not combine synchronous GPU snapshot and async Present pilots")
endif()
if(LDGF_HOST_FSR_GPU_SNAPSHOT AND NOT LDGF_HOST_FSR_SOURCE_RECEIPT)
  message(FATAL_ERROR "GPU snapshot requires LDGF_HOST_FSR_SOURCE_RECEIPT=ON")
endif()
if(LDGF_HOST_C03_DISPLAY_GPU AND
   (NOT LDGF_HOST_FSR_GPU_SNAPSHOT OR NOT LDGF_HOST_FSR_PHASE_SURFACE))
  message(FATAL_ERROR "C03 display residual needs both F7 GPU snapshot and phase-surface research")
endif()
if(LDGF_HOST_C03_SHADOW_ALPHA_JOIN AND
    (NOT LDGF_HOST_C03_SHADOW_DRAW OR NOT LDGF_HOST_C03_DISPLAY_GPU))
  message(FATAL_ERROR "C03 private triple-image join requires shadow Draw and display GPU build")
endif()
if(LDGF_HOST_C03_SHADOW_DRAW AND
   (NOT LDGF_HOST_FSR_GPU_SNAPSHOT OR NOT LDGF_HOST_FSR_PHASE_SURFACE))
  message(FATAL_ERROR "Host black/white shadow replay needs GPU snapshot + F7 phase surface")
endif()
if(LDGF_HOST_C03_SHADOW_DRAW)
  include(FetchContent)
  FetchContent_Declare(minhook
    GIT_REPOSITORY https://github.com/TsudaKageyu/minhook.git
    GIT_TAG c3fcafdc10146beb5919319d0683e44e3c30d537)
  FetchContent_MakeAvailable(minhook)
  # The Host DLL and its exact-layout MinHook helper must use one CRT,
  # matching the already-working x86 producer build configuration.
  set_property(TARGET minhook PROPERTY MSVC_RUNTIME_LIBRARY
    "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
# Real Windows x64 cross-DLL ABI validation for the optional Asteria
# native source-input contract. This mock is NEVER bundled with the game,
# installed as a real Layer or treated as Vulkan/FSR3 runtime evidence.
add_library(ldgf_c03_mock_asteria SHARED
  "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/native_c03_mock_asteria_layer.cpp")
set_target_properties(ldgf_c03_mock_asteria PROPERTIES
  OUTPUT_NAME "AsteriaFrameGenerationLayer64")
target_compile_features(ldgf_c03_mock_asteria PRIVATE cxx_std_17)
target_compile_definitions(ldgf_c03_mock_asteria PRIVATE
  NOMINMAX WIN32_LEAN_AND_MEAN)
set_property(TARGET ldgf_c03_mock_asteria PROPERTY MSVC_RUNTIME_LIBRARY
  "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_executable(f7_c03_mock_asteria_test
  "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/semantic_fsr_c03_mock_asteria_windows.cpp")
target_compile_features(f7_c03_mock_asteria_test PRIVATE cxx_std_17)
target_compile_definitions(f7_c03_mock_asteria_test PRIVATE
  NOMINMAX WIN32_LEAN_AND_MEAN)
set_property(TARGET f7_c03_mock_asteria_test PROPERTY MSVC_RUNTIME_LIBRARY
  "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_dependencies(f7_c03_mock_asteria_test ldgf_c03_mock_asteria)

add_library(LDBHostExtension SHARED host.cpp)
if(LDGF_HOST_C03_SHADOW_ALPHA_JOIN)
  target_compile_definitions(LDBHostExtension PRIVATE LDGF_HOST_C03_SHADOW_ALPHA_JOIN=1)
endif()
if(LDGF_HOST_C03_SHADOW_ALPHA_JOIN)
  add_executable(f7_c03_shadow_alpha_host_test
    "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/semantic_fsr_c03_shadow_alpha_host_cases.cpp")
  target_include_directories(f7_c03_shadow_alpha_host_test PRIVATE
    "${VULKAN_HEADERS}/include" "${HOST_GENERATED}")
  target_compile_features(f7_c03_shadow_alpha_host_test PRIVATE cxx_std_17)
  target_compile_definitions(f7_c03_shadow_alpha_host_test PRIVATE
    NOMINMAX WIN32_LEAN_AND_MEAN LDGF_HOST_C03_SHADOW_ALPHA_JOIN=1)
  target_link_libraries(f7_c03_shadow_alpha_host_test PRIVATE minhook d3d9)
  set_property(TARGET f7_c03_shadow_alpha_host_test PROPERTY MSVC_RUNTIME_LIBRARY
    "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

if(LDGF_HOST_C03_SHADOW_DRAW)
  target_compile_definitions(LDBHostExtension PRIVATE LDGF_HOST_C03_SHADOW_DRAW=1)
  target_link_libraries(LDBHostExtension PRIVATE minhook d3d9)
endif()
if(LDGF_HOST_C03_SHADOW_DRAW)
  add_executable(f7_c03_texture_feedback_test
    "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/semantic_fsr_c03_texture_feedback_windows.cpp")
  target_compile_features(f7_c03_texture_feedback_test PRIVATE cxx_std_17)
  target_compile_definitions(f7_c03_texture_feedback_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
  target_link_libraries(f7_c03_texture_feedback_test PRIVATE d3d9)
  set_property(TARGET f7_c03_texture_feedback_test PROPERTY MSVC_RUNTIME_LIBRARY
    "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
if(LDGF_HOST_C03_SHADOW_DRAW)
  add_executable(f7_c03_query_detour_test
    "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/semantic_fsr_c03_query_detour_windows.cpp")
  target_compile_features(f7_c03_query_detour_test PRIVATE cxx_std_17)
  target_compile_definitions(f7_c03_query_detour_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
  target_link_libraries(f7_c03_query_detour_test PRIVATE minhook d3d9)
  set_property(TARGET f7_c03_query_detour_test PROPERTY MSVC_RUNTIME_LIBRARY
    "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
if(LDGF_HOST_C03_SHADOW_DRAW)
  add_executable(f7_c03_shadow_mutation_detour_test
    "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/semantic_fsr_c03_shadow_mutation_detour_windows.cpp")
  target_compile_features(f7_c03_shadow_mutation_detour_test PRIVATE cxx_std_17)
  target_compile_definitions(f7_c03_shadow_mutation_detour_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
  target_link_libraries(f7_c03_shadow_mutation_detour_test PRIVATE minhook d3d9)
  set_property(TARGET f7_c03_shadow_mutation_detour_test PROPERTY MSVC_RUNTIME_LIBRARY
    "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
if(LDGF_HOST_C03_SHADOW_DRAW)
  add_executable(f7_c03_shadow_buffer_map_test
    "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/semantic_fsr_c03_shadow_buffer_map_windows.cpp")
  target_compile_features(f7_c03_shadow_buffer_map_test PRIVATE cxx_std_17)
  target_compile_definitions(f7_c03_shadow_buffer_map_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
  target_link_libraries(f7_c03_shadow_buffer_map_test PRIVATE minhook d3d9)
  set_property(TARGET f7_c03_shadow_buffer_map_test PROPERTY MSVC_RUNTIME_LIBRARY
    "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
if(LDGF_HOST_C03_SHADOW_DRAW)
  add_executable(f7_c03_shadow_texture_map_test
    "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/semantic_fsr_c03_shadow_texture_map_windows.cpp")
  target_compile_features(f7_c03_shadow_texture_map_test PRIVATE cxx_std_17)
  target_compile_definitions(f7_c03_shadow_texture_map_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
  target_link_libraries(f7_c03_shadow_texture_map_test PRIVATE minhook d3d9)
  set_property(TARGET f7_c03_shadow_texture_map_test PROPERTY MSVC_RUNTIME_LIBRARY
    "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
if(LDGF_HOST_C03_SHADOW_DRAW)
  add_executable(f7_c03_stateblock_detour_test
    "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/semantic_fsr_c03_stateblock_detour_windows.cpp")
  target_compile_features(f7_c03_stateblock_detour_test PRIVATE cxx_std_17)
  target_compile_definitions(f7_c03_stateblock_detour_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
  target_link_libraries(f7_c03_stateblock_detour_test PRIVATE minhook d3d9)
  set_property(TARGET f7_c03_stateblock_detour_test PROPERTY MSVC_RUNTIME_LIBRARY
    "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
if(LDGF_HOST_C03_SHADOW_DRAW)
  add_executable(f7_c03_shadow_native_test
    "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/semantic_fsr_c03_host_shadow_native_cases.cpp")
  target_compile_features(f7_c03_shadow_native_test PRIVATE cxx_std_17)
  target_compile_definitions(f7_c03_shadow_native_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
  target_link_libraries(f7_c03_shadow_native_test PRIVATE minhook d3d9)
  set_property(TARGET f7_c03_shadow_native_test PROPERTY MSVC_RUNTIME_LIBRARY
    "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

if(LDGF_HOST_C03_DISPLAY_GPU)
  target_compile_definitions(LDBHostExtension PRIVATE LDGF_HOST_C03_DISPLAY_GPU=1)
endif()
if(LDGF_HOST_WIRE_PRESENT)
  target_compile_definitions(LDBHostExtension PRIVATE LDGF_HOST_WIRE_PRESENT=1)
endif()
if(LDGF_HOST_FSR_SOURCE_RECEIPT)
  target_compile_definitions(LDBHostExtension PRIVATE LDGF_HOST_FSR_SOURCE_RECEIPT=1)
endif()
if(LDGF_HOST_FSR_GPU_SNAPSHOT)
  target_compile_definitions(LDBHostExtension PRIVATE LDGF_HOST_FSR_GPU_SNAPSHOT=1)
endif()
if(LDGF_HOST_FSR_ASYNC_PRESENT)
  target_compile_definitions(LDBHostExtension PRIVATE LDGF_HOST_FSR_ASYNC_PRESENT=1)
endif()
if(LDGF_HOST_FSR_ASYNC_MARKER_RETIRE)
  target_compile_definitions(LDBHostExtension PRIVATE LDGF_HOST_FSR_ASYNC_MARKER_RETIRE=1)
endif()
if(LDGF_HOST_FSR_ASYNC_FAST_MARKER)
  target_compile_definitions(LDBHostExtension PRIVATE LDGF_HOST_FSR_ASYNC_FAST_MARKER=1)
endif()
if(LDGF_HOST_FSR_ASYNC_OBSERVED_WARMUP)
  target_compile_definitions(LDBHostExtension PRIVATE LDGF_HOST_FSR_ASYNC_OBSERVED_WARMUP=1)
endif()
if(LDGF_HOST_FSR_WORLD_PHASE_AUDIT)
  target_compile_definitions(LDBHostExtension PRIVATE LDGF_HOST_FSR_WORLD_PHASE_AUDIT=1)
endif()
if(LDGF_HOST_FSR_PHASE_SURFACE)
  target_compile_definitions(LDBHostExtension PRIVATE LDGF_HOST_FSR_PHASE_SURFACE=1)
endif()
target_include_directories(LDBHostExtension PRIVATE "${VULKAN_HEADERS}/include" "${HOST_GENERATED}")
target_compile_features(LDBHostExtension PRIVATE cxx_std_17)
target_compile_definitions(LDBHostExtension PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
set_property(TARGET LDBHostExtension PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_executable(semantic_bridge_host_compile_test semantic_bridge_host_compile_test.cpp)
target_include_directories(semantic_bridge_host_compile_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/bridge_stubs")
target_compile_features(semantic_bridge_host_compile_test PRIVATE cxx_std_17)
target_compile_definitions(semantic_bridge_host_compile_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
set_property(TARGET semantic_bridge_host_compile_test PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_executable(host_extension_test host_test.cpp)
target_compile_features(host_extension_test PRIVATE cxx_std_17)
target_compile_definitions(host_extension_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
set_property(TARGET host_extension_test PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if(LDGF_HOST_FSR_GPU_SNAPSHOT)
  add_executable(fsr_sdk_context_probe_test fsr_sdk_context_probe_test.cpp)
  target_include_directories(fsr_sdk_context_probe_test PRIVATE "${VULKAN_HEADERS}/include" "${HOST_GENERATED}")
  target_compile_features(fsr_sdk_context_probe_test PRIVATE cxx_std_17)
  target_compile_definitions(fsr_sdk_context_probe_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
  set_property(TARGET fsr_sdk_context_probe_test PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
  add_executable(fsr_trial_stage_test fsr_trial_stage_test.cpp)
  target_include_directories(fsr_trial_stage_test PRIVATE "${VULKAN_HEADERS}/include" "${HOST_GENERATED}")
  target_compile_features(fsr_trial_stage_test PRIVATE cxx_std_17)
  target_compile_definitions(fsr_trial_stage_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
  set_property(TARGET fsr_trial_stage_test PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# Serial-attested continuous F7 rigid-camera push: portable CPU-only regression.
add_executable(f7_camera_push_test
  "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/semantic_fsr_f7_camera_push_cases.cpp")
target_compile_features(f7_camera_push_test PRIVATE cxx_std_17)
target_compile_definitions(f7_camera_push_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
set_property(TARGET f7_camera_push_test PROPERTY MSVC_RUNTIME_LIBRARY
  "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Strict independent UI alpha path. No GPU/game runtime required here:
# verify the three-input Vulkan class and replay source refusal compile.
add_executable(f7_c03_shadow_join_test
  "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/semantic_fsr_c03_shadow_join_cases.cpp")
target_compile_features(f7_c03_shadow_join_test PRIVATE cxx_std_17)
target_compile_definitions(f7_c03_shadow_join_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
set_property(TARGET f7_c03_shadow_join_test PROPERTY MSVC_RUNTIME_LIBRARY
  "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_executable(f7_c03_blackwhite_native_test
  "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/semantic_fsr_c03_blackwhite_native_cases.cpp")
target_include_directories(f7_c03_blackwhite_native_test PRIVATE
  "${VULKAN_HEADERS}/include")
target_compile_features(f7_c03_blackwhite_native_test PRIVATE cxx_std_17)
target_compile_definitions(f7_c03_blackwhite_native_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
set_property(TARGET f7_c03_blackwhite_native_test PROPERTY MSVC_RUNTIME_LIBRARY
  "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_executable(f7_c03_blackwhite_contract_test
  "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/semantic_fsr_c03_blackwhite_contract_cases.cpp")
target_compile_features(f7_c03_blackwhite_contract_test PRIVATE cxx_std_17)
target_compile_definitions(f7_c03_blackwhite_contract_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
set_property(TARGET f7_c03_blackwhite_contract_test PROPERTY MSVC_RUNTIME_LIBRARY
  "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Both real D3D9 color copies must belong to one fully ordered F7
# source/Present before an adjacent source pair can be acquired.
add_executable(f7_c03_dual_color_test
  "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/semantic_fsr_c03_dual_color_cases.cpp")
target_compile_features(f7_c03_dual_color_test PRIVATE cxx_std_17)
target_compile_definitions(f7_c03_dual_color_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
set_property(TARGET f7_c03_dual_color_test PROPERTY MSVC_RUNTIME_LIBRARY
  "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# C03 first screen-space alpha Draw* candidate: portable source/UID gate.
add_executable(f7_c03_prehud_test
  "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/semantic_fsr_c03_prehud_cases.cpp")
target_compile_features(f7_c03_prehud_test PRIVATE cxx_std_17)
target_compile_definitions(f7_c03_prehud_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
set_property(TARGET f7_c03_prehud_test PROPERTY MSVC_RUNTIME_LIBRARY
  "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# C03 source-vs-consumer fence split: completed private GPU consumer
# may release its lease while the new source is still CopyPending.
add_executable(f7_c03_lease_retire_test
  "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/semantic_fsr_c03_lease_retirement_cases.cpp")
target_compile_features(f7_c03_lease_retire_test PRIVATE cxx_std_17)
target_compile_definitions(f7_c03_lease_retire_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
set_property(TARGET f7_c03_lease_retire_test PROPERTY MSVC_RUNTIME_LIBRARY
  "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# C03 queued GPU consumer requires producer + return marker on one queue.
add_executable(f7_gpu_ordered_test
  "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/semantic_fsr_c03_gpu_ordered_cases.cpp")
target_compile_features(f7_gpu_ordered_test PRIVATE cxx_std_17)
target_compile_definitions(f7_gpu_ordered_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
set_property(TARGET f7_gpu_ordered_test PROPERTY MSVC_RUNTIME_LIBRARY
  "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# C03 true private pre-Present consumer; native Layer Submit is forbidden.
add_executable(f7_private_early_test
  "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/semantic_fsr_c03_private_convert_cases.cpp")
target_compile_features(f7_private_early_test PRIVATE cxx_std_17)
target_compile_definitions(f7_private_early_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
set_property(TARGET f7_private_early_test PROPERTY MSVC_RUNTIME_LIBRARY
  "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Exact Layer ticket pairing is a portable identity-only contract:
# no running Layer and no native FFX presenter is required.
add_executable(f7_exact_ticket_test
  "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/semantic_fsr_c03_exact_ticket_cases.cpp")
target_compile_features(f7_exact_ticket_test PRIVATE cxx_std_17)
target_compile_definitions(f7_exact_ticket_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
set_property(TARGET f7_exact_ticket_test PROPERTY MSVC_RUNTIME_LIBRARY
  "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# C03 early GPU fence observation: portable, non-authorizing pair gate.
add_executable(f7_early_fence_test
  "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/semantic_fsr_f7_early_fence_cases.cpp")
target_compile_features(f7_early_fence_test PRIVATE cxx_std_17)
target_compile_definitions(f7_early_fence_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
set_property(TARGET f7_early_fence_test PROPERTY MSVC_RUNTIME_LIBRARY
  "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Narrow, portable, GPU-free F7 descriptor predicate test.
add_executable(f7_metadata_gate_test
  "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/semantic_fsr_f7_metadata_cases.cpp")
target_compile_features(f7_metadata_gate_test PRIVATE cxx_std_17)
target_compile_definitions(f7_metadata_gate_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
set_property(TARGET f7_metadata_gate_test PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Portable single-frame D24 aspect mask/statistics verifier (no Vulkan runtime).
add_executable(f7_depth_pixels_test
  "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/semantic_fsr_f7_depth_pixels_cases.cpp")
target_compile_features(f7_depth_pixels_test PRIVATE cxx_std_17)
target_compile_definitions(f7_depth_pixels_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
set_property(TARGET f7_depth_pixels_test PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# CPU-only candidate camera transform predicate; independent of D3D9/Vulkan.
add_executable(f7_camera_audit_test
  "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/semantic_fsr_f7_camera_audit_cases.cpp")
target_compile_features(f7_camera_audit_test PRIVATE cxx_std_17)
target_compile_definitions(f7_camera_audit_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
set_property(TARGET f7_camera_audit_test PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Portable, by-value F7 engine-camera wire contract regression.
add_executable(f7_camera_witness_test
  "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/semantic_fsr_f7_camera_witness_cases.cpp")
target_compile_features(f7_camera_witness_test PRIVATE cxx_std_17)
target_compile_definitions(f7_camera_witness_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
set_property(TARGET f7_camera_witness_test PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# No graphics runtime: sparse, bounded CPU reprojection validation.
add_executable(f7_sparse_reproject_test
  "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/semantic_fsr_f7_sparse_reproject_cases.cpp")
target_compile_features(f7_sparse_reproject_test PRIVATE cxx_std_17)
target_compile_definitions(f7_sparse_reproject_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
set_property(TARGET f7_sparse_reproject_test PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Exact F7 stage to successful primary Present and serial-continuity test.
add_executable(f7_adjacent_capture_test
  "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/semantic_fsr_f7_adjacent_capture_cases.cpp")
target_compile_features(f7_adjacent_capture_test PRIVATE cxx_std_17)
target_compile_definitions(f7_adjacent_capture_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
set_property(TARGET f7_adjacent_capture_test PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Combined FSR3/Present plan: portable, fail-closed admission and sparse
# output-quality checks. These do NOT create or substitute game Presents.
foreach(case IN ITEMS integrated_gate quality_stats)
  add_executable(f7_${case}_test
    "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/semantic_fsr_${case}_cases.cpp")
  target_compile_features(f7_${case}_test PRIVATE cxx_std_17)
  target_compile_definitions(f7_${case}_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
  set_property(TARGET f7_${case}_test PROPERTY MSVC_RUNTIME_LIBRARY
    "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endforeach()

# Long-lived F7 source association: bounded metadata only, no GPU owners.
add_executable(f7_continuous_source_test
  "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/semantic_fsr_f7_continuous_source_cases.cpp")
target_compile_features(f7_continuous_source_test PRIVATE cxx_std_17)
target_compile_definitions(f7_continuous_source_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
set_property(TARGET f7_continuous_source_test PROPERTY MSVC_RUNTIME_LIBRARY
  "MultiThreaded$<$<CONFIG:Debug>:Debug>")
