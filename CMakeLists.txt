cmake_minimum_required(VERSION 3.16)

# En la Vita hay que cargar la toolchain de VitaSDK antes de project():
#   cmake -S . -B build-vita -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake
project(skald_vita LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# --- Motor y lógica del juego: independientes de la plataforma ---------------
add_library(skald_core STATIC
  src/core/Assets.cpp
  src/core/Files.cpp
  src/core/Image.cpp
  src/core/Log.cpp
  src/core/Profile.cpp
  src/core/Random.cpp
  src/core/Text.cpp
  src/game/AnimationStrip.cpp
  src/game/Audio.cpp
  src/game/Barks.cpp
  src/game/Calendar.cpp
  src/game/Character.cpp
  src/game/CharacterWorld.cpp
  src/game/CharacterCombat.cpp
  src/game/CharacterAbilities.cpp
  src/game/ListScreens.cpp
  src/game/Combat.cpp
  src/game/GameCombat.cpp
  src/game/GuiCombat.cpp
  src/game/MapCombat.cpp
  src/game/VisualEffects.cpp
  src/game/ItemIcons.cpp
  src/game/InventoryScreen.cpp
  src/game/InventoryGrid.cpp
  src/game/Store.cpp
  src/game/GameStores.cpp
  src/game/GameCamp.cpp
  src/game/GameCrafting.cpp
  src/game/GameLocks.cpp
  src/game/GameSpells.cpp
  src/game/SheetScreen.cpp
  src/game/CharacterSheets.cpp
  src/game/FeatsScreen.cpp
  src/game/CreationScreens.cpp
  src/game/CreditsScreen.cpp
  src/game/TextSlider.cpp
  src/game/TextStyle.cpp
  src/game/AbilitySheets.cpp
  src/game/AbilityGrid.cpp
  src/game/Abilities.cpp
  src/game/Tooltip.cpp
  src/game/Items.cpp
  src/game/TextTools.cpp
  src/game/Descriptions.cpp
  src/game/CharacterModel.cpp
  src/game/Game.cpp
  src/game/GameNpcs.cpp
  src/game/GameEncounters.cpp
  src/game/GameEvents.cpp
  src/game/GameData.cpp
  src/game/GameDataStory.cpp
  src/game/Quests.cpp
  src/game/CutScenes.cpp
  src/game/Parallax.cpp
  src/game/Weather.cpp
  src/game/Gui.cpp
  src/game/Map.cpp
  src/game/MapNpcs.cpp
  src/game/MapEffects.cpp
  src/game/MapView.cpp
  src/game/OverlandState.cpp
  src/game/PopUps.cpp
  src/game/Props.cpp
  src/game/Scene.cpp
  src/game/Script.cpp
  src/game/ScriptMethods.cpp
  src/game/ScriptWorld.cpp
  src/game/SaveGame.cpp
  src/game/SaveScreens.cpp
  src/game/Settings.cpp
  src/game/SettingsScreen.cpp
  src/game/GameMenus.cpp
  src/game/MenuBackground.cpp
  src/game/SheetFrame.cpp
  src/game/World.cpp
  src/ui/Controls.cpp
  src/ui/Glyphs.cpp
  src/ui/ListButtons.cpp
  src/ui/UIElement.cpp
  src/ui/Tooltips.cpp
  src/ui/UITextBlock.cpp
)
target_include_directories(skald_core PUBLIC src third_party)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  # -Wall incluye -Wformat: comprueba los formatos de logInfo/logError (atributo format en Log.h).
  set(SKALD_WARNINGS -Wall -Wextra)
  target_compile_options(skald_core PRIVATE ${SKALD_WARNINGS})
endif()
if(VITA)
  # Optimizar para la CPU de la Vita (Cortex-A9 con NEON).
  target_compile_options(skald_core PRIVATE -mcpu=cortex-a9 -mfpu=neon)
endif()

# --- Capa de plataforma (SDL2) -----------------------------------------------
find_package(SDL2 REQUIRED)

if(VITA)
  # ---------------------------- PS Vita (VitaSDK) ----------------------------
  include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)
  # La configuración de SDL2 añade $VITASDK/arm-vita-eabi/include como -isystem, lo que rompe el
  # #include_next <stdlib.h> de libstdc++. Esa carpeta ya es del sistema: basta con la de SDL2.
  foreach(sdl_target SDL2::SDL2-static SDL2::SDL2main)
    set_target_properties(${sdl_target} PROPERTIES
      INTERFACE_INCLUDE_DIRECTORIES "$ENV{VITASDK}/arm-vita-eabi/include/SDL2")
  endforeach()
  set(VITA_APP_NAME "Skald Vita")
  set(VITA_TITLEID  "SKLD00001")
  set(VITA_VERSION  "00.10")

  add_executable(skald
    src/platform/sdl/SdlPlatform.cpp
    src/platform/sdl/MainLoop.cpp
    src/platform/vita/main.cpp
  )
  # Sonido: SDL2_mixer (y sus decodificadores) si están instalados en VitaSDK; si no, el juego va en silencio.
  find_library(SKALD_VITA_MIXER SDL2_mixer)
  if(SKALD_VITA_MIXER)
    target_sources(skald PRIVATE src/platform/sdl/SdlAudio.cpp)
    target_compile_definitions(skald PRIVATE SKALD_HAS_MIXER=1)
    set(SKALD_VITA_AUDIO_LIBS ${SKALD_VITA_MIXER})
    # (en estático el orden importa: cada una antes de aquellas de las que depende; ogg tras vorbis y opusfile)
    foreach(lib opusfile opus vorbisfile vorbis ogg FLAC xmp-lite modplug)
      find_library(SKALD_VITA_LIB_${lib} ${lib})
      if(SKALD_VITA_LIB_${lib})
        list(APPEND SKALD_VITA_AUDIO_LIBS ${SKALD_VITA_LIB_${lib}})
      endif()
    endforeach()
    target_link_libraries(skald PRIVATE ${SKALD_VITA_AUDIO_LIBS})
    message(STATUS "Vita: sonido con SDL2_mixer")
  else()
    message(STATUS "Vita: sin SDL2_mixer, el juego no tendra sonido")
  endif()
  target_link_libraries(skald PRIVATE SDL2::SDL2main skald_core SDL2::SDL2-static)

  vita_create_self(eboot.bin skald)
  # LiveArea: la del arte del juego si se ha generado desde la copia del jugador (tools/generar_livearea.py
  # --del-juego → livearea_juego/, que no va en git); si no, la propia del port. Para un .vpk que se pueda
  # compartir: -DSKALD_LIVEAREA_JUEGO=OFF (tools/compilar_vita.sh --publico).
  option(SKALD_LIVEAREA_JUEGO "Usar la LiveArea con el arte del juego (livearea_juego/) si existe" ON)
  set(LIVEAREA ${CMAKE_SOURCE_DIR}/src/platform/vita/sce_sys)
  if(SKALD_LIVEAREA_JUEGO AND EXISTS ${CMAKE_SOURCE_DIR}/livearea_juego/icon0.png AND EXISTS ${CMAKE_SOURCE_DIR}/livearea_juego/livearea/contents/bg.png)
    set(LIVEAREA ${CMAKE_SOURCE_DIR}/livearea_juego)
    message(STATUS "Vita: LiveArea con el arte del juego (livearea_juego/)")
  endif()
  vita_create_vpk(skald.vpk ${VITA_TITLEID} eboot.bin
    VERSION ${VITA_VERSION}
    NAME ${VITA_APP_NAME}
    FILE ${LIVEAREA}/icon0.png sce_sys/icon0.png
         ${LIVEAREA}/livearea/contents/bg.png sce_sys/livearea/contents/bg.png
         ${LIVEAREA}/livearea/contents/startup.png sce_sys/livearea/contents/startup.png
         ${LIVEAREA}/livearea/contents/template.xml sce_sys/livearea/contents/template.xml
  )
else()
  # ------------------------------------ PC -----------------------------------
  add_executable(skald
    src/platform/sdl/SdlPlatform.cpp
    src/platform/sdl/MainLoop.cpp
    src/platform/pc/Capture.cpp
    src/platform/pc/main.cpp
  )
  if(TARGET SDL2::SDL2main)
    target_link_libraries(skald PRIVATE SDL2::SDL2main)  # debe ir antes que SDL2
  endif()
  # Sonido: SDL2_mixer (pkg-config). Sin él, el juego compila y va en silencio.
  find_package(PkgConfig QUIET)
  if(PKG_CONFIG_FOUND)
    pkg_check_modules(SDL2_MIXER QUIET SDL2_mixer)
  endif()
  if(SDL2_MIXER_FOUND)
    target_sources(skald PRIVATE src/platform/sdl/SdlAudio.cpp)
    target_compile_definitions(skald PRIVATE SKALD_HAS_MIXER=1)
    target_include_directories(skald PRIVATE ${SDL2_MIXER_INCLUDE_DIRS})
    if(MINGW AND TARGET SDL2::SDL2-static)
      # En estático, con sus decodificadores (sin -mwindows: queremos la consola con el registro).
      list(REMOVE_ITEM SDL2_MIXER_STATIC_LDFLAGS "-mwindows")
      target_link_libraries(skald PRIVATE ${SDL2_MIXER_STATIC_LDFLAGS})
    else()
      target_link_libraries(skald PRIVATE ${SDL2_MIXER_LINK_LIBRARIES})
    endif()
    message(STATUS "PC: sonido con SDL2_mixer ${SDL2_MIXER_VERSION}")
  else()
    message(STATUS "PC: sin SDL2_mixer, el juego no tendra sonido")
  endif()
  if(MINGW AND TARGET SDL2::SDL2-static)
    # Windows (MSYS2): ejecutable autónomo, sin DLL de SDL2 ni del runtime de GCC.
    target_link_libraries(skald PRIVATE skald_core SDL2::SDL2-static)
    target_link_options(skald PRIVATE -static)
  else()
    target_link_libraries(skald PRIVATE skald_core SDL2::SDL2)
  endif()
endif()
target_compile_options(skald PRIVATE ${SKALD_WARNINGS})
