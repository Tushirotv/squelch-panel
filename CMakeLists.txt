cmake_minimum_required(VERSION 3.28)
project(squelch-panel VERSION 0.6.0 LANGUAGES CXX)

# Cabecalhos do OBS 33.0.3 e Qt em dependencias/; obs.lib e obs-frontend-api.lib saem do OBS instalado (compilar.ps1)
set(DEPS "${CMAKE_CURRENT_SOURCE_DIR}/dependencias")
set(OBS_SRC "${DEPS}/obs-studio/obs-studio-33.0.3")
list(APPEND CMAKE_PREFIX_PATH "${DEPS}/qt6")
find_package(Qt6 REQUIRED COMPONENTS Core Network Widgets)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

add_library(squelch-panel MODULE src/plugin.cpp src/painel.cpp src/painel.hpp src/destino.cpp src/destino.hpp src/config.cpp src/config.hpp
	src/conexao.cpp src/conexao.hpp src/chat.cpp src/chat.hpp src/painelchat.cpp src/painelchat.hpp src/sobreposicao.cpp src/sobreposicao.hpp src/icones.cpp src/icones.hpp
	src/contas.cpp src/contas.hpp src/infolive.cpp src/infolive.hpp src/painelinfo.cpp src/painelinfo.hpp)
target_include_directories(squelch-panel PRIVATE src)
target_include_directories(squelch-panel SYSTEM PRIVATE "${OBS_SRC}/libobs" "${OBS_SRC}/frontend/api" "${DEPS}/obs-deps/include")
target_link_directories(squelch-panel PRIVATE "${DEPS}/lib-obs")
target_link_libraries(squelch-panel PRIVATE obs obs-frontend-api crypt32 winhttp Qt6::Core Qt6::Network Qt6::Widgets)
target_compile_definitions(squelch-panel PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN PLUGIN_VERSAO="${PROJECT_VERSION}")
target_compile_options(squelch-panel PRIVATE /MP /W3 /utf-8 /permissive- /Zc:__cplusplus)

# Testes fora do OBS: cmake --build build --config Release --target teste
add_executable(teste EXCLUDE_FROM_ALL testes/teste.cpp testes/contas.cpp src/painelchat.cpp src/painelchat.hpp src/config.cpp src/config.hpp src/destino.hpp src/destino.cpp src/icones.cpp src/icones.hpp src/conexao.cpp src/conexao.hpp src/chat.cpp src/chat.hpp src/sobreposicao.cpp src/sobreposicao.hpp
	src/contas.cpp src/contas.hpp src/infolive.cpp src/infolive.hpp src/painelinfo.cpp src/painelinfo.hpp)
target_include_directories(teste SYSTEM PRIVATE "${OBS_SRC}/libobs" "${OBS_SRC}/frontend/api" "${DEPS}/obs-deps/include")
target_include_directories(teste PRIVATE src)
target_link_directories(teste PRIVATE "${DEPS}/lib-obs")
target_link_libraries(teste PRIVATE obs obs-frontend-api crypt32 winhttp Qt6::Core Qt6::Network Qt6::Widgets)
target_compile_definitions(teste PRIVATE TESTES UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
target_compile_options(teste PRIVATE /MP /W3 /utf-8 /permissive- /Zc:__cplusplus)
