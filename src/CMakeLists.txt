set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# ------------------------------------------------------------ 3rdparty: miniz --
# Modular miniz. miniz.c is the BASE (crc32, adler32, default allocators,
# mz_free); tinfl/tdef/zip are the modules that depend on it. All four are
# required. miniz_tester.cpp is miniz's own example program - excluded.
add_library(miniz STATIC
    ${PROJECT_SOURCE_DIR}/3rdparty/miniz/miniz.c
    ${PROJECT_SOURCE_DIR}/3rdparty/miniz/miniz_tdef.cpp
    ${PROJECT_SOURCE_DIR}/3rdparty/miniz/miniz_tinfl.cpp
    ${PROJECT_SOURCE_DIR}/3rdparty/miniz/miniz_zip.cpp
)
target_include_directories(miniz SYSTEM PUBLIC ${PROJECT_SOURCE_DIR}/3rdparty/miniz)
# UBSan apontava loads/stores desalinhados durante salvar/abrir projetos: os
# macros MZ_READ_LE16/32 faziam cast de ponteiro para word. O upstream já tem
# a alternativa byte-a-byte; forçá-la mantém a saída do ZIP byte-a-byte igual
# (mesmos valores, mesma compressão) e elimina o comportamento indefinido.
# PUBLIC: ProjectFile.cpp também inclui <miniz.h> e usa os mesmos macros.
target_compile_definitions(miniz PUBLIC MINIZ_USE_UNALIGNED_LOADS_AND_STORES=0)

# -------------------------------------------------------- 3rdparty: onnxruntime --
set(ONNX_DIR "${PROJECT_SOURCE_DIR}/3rdparty/onnxruntime")
add_library(onnxruntime SHARED IMPORTED)
if(WIN32)
    set_target_properties(onnxruntime PROPERTIES
        IMPORTED_LOCATION "${ONNX_DIR}/lib/onnxruntime.dll"
        IMPORTED_IMPLIB "${ONNX_DIR}/lib/onnxruntime.lib"
    )
elseif(APPLE)
    set_target_properties(onnxruntime PROPERTIES
        IMPORTED_LOCATION "${ONNX_DIR}/lib/libonnxruntime.dylib"
    )
else()
    set_target_properties(onnxruntime PROPERTIES
        IMPORTED_LOCATION "${ONNX_DIR}/lib/libonnxruntime.so"
    )
endif()

# --------------------------------------------------------------------- core --
add_library(cc_core STATIC
    core/layers/Layer.h
    core/layers/Layer.cpp
    core/Document.h
    core/Document.cpp
    core/DocumentController.h
    core/DocumentController.cpp
    core/document/NewDocumentSpec.h
    core/document/NewDocumentSpec.cpp
    core/document/DocumentVersion.h
    core/document/DocumentVersionStore.h
    core/templates/TemplateFactory.h
    core/templates/TemplateFactory.cpp
    core/history/Command.h
    core/history/Command.cpp
    core/history/CommandStack.h
    core/history/CommandStack.cpp
    core/history/DocumentCommands.h
    core/commands/BaseCommands.h
    core/commands/BaseCommands.cpp
    core/commands/LayerStructureCommands.h
    core/commands/LayerTransformCommands.h
    core/commands/LayerPropertyCommands.h
    core/commands/RasterCommands.h
    core/commands/SelectionCommands.h
    core/selection/SelectionOperations.h
    core/selection/SelectionOperations.cpp
    core/selection/SelectionState.h
    core/selection/SelectionEngine.h
    core/selection/SelectionEngine.cpp
    core/snap/SnapEngine.h
    core/snap/SnapEngine.cpp
    core/serialization/ProjectFile.h
    core/serialization/ProjectFile.cpp
    core/geometry/AffineTransform.h
    core/geometry/LayerAlignment.h
    core/geometry/LayerAlignment.cpp
    core/geometry/PerspectiveTransform.h
    core/assets/AssetStore.h
    core/assets/AssetStore.cpp
    core/image/ImageProcessing.h
    core/image/ImageProcessing.cpp
    core/image/ImagePresets.h
    core/image/ImagePresets.cpp
    core/image/BackgroundRemover.h
    core/image/BackgroundRemover.cpp
    core/image/AdjustmentEngine.h
    core/image/AdjustmentEngine.cpp
    core/image/ImageHistogram.h
    core/image/ImageHistogram.cpp
    core/color/ColorSpace.h
    core/color/ColorSpace.cpp
    core/color/IccProfiles.h
    core/color/IccProfiles.cpp
    imageio/ImageImporter.h
    imageio/ImageImporter.cpp
    imageio/PsdImporter.h
    imageio/PsdImporter.cpp
    imageio/DocumentExporter.h
    imageio/DocumentExporter.cpp
    imageio/SvgExporter.h
    imageio/SvgExporter.cpp
)
target_link_libraries(cc_core PUBLIC Qt6::Core Qt6::Gui miniz onnxruntime)
target_include_directories(cc_core SYSTEM PRIVATE ${ONNX_DIR}/include)
target_compile_definitions(cc_core PRIVATE CC_PROJECT_VERSION="${PROJECT_VERSION}")
target_include_directories(cc_core PUBLIC ${PROJECT_SOURCE_DIR}/src)
cc_enable_warnings(cc_core)

# --------------------------------------------------------------- rendering --
add_library(cc_rendering STATIC
    rendering/CanvasRenderer.h
    rendering/CanvasRenderer.cpp
)
target_link_libraries(cc_rendering PUBLIC Qt6::Gui cc_core)
target_include_directories(cc_rendering PUBLIC ${PROJECT_SOURCE_DIR}/src)
cc_enable_warnings(cc_rendering)

# ---------------------------------------------------------------- services --
add_library(cc_services STATIC
    services/accessibilitychecker.h
    services/accessibilitychecker.cpp
    services/AIEnhance.h
    services/AIEnhance.cpp
    services/TemplateVariables.h
    services/TemplateVariables.cpp
    services/DataMerge.h
    services/DataMerge.cpp
    services/logservice.h
    services/logservice.cpp
    services/settingsservice.h
    services/settingsservice.cpp
    services/LayerOperations.h
    services/LayerOperations.cpp
    services/LayerClipboard.h
    services/LayerClipboard.cpp
    services/SelectionTransform.h
    services/SelectionTransform.cpp
    services/ImageResizer.h
    services/ImageResizer.cpp
    services/MacroRecorder.h
    services/Scripting.h
    services/Scripting.cpp
    services/OCR.h
    services/OCR.cpp
    services/OfflineOcr.h
    services/OfflineOcr.cpp
    services/OcrGlyphGrid.h
    services/BatchProcessor.h
    services/BatchProcessor.cpp
    services/presetstore.h
    services/presetstore.cpp
    services/recentfiles.h
    services/recentfiles.cpp
    services/textstylestore.h
    services/textstylestore.cpp
    services/packstore.h
    services/packstore.cpp
    ${PROJECT_SOURCE_DIR}/resources/presets.qrc
    ${PROJECT_SOURCE_DIR}/resources/packs.qrc
    ${PROJECT_SOURCE_DIR}/resources/ocr.qrc
)
target_link_libraries(cc_services PUBLIC Qt6::Core Qt6::Gui cc_core)
target_include_directories(cc_services PUBLIC ${PROJECT_SOURCE_DIR}/src)
cc_enable_warnings(cc_services)

# Adaptadores que dependem da camada visual do Qt. Eles ficam fora de
# cc_services, que contém apenas serviços de domínio e pode ser reutilizado
# por ferramentas sem QApplication.
add_library(cc_ui_services STATIC
    services/autosaveservice.h
    services/autosaveservice.cpp
    services/minipaintbridge.h
    services/minipaintbridge.cpp
)
target_link_libraries(cc_ui_services PUBLIC Qt6::Core Qt6::Gui Qt6::Widgets cc_core cc_services cc_datamerge_dialog)
target_include_directories(cc_ui_services PUBLIC ${PROJECT_SOURCE_DIR}/src)
cc_enable_warnings(cc_ui_services)

add_library(cc_datamerge_dialog STATIC
    ui/datamergedialog.h
    ui/datamergedialog.cpp)
target_link_libraries(cc_datamerge_dialog PUBLIC Qt6::Core Qt6::Gui Qt6::Widgets cc_services cc_localization)
target_include_directories(cc_datamerge_dialog PUBLIC ${PROJECT_SOURCE_DIR}/src)
cc_enable_warnings(cc_datamerge_dialog)

# Channels panel (Q_OBJECT) isolated in its own static lib to avoid
# duplicate MOC symbols in window tests (same pattern as cc_datamerge_dialog).
add_library(cc_channelspanel STATIC
    ui/channelspanel.h
    ui/channelspanel.cpp)
target_link_libraries(cc_channelspanel PUBLIC Qt6::Core Qt6::Gui Qt6::Widgets cc_core cc_localization)
target_include_directories(cc_channelspanel PUBLIC ${PROJECT_SOURCE_DIR}/src)
cc_enable_warnings(cc_channelspanel)

# Coordinators usados pelo MainWindow e pelos testes de janela: uma única
# compilação em vez de recompilar os mesmos ficheiros em cada executable de teste.
add_library(cc_ui_coordinators STATIC
    ui/exportcoordinator.h
    ui/exportcoordinator.cpp
    ui/batchcoordinator.h
    ui/batchcoordinator.cpp
    ui/mainwindowutil.h
    ui/mainwindowutil.cpp
)
target_link_libraries(cc_ui_coordinators PUBLIC Qt6::Core Qt6::Gui Qt6::Widgets cc_core cc_rendering cc_services cc_localization)
target_include_directories(cc_ui_coordinators PUBLIC ${PROJECT_SOURCE_DIR}/src)
cc_enable_warnings(cc_ui_coordinators)

# ------------------------------------------------------------ localization --
add_library(cc_localization STATIC
    localization/languagepreferences.h
    localization/i18nservice.h
    localization/i18nservice.cpp
    ${PROJECT_SOURCE_DIR}/resources/locales.qrc
)
target_link_libraries(cc_localization PUBLIC Qt6::Core)
target_include_directories(cc_localization PUBLIC ${PROJECT_SOURCE_DIR}/src)
cc_enable_warnings(cc_localization)

# ------------------------------------------------------------------- tools --
add_library(cc_tools STATIC
    tools/CanvasTool.h
    tools/CanvasTool.cpp
    tools/SelectTool.h
    tools/SelectTool.cpp
    tools/LassoTool.h
    tools/LassoTool.cpp
    tools/PaintTool.h
    tools/PaintTool.cpp
    tools/CropTool.h
    tools/CropTool.cpp
    tools/ScissorsTool.h
    tools/ScissorsTool.cpp
    tools/RasterTools.h
    tools/RasterTools.cpp
    tools/ToolCommit.h
    tools/MarqueeTool.h
    tools/MarqueeTool.cpp
    tools/PaintExtras.h
    tools/PaintExtras.cpp
    tools/HealingTool.h
    tools/HealingTool.cpp
    tools/PenTool.h
    tools/PenTool.cpp
    tools/VectorNodeTool.h
    tools/VectorNodeTool.cpp
    tools/QuickSelectTool.h
    tools/QuickSelectTool.cpp
    tools/ViewTools.h
    tools/ViewTools.cpp
    tools/EffectBrushTools.h
    tools/EffectBrushTools.cpp
    tools/FrameTool.h
    tools/FrameTool.cpp
)
target_link_libraries(cc_tools PUBLIC Qt6::Core Qt6::Gui cc_core cc_localization)
target_include_directories(cc_tools PUBLIC ${PROJECT_SOURCE_DIR}/src)
cc_enable_warnings(cc_tools)

# ------------------------------------------------------------- application --
add_executable(creatorcanvas
    main.cpp
    ui/darktheme.h
    ui/darktheme.cpp
    ui/mainwindow.h
    ui/mainwindow.cpp
    ui/dockvisibilitypolicy.h
    ui/dockvisibilitypolicy.cpp
    ui/responsivelayoutmetrics.h
    ui/canvasview.h
    ui/canvasview.cpp
    ui/canvastransform.h
    ui/canvastransform.cpp
    ui/newdocumentdialog.h
    ui/newdocumentdialog.cpp
    ui/textinspector.h
    ui/textinspector.cpp
    ui/exportdialog.h
    ui/exportdialog.cpp
    ui/layerspanel.h
    ui/layerspanel.cpp
    ui/historypanel.h
    ui/historypanel.cpp
    ui/settingsdialog.h
    ui/settingsdialog.cpp
    ui/startscreen.h
    ui/startscreen.cpp
    ui/shapeinspector.h
    ui/shapeinspector.cpp
    ui/imageinspector.h
    ui/imageinspector.cpp
    ui/asynctask.h
    ui/previewstate.h
    ui/puppetwarpdialog.h
    ui/puppetwarpdialog.cpp
    ui/maskeditcanvas.h
    ui/maskeditcanvas.cpp
    ui/aibackgrounddialog.h
    ui/aibackgrounddialog.cpp
    ui/adjustmentsdialog.h
    ui/adjustmentsdialog.cpp

    ui/curveeditor.h
    ui/curveeditor.cpp
    ui/histogramview.h
    ui/histogramview.cpp
    ui/adjustmentsection.h
    ui/adjustmentsection.cpp
    ui/refineedgedialog.h
    ui/refineedgedialog.cpp
    ui/gradientstopeditor.h
    ui/gradientstopeditor.cpp
    ui/themeicons.h
    ui/themeicons.cpp
    ui/collapsiblesection.h
    ui/collapsiblesection.cpp
    ui/commandpalette.h
    ui/commandpalette.cpp
    ui/welcomedialog.h
    ui/welcomedialog.cpp
    ui/onboardingpanel.h
    ui/onboardingpanel.cpp
    ui/onboardingtour.h
    ui/onboardingtour.cpp
    ui/packbrowser.h
    ui/packbrowser.cpp
    ui/quickreferencedialog.h
    ui/quickreferencedialog.cpp
    ui/idlecoach.h
    ui/idlecoach.cpp
    ui/tooloptionsbar.h
    ui/tooloptionsbar.cpp
    ui/canvasoverlayrenderer.h
    ui/canvasoverlayrenderer.cpp
    ui/canvascontextmenu.h
    ui/canvascontextmenu.cpp
    ui/inlinetexteditor.h
    ui/inlinetexteditor.cpp
    ui/canvasgesturehandler.h
    ui/canvasgesturehandler.cpp
    ui/transformselectiondialog.h
    ui/transformselectiondialog.cpp
    ui/imagesizedialog.h
    ui/imagesizedialog.cpp
    ui/smartfilterdialog.h
    ui/smartfilterdialog.cpp
    ui/actionmanager.h
    ui/actionmanager.cpp
    ui/menubuilder.h
    ui/menubuilder.cpp
    ui/recoverydialog.h
    ui/recoverydialog.cpp
    ui/mockupdialog.h
    ui/mockupdialog.cpp
    ui/batchdialog.h
    ui/batchdialog.cpp
    ui/shortcutdialog.h
    ui/shortcutdialog.cpp
    ui/workspacelayout.h
    ui/workspacelayout.cpp
    ui/layercompsdialog.h
    ui/layercompsdialog.cpp
    ui/webslicesdialog.h
    ui/webslicesdialog.cpp
    ui/slicepreviewwidget.h
    ui/slicepreviewwidget.cpp
    ui/transformbar.h
    ui/transformbar.cpp
    ui/toolslotbutton.h
    ui/toolslotbutton.cpp
    ui/navigatorpanel.h
    ui/navigatorpanel.cpp
    ui/swatchpanel.h
    ui/swatchpanel.cpp
    ui/mainwindow_selection.cpp
)
target_link_libraries(creatorcanvas
    PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets
            cc_core cc_tools cc_rendering cc_services cc_ui_services cc_ui_coordinators cc_localization
            cc_datamerge_dialog cc_channelspanel)
target_include_directories(creatorcanvas PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_compile_definitions(creatorcanvas PRIVATE APP_VERSION="${PROJECT_VERSION}")
if(APPLE)
    set(CC_CREATOR_RPATH "@executable_path/../Frameworks")
else()
    set(CC_CREATOR_RPATH "\$ORIGIN/../lib/creatorcanvas")
endif()
if(NOT WIN32)
    set_target_properties(creatorcanvas PROPERTIES
        OUTPUT_NAME "CreatorCanvas"
        WIN32_EXECUTABLE $<BOOL:WIN32>
        MACOSX_BUNDLE TRUE
        BUILD_RPATH "${ONNX_DIR}/lib"
        # $ORIGIN precisa de escape (\$) no CMake: sem escape o CMake trata
        # "$ORIGIN" como VARIÁVEL (indefinida → string vazia) e o RPATH de
        # instalação viraria "/../lib/creatorcanvas" — o binário instalado
        # não encontraria libonnxruntime.so.1 na máquina do usuário (era a
        # falha do smoke test do .deb no Release).
        INSTALL_RPATH "${CC_CREATOR_RPATH}"
    )
else()
    set_target_properties(creatorcanvas PROPERTIES
        OUTPUT_NAME "CreatorCanvas"
        WIN32_EXECUTABLE $<BOOL:WIN32>
        MACOSX_BUNDLE TRUE)
endif()
if(APPLE)
    set_target_properties(creatorcanvas PROPERTIES
        MACOSX_BUNDLE_INFO_PLIST "${PROJECT_SOURCE_DIR}/packaging/macos/Info.plist"
        MACOSX_BUNDLE_BUNDLE_NAME "CreatorCanvas"
        MACOSX_BUNDLE_GUI_IDENTIFIER "com.creatorcanvas.CreatorCanvas")
endif()
cc_enable_warnings(creatorcanvas)

# ===================================================================
# M14 - Distribution: install rules (DEB/AppImage/NSIS-friendly)
# ===================================================================

set(CC_STAGING_DIR ${CMAKE_BINARY_DIR}/staging)

install(TARGETS creatorcanvas
        RUNTIME DESTINATION bin
        BUNDLE DESTINATION .)

install(DIRECTORY ${PROJECT_SOURCE_DIR}/resources/locales
        DESTINATION share/creatorcanvas/locales
        OPTIONAL)

install(FILES ${PROJECT_SOURCE_DIR}/resources/presets/builtin.json
        DESTINATION share/creatorcanvas/presets
        OPTIONAL)

install(FILES ${PROJECT_SOURCE_DIR}/resources/icons/creatorcanvas.svg
        DESTINATION share/icons/hicolor/scalable/apps
        RENAME creatorcanvas.svg
        OPTIONAL)

install(FILES ${PROJECT_SOURCE_DIR}/packaging/linux/creatorcanvas.desktop
        DESTINATION share/applications
        OPTIONAL)

install(FILES ${PROJECT_SOURCE_DIR}/packaging/linux/creatorcanvas.appdata.xml
        DESTINATION share/metainfo
        RENAME com.creatorcanvas.CreatorCanvas.appdata.xml
        OPTIONAL)

install(DIRECTORY ${ONNX_DIR}/lib/
        DESTINATION lib/creatorcanvas
        OPTIONAL
        FILES_MATCHING PATTERN "libonnxruntime*.so*")

# ===================================================================
# Optional external editor: MiniPaint standalone
# ===================================================================
# MiniPaintBridge (services/minipaintbridge.cpp) delegates
# "Image > Edit in MiniPaint" to a separate SFML editor and resolves
# "minipaint-standalone" from the application directory, a sibling
# minipaint/build/ tree, or PATH. The MiniPaint source lives in its own
# repository, so it is not built here: point CC_MINIPAINT_BINARY at a built
# executable and it is staged next to CreatorCanvas (build tree, staging and
# install), which is the lookup the bridge tries first. When no binary is
# configured the menu action ships disabled.
set(CC_MINIPAINT_BINARY "" CACHE FILEPATH
    "Path to the minipaint-standalone executable (Image > Edit in MiniPaint)")
if(NOT CC_MINIPAINT_BINARY)
    find_program(CC_MINIPAINT_BINARY NAMES minipaint-standalone)
endif()
if(CC_MINIPAINT_IN_TREE)
    # Built by the root CMakeLists via CC_MINIPAINT_SOURCE_DIR: install and
    # stage the real target (carries INSTALL_RPATH, no file-path guessing).
    message(STATUS "  MiniPaint standalone:   built in-tree (CC_MINIPAINT_SOURCE_DIR)")

    install(TARGETS minipaint-standalone
            RUNTIME DESTINATION bin
            BUNDLE DESTINATION .)

    # Build tree: drop it beside CreatorCanvas so local runs find it.
    add_custom_command(TARGET creatorcanvas POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    $<TARGET_FILE:minipaint-standalone>
                    ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/minipaint-standalone
            COMMENT "Staging MiniPaint standalone for local runs")
elseif(CC_MINIPAINT_BINARY AND EXISTS ${CC_MINIPAINT_BINARY})
    message(STATUS "  MiniPaint standalone:   ${CC_MINIPAINT_BINARY}")

    install(PROGRAMS ${CC_MINIPAINT_BINARY}
            RUNTIME DESTINATION bin
            OPTIONAL)

    # Build tree: drop it beside CreatorCanvas so local runs find it.
    add_custom_command(TARGET creatorcanvas POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    ${CC_MINIPAINT_BINARY}
                    ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/minipaint-standalone
            COMMENT "Staging MiniPaint standalone for local runs")
else()
    message(STATUS "  MiniPaint standalone:   not found (Image > Edit in MiniPaint disabled; set CC_MINIPAINT_BINARY)")
endif()

add_custom_target(stage ALL
        COMMAND ${CMAKE_COMMAND} -E make_directory
                ${CC_STAGING_DIR}/bin
                ${CC_STAGING_DIR}/lib/creatorcanvas
                ${CC_STAGING_DIR}/share/creatorcanvas
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                $<TARGET_FILE:creatorcanvas>
                ${CC_STAGING_DIR}/bin/creatorcanvas
        COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different
                ${ONNX_DIR}/lib
                ${CC_STAGING_DIR}/lib/creatorcanvas
        COMMENT "Staging CreatorCanvas for packaging")

# Packaging tree: MiniPaint rides along when it is configured, so the
# installed CreatorCanvas finds its editor beside it.
if(CC_MINIPAINT_IN_TREE)
    add_custom_command(TARGET stage POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    $<TARGET_FILE:minipaint-standalone>
                    ${CC_STAGING_DIR}/bin/minipaint-standalone)
elseif(CC_MINIPAINT_BINARY AND EXISTS ${CC_MINIPAINT_BINARY})
    add_custom_command(TARGET stage POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    ${CC_MINIPAINT_BINARY}
                    ${CC_STAGING_DIR}/bin/minipaint-standalone)
endif()
