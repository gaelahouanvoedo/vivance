cmake_minimum_required(VERSION 3.28)
project(AfriLife VERSION 0.4.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(AFL_SHADER_OUTPUT_DIR ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/shaders)

# Chasse aux erreurs mémoire (préréglage « asan ») : AddressSanitizer sur tout le code, dépendances comprises. Le
# runtime d'ASan est une DLL sous MinGW : pas d'édition de liens statique dans ce mode (lancer avec le dossier bin de
# llvm-mingw dans le PATH). Les builds debug et release restent liés statiquement.
option(AFL_ASAN "Compiler avec AddressSanitizer" OFF)
set(AFL_STATIC_LINK -static)
if(AFL_ASAN)
    add_compile_options(-fsanitize=address -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address)
    set(AFL_STATIC_LINK "")
endif()

list(APPEND CMAKE_MODULE_PATH ${CMAKE_SOURCE_DIR}/cmake)
include(Dependencies)
include(Shaders)

enable_testing()

add_subdirectory(engine)
add_subdirectory(game)
