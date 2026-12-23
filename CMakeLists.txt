cmake_minimum_required(VERSION 3.15)

project(EngineGame3D LANGUAGES CXX)

if (NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif ()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Release: cho phép gộp hàm giữa các file .cpp (Vec3, Mat4... nằm trong Math.cpp)
set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)

if (MSVC)
    add_compile_options(/utf-8) # mã nguồn có chú thích tiếng Việt
endif ()

# Mọi #include đều viết từ thư mục gốc: "engine/...", "games/..."
include_directories(${CMAKE_SOURCE_DIR})

# ---------------- engine: dùng chung, không được gọi tới modules hay games ----------------
add_library(engine STATIC
        engine/math/Math.cpp
        engine/physics/Body.cpp
        engine/platform/AssetPath.cpp
        engine/platform/CursorCover.cpp
        engine/platform/ImageFile.cpp
        engine/platform/MouseCapture.cpp
        engine/platform/TerminalDisplay.cpp
        engine/platform/WindowDisplay.cpp
        engine/render/AmbientLight.cpp
        engine/render/Culling.cpp
        engine/render/DayCycle.cpp
        engine/render/DistantLight.cpp
        engine/render/FragmentShader.cpp
        engine/render/FrameBuffer.cpp
        engine/render/Pipeline.cpp
        engine/render/Render.cpp
        engine/render/ShadowMap.cpp
        engine/render/Sky.cpp
        engine/render/Texture.cpp
        engine/scene/Camera.cpp
        engine/scene/Mesh.cpp
        engine/scene/Model.cpp
        engine/scene/Scene.cpp
)

# ---------------- modules: phần phụ, chỉ một số thể loại game cần ----------------
# thế giới ghép từ khối vuông
add_library(voxel STATIC
        modules/voxel/World.cpp
        modules/voxel/WorldMesh.cpp
)
target_link_libraries(voxel PUBLIC engine)

# ---------------- games: mỗi game một thư mục, một file chạy ----------------
# add_game(tên file.cpp...): biên dịch games/<tên> và chép assets ra cạnh file chạy
function(add_game NAME)
    add_executable(${NAME} ${ARGN})
    target_link_libraries(${NAME} PRIVATE engine)
    set_target_properties(${NAME} PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/games/${NAME})
    add_custom_command(TARGET ${NAME} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_SOURCE_DIR}/games/${NAME}/assets $<TARGET_FILE_DIR:${NAME}>/assets)
endfunction()

add_game(hust
        games/hust/main.cpp
        games/hust/Blocks.cpp
        games/hust/Game.cpp
        games/hust/GameRender.cpp
        games/hust/Player.cpp
)
target_link_libraries(hust PRIVATE voxel)

# ---------------- bài thử cho engine: build.cmd test ----------------
add_executable(engine_tests tests/engine_tests.cpp)
target_link_libraries(engine_tests PRIVATE engine voxel)
