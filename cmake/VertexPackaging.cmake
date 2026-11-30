# ------------------------------------------------------------------
# Instalacao e pacotes (CPack).
#
#   cmake --build build --target package        (ou: cd build && cpack)
#
#   Linux:   .tar.gz (copiar e rodar) e .deb (Ubuntu/Debian)
#   Windows: instalador .exe (NSIS, precisa do NSIS instalado) e .zip
#
# A engine roda sempre "tudo numa pasta" (executaveis, SDL, Shaders/ e
# Assets/ juntos), como na pasta de build. Por isso:
#   Linux:   <prefixo>/lib/vertex-engine/      a pasta da engine
#            <prefixo>/bin/vertex-editor       atalho para o editor
#            <prefixo>/share/applications/     menu de aplicativos
#            <prefixo>/share/icons/hicolor/... icone
#   Windows: tudo na pasta escolhida no instalador (Arquivos de Programas
#            \Vertex Engine), com atalhos no Menu Iniciar e na Area de Trabalho.
#
# O que o usuario grava (preferencias, arranjos, projetos) nunca vai para
# a pasta instalada: fica na pasta de dados do usuario (SDL_GetPrefPath)
# e nos proprios projetos.
# ------------------------------------------------------------------

if(WIN32)
    set(VERTEX_INSTALL_APPDIR ".")
else()
    set(VERTEX_INSTALL_APPDIR "lib/vertex-engine")
endif()

# Linux: os executaveis acham o libSDL3.so na propria pasta.
set_target_properties(Vertex_Editor Vertex_Engine Vertex_Player PROPERTIES INSTALL_RPATH "\$ORIGIN")

install(TARGETS Vertex_Editor Vertex_Engine Vertex_Player
    RUNTIME DESTINATION "${VERTEX_INSTALL_APPDIR}" COMPONENT engine
)

# SDL3 e SDL3_image (compiladas junto, bibliotecas dinamicas).
install(TARGETS SDL3-shared SDL3_image-shared
    RUNTIME DESTINATION "${VERTEX_INSTALL_APPDIR}" COMPONENT engine
    LIBRARY DESTINATION "${VERTEX_INSTALL_APPDIR}" COMPONENT engine NAMELINK_SKIP
)

# Shaders (com o SPIR-V do Vulkan) e Assets, como ficam na pasta de build.
# (Visual Studio: a pasta da configuracao, bin/Release, so e conhecida na instalacao.)
if(VERTEX_MULTI_CONFIG)
    set(VERTEX_INSTALL_FROM "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/\${CMAKE_INSTALL_CONFIG_NAME}")
else()
    set(VERTEX_INSTALL_FROM "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}")
endif()

install(DIRECTORY "${VERTEX_INSTALL_FROM}/Shaders" "${VERTEX_INSTALL_FROM}/Assets"
    DESTINATION "${VERTEX_INSTALL_APPDIR}" COMPONENT engine
)

install(FILES README.md DESTINATION "${VERTEX_INSTALL_APPDIR}" COMPONENT engine)
install(DIRECTORY docs/ DESTINATION "${VERTEX_INSTALL_APPDIR}/docs" COMPONENT engine)   # o editor le os guias daqui

if(NOT WIN32)
    # Atalho relativo: bin/vertex-editor -> ../lib/vertex-engine/Vertex_Editor
    set(VERTEX_LINK "${CMAKE_BINARY_DIR}/packaging/vertex-editor")
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/packaging")
    file(REMOVE "${VERTEX_LINK}")
    file(CREATE_LINK "../${VERTEX_INSTALL_APPDIR}/Vertex_Editor" "${VERTEX_LINK}" SYMBOLIC)
    install(FILES "${VERTEX_LINK}" DESTINATION bin COMPONENT engine)

    install(FILES Resources/linux/vertex-editor.desktop DESTINATION share/applications COMPONENT engine)
    install(FILES Assets/Branding/vertex_icon.png DESTINATION share/icons/hicolor/256x256/apps
        RENAME vertex-editor.png COMPONENT engine)
endif()

# ------------------------------------------------------------------
# CPack
# ------------------------------------------------------------------
set(CPACK_PACKAGE_NAME "VertexEngine")
set(CPACK_PACKAGE_VENDOR "Vertex Engine")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Vertex Engine: editor e engine de jogos 3D")
set(CPACK_PACKAGE_HOMEPAGE_URL "https://github.com/")
set(CPACK_PACKAGE_INSTALL_DIRECTORY "Vertex Engine")
set(CPACK_PACKAGE_EXECUTABLES "Vertex_Editor;Vertex Editor")
set(CPACK_STRIP_FILES ON)
set(CPACK_RESOURCE_FILE_README "${CMAKE_CURRENT_SOURCE_DIR}/README.md")
set(CPACK_PACKAGE_CHECKSUM SHA256)

if(WIN32)
    set(CPACK_GENERATOR "NSIS;ZIP")
    set(CPACK_PACKAGE_FILE_NAME "VertexEngine-${PROJECT_VERSION}-Windows-x64")

    # Instalador NSIS: icone, atalhos no Menu Iniciar e na Area de Trabalho.
    set(CPACK_NSIS_DISPLAY_NAME "Vertex Engine ${PROJECT_VERSION}")
    set(CPACK_NSIS_PACKAGE_NAME "Vertex Engine")
    set(CPACK_NSIS_MUI_ICON "${CMAKE_CURRENT_SOURCE_DIR}/Assets/Branding/vertex.ico")
    set(CPACK_NSIS_MUI_UNIICON "${CMAKE_CURRENT_SOURCE_DIR}/Assets/Branding/vertex.ico")
    set(CPACK_NSIS_INSTALLED_ICON_NAME "Vertex_Editor.exe")
    set(CPACK_NSIS_ENABLE_UNINSTALL_BEFORE_INSTALL ON)
    set(CPACK_NSIS_MODIFY_PATH OFF)
    set(CPACK_NSIS_EXECUTABLES_DIRECTORY ".")
    set(CPACK_NSIS_MUI_FINISHPAGE_RUN "Vertex_Editor.exe")
    set(CPACK_NSIS_CREATE_ICONS_EXTRA
        "CreateShortCut '$DESKTOP\\\\Vertex Editor.lnk' '$INSTDIR\\\\Vertex_Editor.exe'")
    set(CPACK_NSIS_DELETE_ICONS_EXTRA
        "Delete '$DESKTOP\\\\Vertex Editor.lnk'")
    set(CPACK_NSIS_URL_INFO_ABOUT "${CPACK_PACKAGE_HOMEPAGE_URL}")
elseif(APPLE)
    set(CPACK_GENERATOR "TGZ")
else()
    set(CPACK_GENERATOR "TGZ;DEB")
    set(CPACK_PACKAGE_FILE_NAME "VertexEngine-${PROJECT_VERSION}-Linux-x86_64")
    set(CPACK_SET_DESTDIR OFF)
    # /usr so no .deb (cmake/VertexCPackOptions.cmake.in).
    configure_file("${CMAKE_CURRENT_SOURCE_DIR}/cmake/VertexCPackOptions.cmake.in"
                   "${CMAKE_BINARY_DIR}/VertexCPackOptions.cmake" @ONLY)
    set(CPACK_PROJECT_CONFIG_FILE "${CMAKE_BINARY_DIR}/VertexCPackOptions.cmake")

    # .deb: as bibliotecas do sistema que os executaveis usam sao achadas
    # sozinhas (dpkg-shlibdeps). O SDL vai dentro do pacote.
    set(CPACK_DEBIAN_PACKAGE_NAME "vertex-engine")
    set(CPACK_DEBIAN_FILE_NAME "vertex-engine_${PROJECT_VERSION}_amd64.deb")
    set(CPACK_DEBIAN_PACKAGE_MAINTAINER "Vertex Engine <vertex@localhost>")
    set(CPACK_DEBIAN_PACKAGE_SECTION "devel")
    set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
    set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS_PRIVATE_DIRS "./usr/${VERTEX_INSTALL_APPDIR}")   # o SDL que vai junto
    # Carregadas na hora pelo SDL (dlopen): o shlibdeps nao as ve.
    set(CPACK_DEBIAN_PACKAGE_DEPENDS "libgl1, libx11-6")
    set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "libvulkan1, mesa-vulkan-drivers")
    set(CPACK_DEBIAN_PACKAGE_DESCRIPTION "Editor e engine de jogos 3D (OpenGL 3.3 e Vulkan 1.3).\n Cenas, fisica, scripts Lua e visuais, terreno, animacao e exportacao de jogos.")
endif()

# O .tar.gz e "copiar e rodar": extraia e abra bin/vertex-editor
# (ou lib/vertex-engine/Vertex_Editor).
set(CPACK_ARCHIVE_COMPONENT_INSTALL OFF)

include(CPack)
