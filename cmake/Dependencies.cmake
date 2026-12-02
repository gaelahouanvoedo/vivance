# Dépendances tierces du moteur, téléchargées et compilées avec le projet (aucune installation système).
include(FetchContent)
set(FETCHCONTENT_QUIET OFF)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)

# --- Vulkan : en-têtes officiels + volk (chargement dynamique du pilote, pas de SDK requis)
FetchContent_Declare(VulkanHeaders GIT_REPOSITORY https://github.com/KhronosGroup/Vulkan-Headers.git
                     GIT_TAG v1.4.350 GIT_SHALLOW TRUE)
FetchContent_Declare(volk GIT_REPOSITORY https://github.com/zeux/volk.git
                     GIT_TAG 1.4.350 GIT_SHALLOW TRUE SOURCE_SUBDIR _none)

# --- Plateforme : fenêtre, entrées, temps
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_Declare(SDL3 GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
                     GIT_TAG release-3.4.20 GIT_SHALLOW TRUE)

# --- Utilitaires
FetchContent_Declare(glm GIT_REPOSITORY https://github.com/g-truc/glm.git GIT_TAG 1.0.3 GIT_SHALLOW TRUE)
FetchContent_Declare(spdlog GIT_REPOSITORY https://github.com/gabime/spdlog.git GIT_TAG v1.17.0 GIT_SHALLOW TRUE)
FetchContent_Declare(pugixml GIT_REPOSITORY https://github.com/zeux/pugixml.git GIT_TAG v1.15 GIT_SHALLOW TRUE)

# --- Compilateur de shaders GLSL -> SPIR-V (outil de build)
set(ENABLE_OPT OFF CACHE BOOL "" FORCE)
set(ENABLE_HLSL OFF CACHE BOOL "" FORCE)
set(ENABLE_GLSLANG_BINARIES ON CACHE BOOL "" FORCE)
set(GLSLANG_TESTS OFF CACHE BOOL "" FORCE)
set(GLSLANG_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
set(ENABLE_SPVREMAPPER OFF CACHE BOOL "" FORCE)
FetchContent_Declare(glslang GIT_REPOSITORY https://github.com/KhronosGroup/glslang.git
                     GIT_TAG 16.6.0 GIT_SHALLOW TRUE)

# --- Mémoire GPU, images, sauvegardes
FetchContent_Declare(VulkanMemoryAllocator GIT_REPOSITORY https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator.git
                     GIT_TAG v3.5.0 GIT_SHALLOW TRUE SOURCE_SUBDIR _none)
FetchContent_Declare(cgltf GIT_REPOSITORY https://github.com/jkuhlmann/cgltf.git
                     GIT_TAG v1.15 GIT_SHALLOW TRUE SOURCE_SUBDIR _none)
FetchContent_Declare(stb GIT_REPOSITORY https://github.com/nothings/stb.git
                     GIT_TAG 6b5799bae8a1fe3792691ef4b72ae26434c3e799 SOURCE_SUBDIR _none)
set(JSON_BuildTests OFF CACHE BOOL "" FORCE)
FetchContent_Declare(nlohmann_json GIT_REPOSITORY https://github.com/nlohmann/json.git
                     GIT_TAG v3.12.0 GIT_SHALLOW TRUE)

# --- Interface : RmlUi (HTML/CSS) + FreeType pour le rendu des polices
set(FT_DISABLE_ZLIB ON CACHE BOOL "" FORCE)
set(FT_DISABLE_BZIP2 ON CACHE BOOL "" FORCE)
set(FT_DISABLE_PNG ON CACHE BOOL "" FORCE)
set(FT_DISABLE_HARFBUZZ ON CACHE BOOL "" FORCE)
set(FT_DISABLE_BROTLI ON CACHE BOOL "" FORCE)
FetchContent_Declare(freetype GIT_REPOSITORY https://github.com/freetype/freetype.git
                     GIT_TAG VER-2-15-0 GIT_SHALLOW TRUE)
set(RMLUI_SAMPLES OFF CACHE BOOL "" FORCE)
set(RMLUI_PRECOMPILED_HEADERS OFF CACHE BOOL "" FORCE)
set(RMLUI_FONT_ENGINE "freetype" CACHE STRING "" FORCE)
FetchContent_Declare(RmlUi GIT_REPOSITORY https://github.com/mikke89/RmlUi.git
                     GIT_TAG 6.3 GIT_SHALLOW TRUE)

FetchContent_MakeAvailable(VulkanHeaders volk SDL3 glm spdlog pugixml glslang
                           VulkanMemoryAllocator cgltf stb nlohmann_json freetype)
# RmlUi cherche FreeType avec find_package : cmake/FindFreetype.cmake lui fournit la cible compilée ci-dessus.
FetchContent_MakeAvailable(RmlUi)

# Outils de build hors du dossier du jeu (bin/ ne contient que ce qui sera distribué).
set_target_properties(glslang-standalone PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tools)

add_library(volk STATIC ${volk_SOURCE_DIR}/volk.c)
target_include_directories(volk PUBLIC ${volk_SOURCE_DIR})
target_link_libraries(volk PUBLIC Vulkan::Headers)
target_compile_definitions(volk PUBLIC VK_NO_PROTOTYPES)

add_library(vma INTERFACE)
target_include_directories(vma SYSTEM INTERFACE ${vulkanmemoryallocator_SOURCE_DIR}/include)

add_library(cgltf INTERFACE)
target_include_directories(cgltf SYSTEM INTERFACE ${cgltf_SOURCE_DIR})

add_library(stb INTERFACE)
target_include_directories(stb SYSTEM INTERFACE ${stb_SOURCE_DIR})

# Intégration SDL3 fournie par RmlUi (entrées clavier/souris, curseurs, presse-papiers).
add_library(rmlui_platform_sdl STATIC ${rmlui_SOURCE_DIR}/Backends/RmlUi_Platform_SDL.cpp)
target_include_directories(rmlui_platform_sdl PUBLIC ${rmlui_SOURCE_DIR}/Backends)
target_compile_definitions(rmlui_platform_sdl PUBLIC RMLUI_SDL_VERSION_MAJOR=3)
target_link_libraries(rmlui_platform_sdl PUBLIC RmlUi::RmlUi SDL3::SDL3-static)
