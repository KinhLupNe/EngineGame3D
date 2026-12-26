cmake_minimum_required(VERSION 3.24)

project(EngineGame3D LANGUAGES CXX)

if (NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif ()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Đọc quá cuối danh sách, đọc optional rỗng... thì dừng ngay và báo đúng dòng, kể cả bản chạy nhanh
if (MSVC)
    add_compile_definitions(_MSVC_STL_HARDENING=1 _MSVC_STL_USE_ABORT_AS_DOOM_FUNCTION=1)
endif ()

# ---------------- Jolt Physics (giấy phép MIT), CMake tự tải về khi build lần đầu ----------------
include(FetchContent)
# Thư viện C++ của Microsoft nằm luôn trong file chạy, máy người chơi khỏi phải cài thêm gì
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>" CACHE STRING "" FORCE)
set(USE_STATIC_MSVC_RUNTIME_LIBRARY ON CACHE BOOL "" FORCE)
set(OVERRIDE_CXX_FLAGS OFF CACHE BOOL "" FORCE)
set(INTERPROCEDURAL_OPTIMIZATION OFF CACHE BOOL "" FORCE)
set(ENABLE_ALL_WARNINGS OFF CACHE BOOL "" FORCE)
set(ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
set(GENERATE_DEBUG_SYMBOLS OFF CACHE BOOL "" FORCE)
set(FLOATING_POINT_EXCEPTIONS_ENABLED OFF CACHE BOOL "" FORCE)
foreach (UNUSED DEBUG_RENDERER_IN_DEBUG_AND_RELEASE PROFILER_IN_DEBUG_AND_RELEASE ENABLE_OBJECT_STREAM
        JPH_USE_DX12 JPH_USE_VK JPH_USE_CPU_COMPUTE)
    set(${UNUSED} OFF CACHE BOOL "" FORCE)
endforeach ()
FetchContent_Declare(JoltPhysics
        URL https://github.com/jrouwe/JoltPhysics/archive/refs/tags/v5.7.0.tar.gz
        URL_HASH SHA256=9a0a405f2375dc4bd9f72486c56e1cbc7794c6a62e42fc48fadea45dfc93dacc
        DOWNLOAD_EXTRACT_TIMESTAMP OFF
        SOURCE_SUBDIR Build
)
FetchContent_MakeAvailable(JoltPhysics)

# Release: cho phép gộp hàm giữa các file .cpp (Vec3, Mat4... nằm trong Math.cpp)
set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)

if (MSVC)
    add_compile_options(/utf-8) # mã nguồn có chú thích tiếng Việt
    # bản chạy nhanh vẫn kèm tên hàm và số dòng (file .pdb), để lúc sập biết sập ở đâu
    add_compile_options(/Z7)
    add_link_options(/DEBUG /OPT:REF /OPT:ICF)
endif ()

# Mọi #include đều viết từ thư mục gốc: "engine/...", "games/..."
include_directories(${CMAKE_SOURCE_DIR})

# ---------------- giao diện của cửa sổ biên tập (Dear ImGui, ImGuizmo, giấy phép MIT) ----------------
add_library(imgui STATIC
        third_party/imgui/imgui.cpp
        third_party/imgui/imgui_draw.cpp
        third_party/imgui/imgui_tables.cpp
        third_party/imgui/imgui_widgets.cpp
        third_party/imgui/backends/imgui_impl_dx11.cpp
        third_party/imgui/backends/imgui_impl_win32.cpp
        third_party/imguizmo/ImGuizmo.cpp
)
target_include_directories(imgui PUBLIC third_party/imgui)

# ---------------- engine: dùng chung, không được gọi tới modules hay games ----------------
add_library(engine STATIC
        engine/anim/AnimatedModel.cpp
        engine/anim/ModelFile.cpp
        engine/app/PhotoMode.cpp
        engine/app/Replay.cpp
        engine/app/RunGame.cpp
        engine/app/Actions.cpp
        engine/app/Assets.cpp
        engine/audio/Audio.cpp
        engine/data/Data.cpp
        engine/draw/Canvas.cpp
        engine/draw/Font.cpp
        engine/editor/Editor.cpp
        engine/editor/EditorPanels.cpp
        engine/editor/LogWindow.cpp
        engine/editor/ToolWindow.cpp
        engine/math/Math.cpp
        engine/physics/Body.cpp
        engine/platform/AssetPath.cpp
        engine/platform/CaptionText.cpp
        engine/platform/CrashHandler.cpp
        engine/platform/CursorCover.cpp
        engine/platform/ImageFile.cpp
        engine/platform/Log.cpp
        engine/platform/MouseCapture.cpp
        engine/platform/Parallel.cpp
        engine/platform/TerminalDisplay.cpp
        engine/platform/WindowDisplay.cpp
        engine/render/AmbientLight.cpp
        engine/render/Bloom.cpp
        engine/render/BounceLight.cpp
        engine/render/BoxTree.cpp
        engine/render/Clouds.cpp
        engine/render/Culling.cpp
        engine/render/DayCycle.cpp
        engine/render/DistantLight.cpp
        engine/render/FragmentShader.cpp
        engine/render/FrameBuffer.cpp
        engine/render/GpuTracer.cpp
        engine/render/GpuWorld.cpp
        engine/render/LampShadow.cpp
        engine/render/Mist.cpp
        engine/render/PathTracer.cpp
        engine/render/Reflector.cpp
        engine/render/Pipeline.cpp
        engine/render/Render.cpp
        engine/render/ShadowMap.cpp
        engine/render/Sky.cpp
        engine/render/SkyLight.cpp
        engine/render/Texture.cpp
        engine/scene/Camera.cpp
        engine/scene/CameraRig.cpp
        engine/scene/Decal.cpp
        engine/scene/Mesh.cpp
        engine/scene/Model.cpp
        engine/scene/Particles.cpp
        engine/scene/Pick.cpp
        engine/scene/Scene.cpp
        engine/stage/MaterialLibrary.cpp
        engine/stage/Stage.cpp
)

target_link_libraries(engine PRIVATE imgui)

# Mã chạy trên card màn hình: fxc (có sẵn trong Windows SDK) biên dịch thành file .h rồi gộp vào engine
find_program(FXC fxc HINTS "$ENV{WindowsSdkVerBinPath}/x64" "$ENV{WindowsSdkDir}/bin/$ENV{WindowsSDKVersion}/x64" REQUIRED)
set(TRACER_SHADER ${CMAKE_SOURCE_DIR}/engine/render/shaders/PathTracer.hlsl)
file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/generated/shaders)
foreach (STAGE Trace TraceLive Gather Prepare Smooth Finish)
    set(SHADER_HEADER ${CMAKE_BINARY_DIR}/generated/shaders/${STAGE}.h)
    add_custom_command(OUTPUT ${SHADER_HEADER}
            COMMAND ${FXC} /nologo /T cs_5_0 /O3 /E ${STAGE} /Vn ${STAGE}Code /Fh ${SHADER_HEADER} ${TRACER_SHADER}
            DEPENDS ${TRACER_SHADER} COMMENT "Shader ${STAGE}" VERBATIM)
    target_sources(engine PRIVATE ${SHADER_HEADER})
endforeach ()
target_include_directories(engine PRIVATE ${CMAKE_BINARY_DIR}/generated)

# vật lý để riêng, vì chỉ file này được biết tới Jolt
add_library(physics STATIC engine/physics/Physics.cpp engine/physics/StageBodies.cpp)
target_link_libraries(physics PUBLIC engine PRIVATE Jolt)

# ---------------- modules: phần phụ, chỉ một số thể loại game cần ----------------
# thế giới ghép từ khối vuông
add_library(voxel STATIC
        modules/voxel/World.cpp
        modules/voxel/WorldMesh.cpp
        modules/voxel/WorldModels.cpp
)
target_link_libraries(voxel PUBLIC engine)

# dựng hình, vẽ ảnh, tạo tiếng và nhạc bằng công thức
add_library(craft STATIC modules/craft/Plants.cpp modules/craft/Shapes.cpp modules/craft/Synth.cpp modules/craft/Terrain.cpp)
target_link_libraries(craft PUBLIC engine)

# ---------------- games: mỗi game một thư mục, hai file chạy ----------------
# add_game(tên file.cpp... MODULES module...): biên dịch games/<tên> thành <tên>_terminal.exe chạy trong
# terminal và <tên>_do_hoa.exe chạy trong cửa sổ đồ họa, rồi chép assets ra cạnh chúng. Hai file cùng một mã,
# chỉ khác loại chương trình (console hay cửa sổ), engine nhìn vào đó mà biết hiện ở đâu.
function(add_game NAME)
    cmake_parse_arguments(GAME "" "" "MODULES" ${ARGN})
    add_library(${NAME}_code OBJECT ${GAME_UNPARSED_ARGUMENTS})
    target_link_libraries(${NAME}_code PUBLIC engine physics ${GAME_MODULES})
    set(FOLDER ${CMAKE_BINARY_DIR}/games/${NAME})
    foreach (PROGRAM ${NAME}_terminal ${NAME}_do_hoa)
        add_executable(${PROGRAM} ${CMAKE_SOURCE_DIR}/engine/platform/utf8.manifest)
        target_link_libraries(${PROGRAM} PRIVATE ${NAME}_code)
        set_target_properties(${PROGRAM} PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${FOLDER} LINKER_LANGUAGE CXX)
    endforeach ()
    set_target_properties(${NAME}_do_hoa PROPERTIES WIN32_EXECUTABLE TRUE)
    target_link_options(${NAME}_do_hoa PRIVATE /ENTRY:mainCRTStartup) # vẫn bắt đầu từ main như bản kia
    add_custom_target(${NAME} ALL DEPENDS ${NAME}_terminal ${NAME}_do_hoa)
    # có file này là bản build trên máy viết game, "build.cmd pack" không chép nó theo
    file(GENERATE OUTPUT ${FOLDER}/assets-goc.txt CONTENT "${CMAKE_SOURCE_DIR}/games/${NAME}/assets")
    if (EXISTS ${CMAKE_SOURCE_DIR}/games/${NAME}/assets)
        add_custom_command(TARGET ${NAME} POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_directory
                ${CMAKE_SOURCE_DIR}/games/${NAME}/assets ${FOLDER}/assets)
    endif ()
endfunction()

add_game(hust
        games/hust/main.cpp
        games/hust/Blocks.cpp
        games/hust/HustGame.cpp
        games/hust/Player.cpp
        MODULES voxel
)

# cảnh đầu tiên của engine, dựng lại từ mã tháng 8/2025
add_game(hust_goc games/hust_goc/main.cpp)

# cảnh thử vật lý, không dùng khối
add_game(physics_demo games/physics_demo/main.cpp)

# phòng dựng màn chơi, mở sẵn cửa sổ biên tập
add_game(studio games/studio/main.cpp)

# sân chơi phô diễn mọi thứ engine làm được
add_game(showcase games/showcase/main.cpp MODULES craft)

# game vượt chướng ngại vật trên các đảo bay
add_game(leo_may games/leo_may/main.cpp MODULES craft)

# phiêu lưu hành động: hiệp sĩ đi tìm năm mảnh mặt trời
add_game(mat_troi_vo
        games/mat_troi_vo/main.cpp
        games/mat_troi_vo/Foe.cpp
        games/mat_troi_vo/Forest.cpp
        games/mat_troi_vo/Hero.cpp
        MODULES craft
)

# đua tàu lơ lửng tương lai, bốn thế giới, tám đường đua
add_game(luot_sang
        games/luot_sang/main.cpp
        games/luot_sang/Race.cpp
        games/luot_sang/Ship.cpp
        games/luot_sang/Songs.cpp
        games/luot_sang/Track.cpp
        games/luot_sang/World.cpp
        MODULES craft
)

# ---------------- bài thử cho engine: build.cmd test ----------------
add_executable(engine_tests tests/engine_tests.cpp engine/platform/utf8.manifest)
target_link_libraries(engine_tests PRIVATE engine physics voxel)
target_compile_definitions(engine_tests PRIVATE KNIGHT_FILE="${CMAKE_SOURCE_DIR}/games/physics_demo/assets/knight.glb"
                           TEST_FOLDER="${CMAKE_BINARY_DIR}/engine_tests_tam")
add_executable(world_tests tests/world_tests.cpp engine/platform/utf8.manifest)
target_link_libraries(world_tests PRIVATE engine physics)
target_compile_definitions(world_tests PRIVATE KNIGHT_FILE="${CMAKE_SOURCE_DIR}/games/physics_demo/assets/knight.glb"
                           TEST_FOLDER="${CMAKE_BINARY_DIR}/world_tests_tam")
add_executable(feature_tests tests/feature_tests.cpp engine/platform/utf8.manifest)
target_link_libraries(feature_tests PRIVATE engine physics)
target_compile_definitions(feature_tests PRIVATE KNIGHT_FILE="${CMAKE_SOURCE_DIR}/games/physics_demo/assets/knight.glb"
                           TEST_FOLDER="${CMAKE_BINARY_DIR}/feature_tests_tam")
