cmake_minimum_required(VERSION 3.21)

project(karaoke VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(QT_QML_GENERATE_QMLLS_INI ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS
    Quick
    Qml
    ShaderTools
    Sql
)

find_package(PkgConfig REQUIRED)
pkg_check_modules(GST REQUIRED IMPORTED_TARGET gstreamer-1.0 gstreamer-pbutils-1.0)
pkg_check_modules(TAGLIB REQUIRED IMPORTED_TARGET taglib)
# Optional: publish the player on the session bus for desktop media controls.
pkg_check_modules(MPRIS IMPORTED_TARGET mpris-qt6)

qt_standard_project_setup(REQUIRES 6.8)

qt_add_executable(karaoke
    src/main.cpp
    src/ui/settings.h
    src/ui/settings.cpp
    src/ui/wheelscrollfilter.h
    src/ui/wheelscrollfilter.cpp
)

# KaraokeLine's GPU sweep, compiled to .qsb at build time. The sources live next
# to the component that uses them; PREFIX keeps the qrc paths as :/shaders/...
qt_add_shaders(karaoke "karaoke_shaders"
    PREFIX "/shaders"
    BATCHABLE
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/qml/lyrics/shaders"
    FILES
        qml/lyrics/shaders/karaoke.vert
        qml/lyrics/shaders/karaoke.frag
)

# The now-playing album-art background passes.
qt_add_shaders(karaoke "karaoke_mesh_shaders"
    PREFIX "/shaders"
    BATCHABLE
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/qml/nowplaying/shaders"
    FILES
        qml/nowplaying/shaders/mesh.vert
        qml/nowplaying/shaders/mesh.frag
        qml/nowplaying/shaders/blur.vert
        qml/nowplaying/shaders/blur.frag
        qml/nowplaying/shaders/present.vert
        qml/nowplaying/shaders/present.frag
        qml/nowplaying/shaders/gradientmesh.vert
        qml/nowplaying/shaders/gradientmesh.frag
)

# The QML module: everything under `qml/`, plus the C++ types marked with
# QML_ELEMENT(). QML files are grouped by role so the tree reads as
# views -> feature components -> shared components.
qt_add_qml_module(karaoke
    URI Karaoke
    VERSION 1.0

    QML_FILES
        # application root
        qml/Main.qml

        # screens
        qml/views/SongsPage.qml
        qml/views/NowPlayingPage.qml
        qml/views/SettingsPage.qml

        # shared visual components
        qml/components/Artwork.qml
        qml/components/WordFlow.qml

        # lyrics feature
        qml/lyrics/LyricsView.qml
        qml/lyrics/KaraokeLine.qml

        # now-playing feature
        qml/nowplaying/BlurredArtwork.qml
        qml/nowplaying/GradientMesh.qml
        qml/nowplaying/LyricsBackground.qml
        qml/nowplaying/QueuePanel.qml
        qml/nowplaying/RawLyricsView.qml
        qml/nowplaying/TrackSummary.qml

        # playback feature
        qml/playback/MiniPlayer.qml

    SOURCES
        # lyrics: pure model + parsers, then the QML adapter
        src/lyrics/lyrics.h
        src/lyrics/lyrics.cpp
        src/lyrics/lyricsparser.h
        src/lyrics/lrcparser.h
        src/lyrics/lrcparser.cpp
        src/lyrics/ttmlparser.h
        src/lyrics/ttmlparser.cpp
        src/lyrics/lyricsserializer.h
        src/lyrics/lyricsserializer.cpp
        src/lyrics/lyricsdocument.h
        src/lyrics/lyricsdocument.cpp

        # library: songs, scanning and tag/artwork/lyrics loading
        src/library/song.h
        src/library/song.cpp
        src/library/library.h
        src/library/library.cpp
        src/library/librarycache.h
        src/library/librarycache.cpp
        src/library/trackloader.h
        src/library/trackloader.cpp

        # playback: the GStreamer player and queue
        src/playback/player.h
        src/playback/player.cpp
)

target_include_directories(karaoke
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_SOURCE_DIR}/src/lyrics
        ${CMAKE_CURRENT_SOURCE_DIR}/src/library
        ${CMAKE_CURRENT_SOURCE_DIR}/src/playback
        ${CMAKE_CURRENT_SOURCE_DIR}/src/ui
)

target_link_libraries(karaoke PRIVATE
    Qt6::Quick
    Qt6::Qml
    Qt6::Sql
    PkgConfig::GST
    PkgConfig::TAGLIB
)

# MPRIS support is a bonus, not a build requirement: without the library the
# player simply does not appear in desktop media controls.
if(MPRIS_FOUND)
    find_package(Qt6 REQUIRED COMPONENTS DBus)
    target_sources(karaoke PRIVATE
        src/playback/mprisbridge.h
        src/playback/mprisbridge.cpp
    )
    target_link_libraries(karaoke PRIVATE Qt6::DBus PkgConfig::MPRIS)
    target_compile_definitions(karaoke PRIVATE KARAOKE_HAVE_MPRIS)
endif()
