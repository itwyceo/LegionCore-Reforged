# Copyright (C) 2008-2017 TrinityCore <http://www.trinitycore.org/>
#
# This file is free software; as a special exception the author gives
# unlimited permission to copy and/or distribute it, with or without
# modifications, as long as this notice is preserved.
#
# This program is distributed in the hope that it will be useful, but
# WITHOUT ANY WARRANTY, to the extent permitted by law; without even the
# implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.

CollectSourceFiles(
  ${CMAKE_CURRENT_SOURCE_DIR}
  PRIVATE_SOURCES
  # Exclude
  ${CMAKE_CURRENT_SOURCE_DIR}/PrecompiledHeaders)

if (USE_COREPCH)
  set(PRIVATE_PCH_HEADER PrecompiledHeaders/gamePCH.h)
endif ()

GroupSources(${CMAKE_CURRENT_SOURCE_DIR})

add_library(game
  ${PRIVATE_SOURCES}
)

CollectIncludeDirectories(
  ${CMAKE_CURRENT_SOURCE_DIR}
  PUBLIC_INCLUDES
  # Exclude
  ${CMAKE_CURRENT_SOURCE_DIR}/PrecompiledHeaders)

target_include_directories(game
  PUBLIC
    ${PUBLIC_INCLUDES}
  PRIVATE
    ${CMAKE_CURRENT_BINARY_DIR})

target_link_libraries(game
  PRIVATE
    trinity-core-interface
    efsw
  PUBLIC
    shared
    Detour)

set_target_properties(game
    PROPERTIES
      DEFINE_SYMBOL TRINITY_API_EXPORT_GAME
      FOLDER "server")

if( BUILD_SHARED_LIBS )
  if( UNIX )
    install(TARGETS game
      LIBRARY
        DESTINATION lib)
  elseif( WIN32 )
    install(TARGETS game
      RUNTIME
        DESTINATION "${CMAKE_INSTALL_PREFIX}")
  endif()
endif()

# Generate precompiled header
if (USE_COREPCH)
  add_cxx_pch(game ${PRIVATE_PCH_HEADER})
endif ()

# ---------------------------------------------------------------------------
# ALE735 —— Eluna Lua 引擎 7.3.5 移植（独立静态库）
#
# 源码放在核心树之外（E:/mod-ale/port-7.3.5/ALE735），这里只负责：
#   1) 把它作为 ale735 静态库加进来；
#   2) 复用 game 的 include 目录，避免在 ALE 侧重复维护；
#   3) 让 game 以 PUBLIC 方式依赖 ale735，最终链接 line 上自然带上它。
#
# 想临时关掉 Lua 引擎：配置时加 -DALE735_DIR=""
# ---------------------------------------------------------------------------
set(ALE735_DIR "E:/mod-ale/port-7.3.5/ALE735" CACHE PATH "ALE735 (Eluna 7.3.5 port) source directory")
if (ALE735_DIR AND EXISTS "${ALE735_DIR}/CMakeLists.txt")
  add_subdirectory("${ALE735_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/ale735")
  target_include_directories(ale735
    PRIVATE
      ${PUBLIC_INCLUDES}
      ${CMAKE_CURRENT_BINARY_DIR})
  target_link_libraries(game PUBLIC ale735)
  message(STATUS "ALE735: enabled from ${ALE735_DIR}")
else ()
  message(STATUS "ALE735: disabled (ALE735_DIR not found)")
endif ()
