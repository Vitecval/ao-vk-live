cmake_minimum_required(VERSION 3.25)
project(randy-vk LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")   # static CRT: no extra runtime DLL next to the game
add_executable(gpu_selection_check tests/gpu_selection_check.cpp)
target_include_directories(gpu_selection_check PRIVATE rvk)
target_compile_options(gpu_selection_check PRIVATE /UNDEBUG)
add_executable(sound_policy_check tests/sound_policy_check.cpp)
target_include_directories(sound_policy_check PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
add_executable(caustic_policy_check tests/caustic_policy_check.cpp)
target_include_directories(caustic_policy_check PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
add_executable(underwater_policy_check tests/underwater_policy_check.cpp)
target_include_directories(underwater_policy_check PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")

# Native Randy: our implementations of randy31_orig's code (proxy/native, docs/native.md), shared with the tests.
add_library(randy_native STATIC proxy/native/stb_image.cpp proxy/native/hook.cpp proxy/native/crash.cpp proxy/native/gui.cpp proxy/native/rings.cpp proxy/native/ground.cpp proxy/native/native.cpp proxy/native/cat_skin.cpp proxy/native/cat_anim.cpp proxy/native/scene.cpp proxy/native/popin.cpp
            proxy/native/vc10.cpp proxy/native/orig_api.gen.cpp proxy/native/cat_render.cpp proxy/native/cat_mesh.cpp
            proxy/native/cat_query.cpp proxy/native/device.cpp proxy/native/state_blob.cpp proxy/native/dynamic_vb.cpp proxy/native/randy.cpp proxy/native/surface.cpp proxy/native/resource.cpp proxy/native/serialize.cpp proxy/native/texture.cpp proxy/native/material.cpp proxy/native/viewport.cpp proxy/native/refframe.cpp proxy/native/visual.cpp proxy/native/camera.cpp proxy/native/mesh.cpp proxy/native/mesh_data.cpp proxy/native/occluder.cpp proxy/native/cat_life.cpp proxy/native/cat_pick.cpp proxy/native/cat_data.cpp proxy/native/cat_anim_data.cpp proxy/native/bvolume.cpp proxy/native/dxerror.cpp proxy/native/devices.cpp proxy/native/randy_init.cpp proxy/native/debugger.cpp proxy/native/gone_trap.cpp proxy/native/keyframe.cpp proxy/native/sprite.cpp proxy/native/shadowlands.cpp proxy/native/color.cpp proxy/native/pixfmt.cpp proxy/native/lbitmap.cpp proxy/native/helpers.cpp proxy/native/texture_stream.cpp proxy/native/faf.cpp proxy/native/rshadow.cpp proxy/native/connector.cpp proxy/native/cat_status.cpp
            proxy/native/rgrid.cpp proxy/native/timer.cpp proxy/native/funcom.cpp proxy/native/findobject.cpp proxy/native/d3dx.cpp)
target_include_directories(randy_native PUBLIC proxy third_party)
target_link_libraries(randy_native PUBLIC rvk)
target_compile_definitions(randy_native PRIVATE _CRT_SECURE_NO_WARNINGS)
target_sources(randy_native PRIVATE proxy/native/client_build.cpp)
target_sources(randy_native PRIVATE proxy/native/tooltip_delay.cpp)

# Drop-in randy31.dll. Exports not implemented here forward to the original, renamed randy31_orig.dll.
add_library(randy31 SHARED proxy/dllmain.cpp proxy/trace.cpp proxy/ddraw/com_trace.cpp proxy/ddraw/com_trace_detail.cpp
            proxy/ddraw/rvk_ddraw.cpp proxy/ddraw/rvk_surface.cpp proxy/ddraw/rvk_device.cpp proxy/ddraw/rvk_settings.cpp proxy/ddraw/rvk_particles.cpp proxy/ddraw/rvk_weather.cpp proxy/ddraw/rvk_smoke.cpp proxy/ddraw/rvk_time.cpp proxy/ddraw/rvk_statels.cpp proxy/ddraw/rvk_ground.cpp proxy/ddraw/rvk_freecam.cpp proxy/ddraw/rvk_input.cpp proxy/ddraw/rvk_console.cpp
            proxy/ddraw/rvk_materials.cpp proxy/ddraw/rvk_zoning.cpp proxy/exports.gen.cpp proxy/randy31.def)
target_include_directories(randy31 PRIVATE proxy third_party)
target_sources(randy31 PRIVATE proxy/ddraw/rvk_sound.cpp)
target_compile_definitions(randy31 PRIVATE _CRT_SECURE_NO_WARNINGS)
  target_link_libraries(randy31 PRIVATE randy_native rvk user32 gdi32 cabinet winmm)
set_target_properties(randy31 PROPERTIES OUTPUT_NAME randy31 PREFIX "")
target_link_options(randy31 PRIVATE "/MAP:${CMAKE_CURRENT_BINARY_DIR}/randy31.map")   # for profiling: function addresses

# Classic live: app-local ddraw loader + addon, leaving the patcher's randy31.dll intact.
# Derive the addon's exports from the generator-owned proxy definition; data forwards to stock Randy.
get_target_property(RANDY_SOURCES randy31 SOURCES)
list(REMOVE_ITEM RANDY_SOURCES proxy/randy31.def)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/proxy/randy31.def" LIVE_DEF)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/proxy/randy31.def")
string(REPLACE "LIBRARY randy31" "LIBRARY ao-vk" LIVE_DEF "${LIVE_DEF}")
string(REPLACE "randy31_orig." "randy31." LIVE_DEF "${LIVE_DEF}")
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/ao-vk.def" CONTENT "${LIVE_DEF}\n    RvkBootstrap\n")
add_library(ao_vk_live SHARED ${RANDY_SOURCES} proxy/live/live.cpp "${CMAKE_CURRENT_BINARY_DIR}/ao-vk.def")
target_include_directories(ao_vk_live PRIVATE proxy third_party)
target_compile_definitions(ao_vk_live PRIVATE _CRT_SECURE_NO_WARNINGS RANDYVK_ADDON)
  target_link_libraries(ao_vk_live PRIVATE randy_native rvk user32 gdi32 cabinet winmm)
set_target_properties(ao_vk_live PROPERTIES OUTPUT_NAME ao-vk PREFIX "")
target_link_options(ao_vk_live PRIVATE "/MAP:${CMAKE_CURRENT_BINARY_DIR}/ao-vk.map")
add_library(ao_vk_loader SHARED proxy/live/ddraw.cpp proxy/live/ddraw.def)
target_compile_definitions(ao_vk_loader PRIVATE _CRT_SECURE_NO_WARNINGS)
target_link_libraries(ao_vk_loader PRIVATE user32)
set_target_properties(ao_vk_loader PROPERTIES OUTPUT_NAME ddraw PREFIX "")
add_executable(live_check tests/live_check.cpp)
add_executable(loader_check tests/loader_check.cpp)
add_executable(weather_check tests/weather_check.cpp)
target_include_directories(weather_check PRIVATE rvk)
add_executable(client_build_check tests/client_build_check.cpp proxy/native/client_build.cpp)
target_include_directories(client_build_check PRIVATE proxy)

# Wine-run check that every proxy export resolves to the original's address.
add_executable(forward_check tests/forward_check.cpp)

# ---- rvk: Vulkan renderer with a D3D7-shaped front end ----
set(VULKAN_SDK_DIR "$ENV{HOME}/repos/vulkan-sdk/1.4.321.1/x86_64" CACHE PATH "Vulkan SDK (headers, VMA, glslc)")
find_program(GLSLC glslc HINTS "${VULKAN_SDK_DIR}/bin" REQUIRED)

set(RVK_SHADER_OUT "${CMAKE_CURRENT_BINARY_DIR}/rvk-shaders")
set(RVK_SHADER_INCS)
foreach(shader ffp.vert ffp.tesc ffp.tese ffp.frag ffp_glow.frag ffp_nocut.frag ffp_glow_nocut.frag prepass_cutout.frag shadow.vert shadow.frag fullscreen.vert tonemap.frag vivid_luma.frag vivid_tone.frag bloom_down.frag bloom_up.frag ao.frag ao_blur.frag gi.frag gi_blur.frag volume.frag volume_blur.frag sand_fog.frag sand_fog_blur.frag ssr.frag contact.frag taa.frag depth_up.frag motion_fill.frag reactive_mask.frag sharpen.frag fxaa.frag motion_blur.frag motion_tilemax.frag motion_neighbourmax.frag motion_object.frag dof_composite.frag dof_focus.frag dof_prefilter.frag dof_tiles.frag dof_gather.frag dof_final.frag ui_composite.frag grass.vert grass.frag grass_shadow.vert particles.comp skin.comp water.vert water.frag water_spray.vert water_spray.frag water_sim.comp rain.vert rain.frag ambient.vert ambient.frag splash.vert splash.frag bolt.vert bolt.frag debris.vert debris.frag smoke_sim.comp smoke.vert smoke.frag smoke_up.frag cloud.vert cloud.frag cloud_up.frag cloud_shadow.frag cloud_noise.comp cloud_layer_noise.comp cloud_weather.frag cloud_layer.frag cloud_resolve.frag sun.frag sky_glow.frag sky_cloud_cache.frag atmos_transmittance.frag atmos_multi.frag atmos_view.frag sun_vis.comp scene_luma.comp smoke_seen.comp terrain_sun.frag sand_prints.frag env_accum.frag env_filter.frag)
    set(src "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/${shader}")
    set(out "${RVK_SHADER_OUT}/${shader}.inc")
    set(sky_enhance_deps)
    if(shader MATCHES "^sky_(glow|cloud_cache)\\.frag$")
        list(APPEND sky_enhance_deps "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/sky_enhance.glsl" "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/sky_glow_body.glsl")
    endif()
    add_custom_command(OUTPUT "${out}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${RVK_SHADER_OUT}"
        COMMAND ${GLSLC} --target-env=vulkan1.3 -O -mfmt=num -o "${out}" "${src}"
        DEPENDS "${src}" ${sky_enhance_deps} "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/windows.glsl" "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/window_geometry.glsl" "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/weathering.glsl" "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/constants.glsl"
                "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/lighting.glsl"
                "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/ffp_main.glsl"
                "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/terrain.glsl"
                "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/snow_surface.glsl"
                "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/rock_objects.glsl"
                "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/rock_shape.glsl"
                "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/terrain_rock.glsl"
                "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/parallax.glsl"
                "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/motion_common.glsl"
                "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/occlusion.glsl"
                "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/dof_common.glsl"
                "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/frame_lights.glsl"
                "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/sway.glsl"
                "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/ffp_varyings.glsl"
                "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/grass_common.glsl"
                "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/wind.glsl"
                "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/water_common.glsl"
                "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/smoke_common.glsl"
                "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/rain_common.glsl"
                "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/clouds_common.glsl"
                "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/cloud_shadow_common.glsl"
                "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/cloud_light.glsl"
                "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/sky_common.glsl"
                "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/atmos_common.glsl"
                "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/dither.glsl"
        COMMENT "glslc ${shader}")
    list(APPEND RVK_SHADER_INCS "${out}")
endforeach()

# Variants built from another shader with a define: output name, source, define.
foreach(entry "leaf.vert|ffp.vert|RVK_LEAF" "ffp_fixed_input.vert|ffp.vert|RVK_FIXED_VERTEX_INPUT" "leaf_shadow.vert|shadow.vert|RVK_LEAF" "smoke_half.frag|smoke.frag|RVK_SMOKE_HALF" "cloud_half.frag|cloud.frag|RVK_CLOUD_HALF" "cloud_layer_shadow.frag|cloud_layer.frag|RVK_CLOUD_SHADOW" "cloud_layer_sunray.frag|cloud_layer.frag|RVK_CLOUD_SUNRAY" "rain_near.frag|rain.frag|RVK_RAIN_NEAR")
    string(REPLACE "|" ";" variant "${entry}")
    list(GET variant 0 name)
    list(GET variant 1 shader)
    list(GET variant 2 define)
    get_filename_component(stage "${name}" LAST_EXT)
    string(SUBSTRING "${stage}" 1 -1 stage)
    set(src "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/${shader}")
    set(out "${RVK_SHADER_OUT}/${name}.inc")
    add_custom_command(OUTPUT "${out}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${RVK_SHADER_OUT}"
        COMMAND ${GLSLC} --target-env=vulkan1.3 -O -mfmt=num -fshader-stage=${stage} -D${define} -o "${out}" "${src}"
        DEPENDS "${src}" ${sky_enhance_deps} "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/windows.glsl" "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/window_geometry.glsl" "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/weathering.glsl" "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/constants.glsl"
                "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/lighting.glsl"
                "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/frame_lights.glsl"
                "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/sway.glsl"
                "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/wind.glsl"
                "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/smoke_common.glsl"
                "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/clouds_common.glsl"
                "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/cloud_light.glsl"
                "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/sky_common.glsl"
                "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/atmos_common.glsl"
                "${CMAKE_CURRENT_SOURCE_DIR}/rvk/shaders/rain_common.glsl"
        COMMENT "glslc ${name}")
    list(APPEND RVK_SHADER_INCS "${out}")
endforeach()

# The cliffs' rock (rvk terrain.cpp, rvk/assets/terrain): JPEGs embedded as byte arrays.
set(RVK_ASSET_INCS)
foreach(entry "cliff_side_diff_1k.jpg|kRockAlbedo" "cliff_side_nor_gl_1k.jpg|kRockNormal" "cliff_side_arm_1k.jpg|kRockOrm"
              "shared-grass.png|kSharedGrass" "shared-dirt.png|kSharedDirt" "shared-gravel.png|kSharedGravel"
              "shared-sand.png|kSharedSand" "shared-rock.png|kSharedRock"
              "shared-hd-grass.png|kHdGrass" "shared-hd-dirt.png|kHdDirt" "shared-hd-gravel.png|kHdGravel"
              "shared-hd-sand.png|kHdSand" "shared-hd-rock.png|kHdRock" "shared-hd-snow.png|kHdSnow"
              "lava-surface.png|kLavaSurface")
    string(REPLACE "|" ";" asset "${entry}")
    list(GET asset 0 file)
    list(GET asset 1 name)
    set(src "${CMAKE_CURRENT_SOURCE_DIR}/rvk/assets/terrain/${file}")
    set(out "${RVK_SHADER_OUT}/${file}.inc")
    add_custom_command(OUTPUT "${out}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${RVK_SHADER_OUT}"
        COMMAND ${CMAKE_COMMAND} -DIN=${src} -DOUT=${out} -DNAME=${name} -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_file.cmake"
        DEPENDS "${src}" "${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_file.cmake"
        COMMENT "embed ${file}")
    list(APPEND RVK_ASSET_INCS "${out}")
endforeach()

# FSR 2.2 (third_party/fsr2: AMD's FidelityFX Super Resolution 2, MIT; rvk/fsr2.cpp): its compute passes compiled by
# tools/gen_fsr2_shaders.py in place of AMD's Windows shader tool; its sources built quietly, our Vulkan loader's
# functions forced in (rvk/fsr2_vk_shim.h).
find_program(SPIRV_CROSS spirv-cross HINTS "${VULKAN_SDK_DIR}/bin" REQUIRED)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
file(GLOB FSR2_SHADER_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/third_party/fsr2/shaders/*")
set(FSR2_SHADERS_CPP "${RVK_SHADER_OUT}/fsr2_shaders.gen.cpp")
add_custom_command(OUTPUT "${FSR2_SHADERS_CPP}"
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/tools/gen_fsr2_shaders.py" ${GLSLC} ${SPIRV_CROSS}
            "${CMAKE_CURRENT_SOURCE_DIR}/third_party/fsr2" "${FSR2_SHADERS_CPP}"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tools/gen_fsr2_shaders.py" ${FSR2_SHADER_SOURCES}
    COMMENT "FSR 2 shaders")
set(FSR2_SOURCES third_party/fsr2/ffx_fsr2.cpp third_party/fsr2/ffx_assert.cpp third_party/fsr2/vk/ffx_fsr2_vk.cpp
    "${FSR2_SHADERS_CPP}")
set_source_files_properties(${FSR2_SOURCES} PROPERTIES
    COMPILE_OPTIONS "-w;/FI${CMAKE_CURRENT_SOURCE_DIR}/rvk/fsr2_vk_shim.h")

# FSR 3.1 (third_party/ffx-sdk: the FidelityFX SDK 1.1.4's FSR 3 parts, MIT; rvk/fsr3.cpp; docs/fsr3-plan.md): its
# passes' permutation headers made by tools/gen_ffx_shaders.py (in place of AMD's Windows tool); built quietly, our
# Vulkan loader's functions forced in, as FSR 2's.
set(FFX_SDK "${CMAKE_CURRENT_SOURCE_DIR}/third_party/ffx-sdk")
set(FFX_HEADERS_DIR "${RVK_SHADER_OUT}/ffx")
file(GLOB_RECURSE FFX_SHADER_SOURCES "${FFX_SDK}/include/FidelityFX/gpu/*" "${FFX_SDK}/src/backends/vk/shaders/*")
add_custom_command(OUTPUT "${FFX_HEADERS_DIR}/ffx_shaders.stamp.h"
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/tools/gen_ffx_shaders.py" ${GLSLC} ${SPIRV_CROSS}
            "${FFX_SDK}" "${FFX_HEADERS_DIR}"
    COMMAND ${CMAKE_COMMAND} -E touch "${FFX_HEADERS_DIR}/ffx_shaders.stamp.h"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tools/gen_ffx_shaders.py" ${FFX_SHADER_SOURCES}
    COMMENT "FidelityFX SDK shaders")
set(FFX_SOURCES
    third_party/ffx-sdk/src/components/fsr3/ffx_fsr3.cpp
    third_party/ffx-sdk/src/components/fsr3upscaler/ffx_fsr3upscaler.cpp
    third_party/ffx-sdk/src/components/frameinterpolation/ffx_frameinterpolation.cpp
    third_party/ffx-sdk/src/components/opticalflow/ffx_opticalflow.cpp
    third_party/ffx-sdk/src/shared/ffx_assert.cpp
    third_party/ffx-sdk/src/shared/ffx_breadcrumbs_list.cpp
    third_party/ffx-sdk/src/shared/ffx_message.cpp
    third_party/ffx-sdk/src/shared/ffx_object_management.cpp
    third_party/ffx-sdk/src/backends/shared/ffx_shader_blobs.cpp
    third_party/ffx-sdk/src/backends/shared/blob_accessors/ffx_fsr3upscaler_shaderblobs.cpp
    third_party/ffx-sdk/src/backends/shared/blob_accessors/ffx_frameinterpolation_shaderblobs.cpp
    third_party/ffx-sdk/src/backends/shared/blob_accessors/ffx_opticalflow_shaderblobs.cpp
    third_party/ffx-sdk/src/backends/vk/ffx_vk.cpp
    third_party/ffx-sdk/src/backends/vk/FrameInterpolationSwapchain/FrameInterpolationSwapchainVK.cpp
    third_party/ffx-sdk/src/backends/vk/FrameInterpolationSwapchain/FrameInterpolationSwapchainVK_DebugPacing.cpp
    third_party/ffx-sdk/src/backends/vk/FrameInterpolationSwapchain/FrameInterpolationSwapchainVK_Helpers.cpp
    third_party/ffx-sdk/src/backends/vk/FrameInterpolationSwapchain/FrameInterpolationSwapchainVK_UiComposition.cpp)
set_source_files_properties(${FFX_SOURCES} PROPERTIES
    COMPILE_OPTIONS "-w;/FI${CMAKE_CURRENT_SOURCE_DIR}/rvk/ffx_vk_shim.h"
    COMPILE_DEFINITIONS "FFX_FSR3UPSCALER;FFX_FI;FFX_OF;_SILENCE_ALL_CXX17_DEPRECATION_WARNINGS"
    INCLUDE_DIRECTORIES "${FFX_SDK}/include;${FFX_SDK}/src/shared;${FFX_SDK}/src/backends/shared;${FFX_SDK}/src/components;${FFX_HEADERS_DIR}"
    OBJECT_DEPENDS "${FFX_HEADERS_DIR}/ffx_shaders.stamp.h")
set_source_files_properties(rvk/fsr3.cpp rvk/framegen.cpp PROPERTIES COMPILE_OPTIONS "/imsvc${FFX_SDK}/include")   # (its headers: AMD's warnings)

add_library(rvk STATIC rvk/startup.cpp rvk/vk.cpp rvk/vma.cpp rvk/device.cpp rvk/resources.cpp rvk/draw.cpp rvk/objects.cpp rvk/diag.cpp rvk/shadow.cpp rvk/pointshadow.cpp rvk/hdr.cpp rvk/particles.cpp rvk/grading.cpp rvk/profile.cpp rvk/skin.cpp rvk/skin_gpu.cpp rvk/static_gpu.cpp rvk/prepass.cpp rvk/threaded.cpp rvk/interface.cpp rvk/grass.cpp rvk/leaves.cpp rvk/water.cpp rvk/rain.cpp rvk/smoke.cpp rvk/clouds.cpp rvk/meshids.cpp rvk/statels.cpp rvk/night.cpp rvk/darkness.cpp rvk/knobs.cpp rvk/sky.cpp rvk/atmosphere.cpp rvk/mist.cpp rvk/sun.cpp rvk/terrain_sun.cpp rvk/terrain.cpp rvk/native_ground.cpp rvk/ground_clutter.cpp rvk/ground_pebbles.cpp rvk/wind.cpp rvk/sand_map.cpp rvk/sand_prints.cpp rvk/fsr2.cpp rvk/fsr3.cpp rvk/framegen.cpp ${FSR2_SOURCES} ${FFX_SOURCES} "${FFX_HEADERS_DIR}/ffx_shaders.stamp.h" ${RVK_SHADER_INCS} ${RVK_ASSET_INCS})
target_sources(rvk PRIVATE rvk/shared_terrain.cpp rvk/weathering.cpp rvk/optional_population.cpp rvk/rock_geometry.cpp)
target_link_libraries(rvk PUBLIC bcrypt)
add_executable(ao_vk_cache_warm tools/cache-warm.cpp proxy/native/stb_image.cpp)
set_target_properties(ao_vk_cache_warm PROPERTIES OUTPUT_NAME "ao-vk-cache-warm")
target_link_libraries(ao_vk_cache_warm PRIVATE rvk user32)
target_include_directories(ao_vk_cache_warm PRIVATE third_party)
# Driver shader compilation takes place inside this x86 process, before AO starts.
target_link_options(ao_vk_cache_warm PRIVATE "/LARGEADDRESSAWARE")

add_executable(ao_vk_prepare_materials tools/prepare-materials.cpp proxy/native/stb_image.cpp)
set_target_properties(ao_vk_prepare_materials PROPERTIES OUTPUT_NAME "ao-vk-prepare-materials")
target_include_directories(ao_vk_prepare_materials PRIVATE third_party)
target_link_libraries(ao_vk_prepare_materials PRIVATE rvk cabinet)

add_executable(material_cache_check tests/material_cache_check.cpp proxy/native/stb_image.cpp)
target_include_directories(material_cache_check PRIVATE third_party)
target_link_libraries(material_cache_check PRIVATE rvk cabinet)

add_executable(shadow_camera_check tests/shadow_camera_check.cpp)
target_include_directories(shadow_camera_check PRIVATE rvk)
target_include_directories(rvk PUBLIC rvk PRIVATE "${RVK_SHADER_OUT}" third_party third_party/fsr2)   # (stb: terrain.cpp decodes the embedded rock)
# Vulkan headers and VMA come from the SDK; /imsvc keeps their warnings quiet.
target_compile_options(rvk PUBLIC "/imsvc${VULKAN_SDK_DIR}/include")
target_compile_options(rvk PRIVATE /W3)
target_compile_definitions(rvk PRIVATE _CRT_SECURE_NO_WARNINGS)
target_link_libraries(rvk PUBLIC user32 synchronization)

add_executable(rvk_demo tests/rvk_demo.cpp proxy/native/stb_image.cpp)   # (stb: --pbr-maps, rvk/material_maps.h)
target_compile_definitions(rvk_demo PRIVATE _CRT_SECURE_NO_WARNINGS)
target_include_directories(rvk_demo PRIVATE third_party)
target_link_libraries(rvk_demo PRIVATE rvk)
target_link_options(rvk_demo PRIVATE /LARGEADDRESSAWARE)
add_executable(texture_upload_check tests/texture_upload_check.cpp proxy/native/stb_image.cpp)
target_include_directories(texture_upload_check PRIVATE third_party)
target_link_libraries(texture_upload_check PRIVATE rvk)
target_link_options(texture_upload_check PRIVATE /LARGEADDRESSAWARE)
target_link_options(rvk_demo PRIVATE "/MAP:${CMAKE_CURRENT_BINARY_DIR}/rvk_demo.map")   # for profiling (tools/profile-demo.sh)

add_executable(smoke_ring_check tests/smoke_ring_check.cpp proxy/native/stb_image.cpp)
target_include_directories(smoke_ring_check PRIVATE third_party)
target_link_libraries(smoke_ring_check PRIVATE rvk)

add_executable(threaded_worker_check tests/threaded_worker_check.cpp proxy/native/stb_image.cpp)
target_link_libraries(threaded_worker_check PRIVATE rvk)
target_include_directories(threaded_worker_check PRIVATE third_party)

add_executable(material_catalog_check tests/material_catalog_check.cpp)
target_include_directories(material_catalog_check PRIVATE rvk)
add_executable(preview23_artwork_check tests/preview23_artwork_check.cpp)
target_include_directories(preview23_artwork_check PRIVATE rvk)
add_executable(preview23_day_cycle_check tests/preview23_day_cycle_check.cpp)
target_include_directories(preview23_day_cycle_check PRIVATE rvk)

add_executable(shadow_cache_check tests/shadow_cache_check.cpp)
target_include_directories(shadow_cache_check PRIVATE proxy)
target_link_libraries(shadow_cache_check PRIVATE cabinet)
add_executable(diagnostic_walk_check tests/diagnostic_walk_check.cpp)
target_include_directories(diagnostic_walk_check PRIVATE proxy)
add_executable(attachment_index_check tests/attachment_index_check.cpp)
target_include_directories(attachment_index_check PRIVATE proxy)
add_executable(object_cache_check tests/object_cache_check.cpp)
target_include_directories(object_cache_check PRIVATE rvk)
target_compile_options(object_cache_check PRIVATE /UNDEBUG)
add_executable(grass_coverage_check tests/grass_coverage_check.cpp)
target_include_directories(grass_coverage_check PRIVATE rvk)
target_compile_options(grass_coverage_check PRIVATE /UNDEBUG)
add_executable(render_budget_check tests/render_budget_check.cpp)
target_include_directories(render_budget_check PRIVATE rvk)
target_compile_options(render_budget_check PRIVATE /UNDEBUG)
add_executable(rock_topology_check tests/rock_topology_check.cpp)
target_include_directories(rock_topology_check PRIVATE rvk)
target_compile_options(rock_topology_check PRIVATE /UNDEBUG)
add_executable(presentation_policy_check tests/presentation_policy_check.cpp)
add_executable(inferno_warmth_check tests/inferno_warmth_check.cpp)
target_include_directories(inferno_warmth_check PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(inferno_warmth_check PRIVATE /UNDEBUG)
add_executable(display_dpi_policy_check tests/display_dpi_policy_check.cpp)
target_include_directories(display_dpi_policy_check PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(display_dpi_policy_check PRIVATE /UNDEBUG)
add_executable(display_dpi_window_check tests/display_dpi_window_check.cpp)
target_include_directories(display_dpi_window_check PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(display_dpi_window_check PRIVATE /UNDEBUG)
target_link_libraries(display_dpi_window_check PRIVATE user32)
add_executable(display_mode_policy_check tests/display_mode_policy_check.cpp)
add_executable(framebuffer_transaction_check tests/framebuffer_transaction_check.cpp)
add_executable(target_resize_failure_check tests/target_resize_failure_check.cpp proxy/native/stb_image.cpp)
target_include_directories(target_resize_failure_check PRIVATE third_party)
target_link_libraries(target_resize_failure_check PRIVATE rvk)
target_compile_options(target_resize_failure_check PRIVATE /UNDEBUG)
add_executable(native_display_layout_check tests/native_display_layout_check.cpp)
add_executable(native_resize_integration_check tests/native_resize_integration_check.cpp)
target_include_directories(native_resize_integration_check PRIVATE proxy)
target_compile_options(native_resize_integration_check PRIVATE /UNDEBUG)
target_include_directories(native_display_layout_check PRIVATE proxy)
target_compile_options(native_display_layout_check PRIVATE /UNDEBUG)
target_include_directories(framebuffer_transaction_check PRIVATE proxy)
target_compile_options(framebuffer_transaction_check PRIVATE /UNDEBUG)
target_include_directories(display_mode_policy_check PRIVATE proxy)
target_link_libraries(display_mode_policy_check PRIVATE user32)
target_compile_options(display_mode_policy_check PRIVATE /UNDEBUG)
target_compile_definitions(display_mode_policy_check PRIVATE DISPLAY_MODE_CASES_PATH="${CMAKE_CURRENT_SOURCE_DIR}/tests/display-mode-options-cases.tsv")
add_executable(shadow_clusters_check tests/shadow_clusters_check.cpp)
target_include_directories(shadow_clusters_check PRIVATE rvk)
target_compile_options(shadow_clusters_check PRIVATE /UNDEBUG)
target_include_directories(presentation_policy_check PRIVATE rvk)
target_compile_options(presentation_policy_check PRIVATE /UNDEBUG)
add_executable(swapchain_policy_check tests/swapchain_policy_check.cpp)
target_include_directories(swapchain_policy_check PRIVATE rvk)
target_compile_options(swapchain_policy_check PRIVATE "/imsvc${VULKAN_SDK_DIR}/include")
add_executable(playfield_context_check tests/playfield_context_check.cpp proxy/native/stb_image.cpp)
target_include_directories(playfield_context_check PRIVATE third_party)
target_link_libraries(playfield_context_check PRIVATE rvk)
add_executable(presentation_surface_check tests/presentation_surface_check.cpp proxy/native/stb_image.cpp)
target_include_directories(presentation_surface_check PRIVATE third_party)
target_link_libraries(presentation_surface_check PRIVATE rvk user32)
add_executable(lightning_policy_check tests/lightning_policy_check.cpp)
target_include_directories(lightning_policy_check PRIVATE rvk)
target_compile_options(lightning_policy_check PRIVATE /UNDEBUG)
add_executable(interior_lighting_check tests/interior_lighting_check.cpp)
target_include_directories(interior_lighting_check PRIVATE rvk)
target_compile_options(interior_lighting_check PRIVATE /UNDEBUG)
add_executable(foliage_alpha_check tests/foliage_alpha_check.cpp)
target_include_directories(foliage_alpha_check PRIVATE rvk)
target_compile_options(foliage_alpha_check PRIVATE /UNDEBUG)

# Native replacements against the original code they replace (run with tools/native-check.sh).
add_executable(native_check tests/native_check.cpp)
target_link_libraries(native_check PRIVATE randy_native)
add_executable(window_bounds_check tests/window_bounds_check.cpp)
target_link_libraries(window_bounds_check PRIVATE randy_native)

# Crash and hang reports in the cases that matter (run with tools/crash-check.sh).
add_executable(crash_check tests/crash_check.cpp)
target_link_libraries(crash_check PRIVATE randy_native)

# Boots the real randy31 renderer outside the game (run with tools/randy-harness.sh).
add_executable(randy_harness tests/randy_harness.cpp)
target_compile_definitions(randy_harness PRIVATE _CRT_SECURE_NO_WARNINGS)
target_link_libraries(randy_harness PRIVATE user32)





add_executable(skin_lifetime_check tests/skin_lifetime_check.cpp proxy/native/stb_image.cpp)
target_include_directories(skin_lifetime_check PRIVATE third_party)
target_link_libraries(skin_lifetime_check PRIVATE rvk)

# Preview 23 isolated regression programs (no AO process is created).
add_executable(startup_progress_check tests/startup_progress_check.cpp proxy/native/stb_image.cpp)
add_executable(vivid_tone_check tests/vivid_tone_check.cpp proxy/native/stb_image.cpp)
target_link_libraries(vivid_tone_check PRIVATE rvk)
target_include_directories(vivid_tone_check PRIVATE third_party)
target_link_libraries(startup_progress_check PRIVATE rvk user32 gdi32)
target_include_directories(startup_progress_check PRIVATE third_party)
add_executable(preview23_settings_check tests/preview23_settings_check.cpp)
  add_executable(zoning_policy_check tests/zoning_policy_check.cpp)
  add_executable(tooltip_delay_check tests/tooltip_delay_check.cpp proxy/native/tooltip_delay.cpp proxy/native/client_build.cpp)
  target_include_directories(tooltip_delay_check PRIVATE proxy third_party)
  add_executable(huge_shadow_policy_check tests/huge_shadow_policy_check.cpp)
  add_executable(lava_lighting_check tests/lava_lighting_check.cpp)
  target_include_directories(lava_lighting_check PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  add_executable(zoning_window_check tests/zoning_window_check.cpp proxy/native/stb_image.cpp)
  target_include_directories(zoning_window_check PRIVATE proxy third_party rvk)
  target_link_libraries(zoning_window_check PRIVATE rvk user32 gdi32)
target_include_directories(preview23_settings_check PRIVATE proxy)
add_executable(horizon_catalog_export apps/horizon/native/catalog_export.cpp)
target_include_directories(horizon_catalog_export PRIVATE proxy rvk)


add_executable(fsr_lifecycle_check tests/fsr_lifecycle_check.cpp proxy/native/stb_image.cpp)
add_executable(framegen_pacing_check tests/framegen_pacing_check.cpp)
add_executable(framegen_wait_check tests/framegen_wait_check.cpp)
add_executable(framegen_guard_check tests/framegen_guard_check.cpp)
target_include_directories(framegen_guard_check PRIVATE "${FFX_SDK}/include" "${FFX_SDK}/src/backends/vk/FrameInterpolationSwapchain")
target_link_libraries(framegen_guard_check PRIVATE rvk user32)
target_link_libraries(framegen_wait_check PRIVATE rvk user32)
target_include_directories(framegen_pacing_check PRIVATE "${FFX_SDK}/src/backends/vk/FrameInterpolationSwapchain")
target_include_directories(fsr_lifecycle_check PRIVATE third_party)
target_link_libraries(fsr_lifecycle_check PRIVATE rvk user32)

add_executable(framegen_present_check tests/framegen_present_check.cpp proxy/native/stb_image.cpp)
target_include_directories(framegen_present_check PRIVATE third_party "${FFX_SDK}/include" "${FFX_SDK}/src/backends/vk/FrameInterpolationSwapchain")
target_link_libraries(framegen_present_check PRIVATE rvk user32)

add_executable(fsr_init_failure_check tests/fsr_init_failure_check.cpp)
target_include_directories(fsr_init_failure_check PRIVATE third_party/ffx-sdk/include)
target_link_libraries(fsr_init_failure_check PRIVATE rvk)

add_executable(threaded_message_check tests/threaded_message_check.cpp proxy/native/stb_image.cpp)
target_include_directories(threaded_message_check PRIVATE third_party)
target_link_libraries(threaded_message_check PRIVATE rvk user32)

add_executable(fullscreen_fallback_check tests/fullscreen_fallback_check.cpp)
target_link_libraries(fullscreen_fallback_check PRIVATE user32 dxguid)
add_executable(window_repaint_check tests/window_repaint_check.cpp)
target_link_libraries(window_repaint_check PRIVATE user32 gdi32 dxguid)

add_executable(fsr_support_check tests/fsr_support_check.cpp)
target_include_directories(fsr_support_check PRIVATE rvk)

add_executable(rock_clusters_check tests/rock_clusters_check.cpp)
target_include_directories(rock_clusters_check PRIVATE rvk)
add_executable(occlusion_policy_check tests/occlusion_policy_check.cpp)
target_include_directories(occlusion_policy_check PRIVATE proxy)
if(MSVC)
  target_compile_options(rock_clusters_check PRIVATE /UNDEBUG)
  target_compile_options(occlusion_policy_check PRIVATE /UNDEBUG)
else()
  target_compile_options(rock_clusters_check PRIVATE -UNDEBUG)
  target_compile_options(occlusion_policy_check PRIVATE -UNDEBUG)
endif()

add_executable(stability_audit_check tests/stability_audit_check.cpp proxy/native/stb_image.cpp)
set_target_properties(stability_audit_check PROPERTIES OUTPUT_NAME stability_audit_current)
target_include_directories(stability_audit_check PRIVATE third_party)
target_link_libraries(stability_audit_check PRIVATE rvk)

add_executable(stability_soak_check tests/stability_soak_check.cpp proxy/native/stb_image.cpp)
target_include_directories(stability_soak_check PRIVATE third_party)
target_link_libraries(stability_soak_check PRIVATE rvk psapi)

add_executable(skin_allocation_check tests/skin_allocation_check.cpp proxy/native/stb_image.cpp)
target_include_directories(skin_allocation_check PRIVATE third_party)
target_link_libraries(skin_allocation_check PRIVATE rvk)

add_executable(prepared_integrity_check tests/prepared_integrity_check.cpp proxy/native/stb_image.cpp)
target_include_directories(prepared_integrity_check PRIVATE third_party)
target_link_libraries(prepared_integrity_check PRIVATE rvk cabinet)

add_executable(vc10_bounds_check tests/vc10_bounds_check.cpp)
target_include_directories(vc10_bounds_check PRIVATE proxy)
add_executable(vc10_string_check tests/vc10_string_check.cpp proxy/native/vc10.cpp)
target_include_directories(vc10_string_check PRIVATE proxy)

add_executable(surface_lifetime_check tests/surface_lifetime_check.cpp)
target_link_libraries(surface_lifetime_check PRIVATE user32 dxguid)

add_executable(material_upload_failure_check tests/material_upload_failure_check.cpp)
add_executable(area_haze_check tests/area_haze_check.cpp)
target_link_libraries(area_haze_check PRIVATE rvk)
add_executable(cyberpunk_style_check tests/cyberpunk_style_check.cpp)
target_include_directories(material_upload_failure_check PRIVATE rvk third_party)
target_link_libraries(material_upload_failure_check PRIVATE rvk)

add_executable(stability_leak_check tests/stability_soak_check.cpp tests/test_heap_trace.cpp proxy/native/stb_image.cpp)
target_compile_definitions(stability_leak_check PRIVATE AOVK_TEST_HEAP_TRACE=1)
target_include_directories(stability_leak_check PRIVATE third_party)
target_link_libraries(stability_leak_check PRIVATE rvk psapi)

target_link_options(stability_leak_check PRIVATE "/MAP:${CMAKE_CURRENT_BINARY_DIR}/stability_leak_check.map")

add_executable(ship_environment_check tests/ship_environment_check.cpp)
target_include_directories(ship_environment_check PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
if(MSVC OR CMAKE_CXX_SIMULATE_ID STREQUAL "MSVC")
 target_compile_options(ship_environment_check PRIVATE /UNDEBUG)
else()
 target_compile_options(ship_environment_check PRIVATE -UNDEBUG)
endif()

add_executable(world_life_check tests/world_life_check.cpp)
add_executable(fractured_rock_check tests/fractured_rock_check.cpp)
target_include_directories(fractured_rock_check PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
if(MSVC OR CMAKE_CXX_SIMULATE_ID STREQUAL "MSVC")
 target_compile_options(fractured_rock_check PRIVATE /UNDEBUG)
else()
 target_compile_options(fractured_rock_check PRIVATE -UNDEBUG)
endif()
target_include_directories(world_life_check PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
if(MSVC OR CMAKE_CXX_SIMULATE_ID STREQUAL "MSVC")
 target_compile_options(world_life_check PRIVATE /UNDEBUG)
else()
 target_compile_options(world_life_check PRIVATE -UNDEBUG)
endif()
