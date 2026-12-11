function(cc_add_test name)
    add_executable(${name} ${ARGN})
    target_link_libraries(${name} PRIVATE Qt6::Test Qt6::Widgets cc_services cc_localization cc_tools cc_core cc_rendering miniz)
    target_include_directories(${name} PRIVATE ${PROJECT_SOURCE_DIR}/src)
    target_compile_definitions(${name} PRIVATE
        CC_PROJECT_ROOT="${PROJECT_SOURCE_DIR}")
    if(NOT WIN32)
        set_target_properties(${name} PROPERTIES
            BUILD_RPATH "${PROJECT_SOURCE_DIR}/3rdparty/onnxruntime/lib"
        )
    endif()
    cc_enable_warnings(${name})
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;ASAN_OPTIONS=detect_leaks=1;LSAN_OPTIONS=suppressions=${PROJECT_SOURCE_DIR}/tests/asan_suppressions.txt"
    )
endfunction()

cc_add_test(test_textstyles     unit/test_textstyles.cpp)

cc_add_test(test_settings      unit/test_settings.cpp)
cc_add_test(test_accessibility_checker unit/test_accessibility_checker.cpp)
cc_add_test(test_settings_dialog unit/test_settings_dialog.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/settingsdialog.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/darktheme.cpp)
cc_add_test(test_i18n          unit/test_i18n.cpp)
cc_add_test(test_logging       unit/test_logging.cpp)
cc_add_test(test_layers        unit/test_layers.cpp)
cc_add_test(test_document      unit/test_document.cpp)
cc_add_test(test_history       unit/test_history.cpp)
cc_add_test(test_history_budget unit/test_history_budget.cpp)
cc_add_test(test_serialization unit/test_serialization.cpp)
cc_add_test(test_hardening unit/test_hardening.cpp)
cc_add_test(test_renderer      unit/test_renderer.cpp)
cc_add_test(test_newdocument   unit/test_newdocument.cpp)
cc_add_test(test_import unit/test_import.cpp)
cc_add_test(test_transform unit/test_transform.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/transformbar.cpp
)
cc_add_test(test_textbox unit/test_textbox.cpp)
cc_add_test(test_effects unit/test_effects.cpp)
cc_add_test(test_export unit/test_export.cpp)
cc_add_test(test_render_async unit/test_render_async.cpp)
cc_add_test(test_icc unit/test_icc.cpp)
cc_add_test(test_autosave      unit/test_autosave.cpp)
target_link_libraries(test_autosave PRIVATE cc_ui_services)
cc_add_test(test_snap unit/test_snap.cpp)
cc_add_test(test_image_processing unit/test_image_processing.cpp)
cc_add_test(test_tools unit/test_tools.cpp)
cc_add_test(test_tools_extras unit/test_tools_extras.cpp)
cc_add_test(test_overlays       unit/test_overlays.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/canvasoverlayrenderer.cpp
)

cc_add_test(test_adjustments    unit/test_adjustments.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/adjustmentsection.cpp
)

cc_add_test(test_ai_quick unit/test_ai_quick.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/themeicons.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/inlinetexteditor.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/canvasgesturehandler.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/canvascontextmenu.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/canvasview.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/canvastransform.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/canvasoverlayrenderer.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/aibackgrounddialog.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/maskeditcanvas.cpp
)
cc_add_test(test_ui_phase1 unit/test_ui_phase1.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/themeicons.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/collapsiblesection.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/startscreen.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/layerspanel.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/historypanel.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/textinspector.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/darktheme.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/toolslotbutton.cpp
)
cc_add_test(test_photocraft unit/test_photocraft.cpp)
cc_add_test(test_selection_engine unit/test_selection_engine.cpp)
cc_add_test(test_saved_selections unit/test_saved_selections.cpp)
cc_add_test(test_layer_clipboard unit/test_layer_clipboard.cpp)
cc_add_test(test_selection_transform unit/test_selection_transform.cpp
            ../src/ui/transformselectiondialog.cpp)
cc_add_test(test_image_size unit/test_image_size.cpp
            ../src/ui/imagesizedialog.cpp)
cc_add_test(test_smart_filters unit/test_smart_filters.cpp
            ../src/ui/smartfilterdialog.cpp)
cc_add_test(test_dialog_labels unit/test_dialog_labels.cpp
            ../src/ui/imagesizedialog.cpp
            ../src/ui/refineedgedialog.cpp)

cc_add_test(test_shortcuts unit/test_shortcuts.cpp
            ../src/ui/actionmanager.cpp
            ../src/ui/themeicons.cpp)

cc_add_test(test_command_palette unit/test_command_palette.cpp
            ../src/ui/commandpalette.cpp
            ../src/ui/actionmanager.cpp
            ../src/ui/themeicons.cpp)

cc_add_test(test_pack_blend unit/test_pack_blend.cpp)

cc_add_test(test_pack_store unit/test_pack_store.cpp
            ../src/ui/packbrowser.cpp)

cc_add_test(test_pack_browser_search unit/test_pack_browser_search.cpp
            ../src/ui/packbrowser.cpp)

cc_add_test(test_pack_browser_activation unit/test_pack_browser_activation.cpp
            ../src/ui/packbrowser.cpp)

cc_add_test(test_shortcuts_window unit/test_shortcuts_window.cpp
            ../src/ui/mainwindow.cpp
            ../src/ui/actionmanager.cpp
            ../src/ui/commandpalette.cpp
            ../src/ui/onboardingpanel.cpp
            ../src/ui/onboardingtour.cpp
            ../src/ui/welcomedialog.cpp
            ../src/ui/quickreferencedialog.cpp
            ../src/ui/idlecoach.cpp
            ../src/ui/packbrowser.cpp
            ../src/ui/themeicons.cpp
            ../src/ui/dockvisibilitypolicy.cpp
            ../src/ui/transformselectiondialog.cpp
            ../src/ui/imagesizedialog.cpp
            ../src/ui/smartfilterdialog.cpp
            ../src/ui/newdocumentdialog.cpp
            ../src/ui/exportdialog.cpp
            ../src/ui/settingsdialog.cpp
            ../src/ui/collapsiblesection.cpp
            ../src/ui/startscreen.cpp
            ../src/ui/layerspanel.cpp
            ../src/ui/historypanel.cpp
            ../src/ui/textinspector.cpp
            ../src/ui/shapeinspector.cpp
            ../src/ui/imageinspector.cpp
            ../src/ui/puppetwarpdialog.cpp
            ../src/ui/darktheme.cpp
            ../src/ui/canvasview.cpp
            ../src/ui/canvastransform.cpp
            ../src/ui/canvasoverlayrenderer.cpp
            ../src/ui/canvasgesturehandler.cpp
            ../src/ui/canvascontextmenu.cpp
            ../src/ui/inlinetexteditor.cpp
            ../src/ui/maskeditcanvas.cpp
            ../src/ui/menubuilder.cpp
            ../src/ui/mainwindow_selection.cpp
            ../src/ui/slicepreviewwidget.cpp
            ../src/ui/recoverydialog.cpp
            ../src/ui/transformbar.cpp
            ../src/ui/tooloptionsbar.cpp
            ../src/ui/navigatorpanel.cpp
            ../src/ui/shortcutdialog.cpp
            ../src/ui/swatchpanel.cpp
            ../src/ui/toolslotbutton.cpp
            ../src/ui/refineedgedialog.cpp
            ../src/ui/adjustmentsdialog.cpp
            ../src/ui/adjustmentsection.cpp
            ../src/ui/webslicesdialog.cpp
            ../src/ui/layercompsdialog.cpp
            ../src/ui/curveeditor.cpp
            ../src/ui/gradientstopeditor.cpp
            ../src/ui/histogramview.cpp
            ../src/ui/batchdialog.cpp
            ../src/ui/workspacelayout.cpp
            ../src/services/minipaintbridge.cpp
            ../src/services/autosaveservice.cpp
            ../src/services/recentfiles.cpp
            ../src/services/presetstore.cpp
            ../src/services/textstylestore.cpp
            ../src/services/BatchProcessor.cpp            ${PROJECT_SOURCE_DIR}/src/ui/aibackgrounddialog.cpp
            ${PROJECT_SOURCE_DIR}/src/ui/mockupdialog.cpp
            ${PROJECT_SOURCE_DIR}/src/ui/puppetwarpdialog.cpp
            ${PROJECT_SOURCE_DIR}/src/ui/transformselectiondialog.cpp
            ${PROJECT_SOURCE_DIR}/src/ui/maskeditcanvas.cpp
            ${PROJECT_SOURCE_DIR}/src/services/autosaveservice.cpp
            ${PROJECT_SOURCE_DIR}/src/services/recentfiles.cpp
            ${PROJECT_SOURCE_DIR}/src/services/presetstore.cpp
            ${PROJECT_SOURCE_DIR}/src/services/textstylestore.cpp
            ${PROJECT_SOURCE_DIR}/src/services/BatchProcessor.cpp)

cc_add_test(test_undo_toast unit/test_undo_toast.cpp
            ../src/ui/mainwindow.cpp
            ../src/ui/actionmanager.cpp
            ../src/ui/commandpalette.cpp
            ../src/ui/onboardingpanel.cpp
            ../src/ui/onboardingtour.cpp
            ../src/ui/welcomedialog.cpp
            ../src/ui/quickreferencedialog.cpp
            ../src/ui/idlecoach.cpp
            ../src/ui/packbrowser.cpp
            ../src/ui/themeicons.cpp
            ../src/ui/dockvisibilitypolicy.cpp
            ../src/ui/transformselectiondialog.cpp
            ../src/ui/imagesizedialog.cpp
            ../src/ui/smartfilterdialog.cpp
            ../src/ui/newdocumentdialog.cpp
            ../src/ui/exportdialog.cpp
            ../src/ui/settingsdialog.cpp
            ../src/ui/collapsiblesection.cpp
            ../src/ui/startscreen.cpp
            ../src/ui/layerspanel.cpp
            ../src/ui/historypanel.cpp
            ../src/ui/textinspector.cpp
            ../src/ui/shapeinspector.cpp
            ../src/ui/imageinspector.cpp
            ../src/ui/puppetwarpdialog.cpp
            ../src/ui/darktheme.cpp
            ../src/ui/canvasview.cpp
            ../src/ui/canvastransform.cpp
            ../src/ui/canvasoverlayrenderer.cpp
            ../src/ui/canvasgesturehandler.cpp
            ../src/ui/canvascontextmenu.cpp
            ../src/ui/inlinetexteditor.cpp
            ../src/ui/maskeditcanvas.cpp
            ../src/ui/menubuilder.cpp
            ../src/ui/mainwindow_selection.cpp
            ../src/ui/slicepreviewwidget.cpp
            ../src/ui/recoverydialog.cpp
            ../src/ui/transformbar.cpp
            ../src/ui/tooloptionsbar.cpp
            ../src/ui/navigatorpanel.cpp
            ../src/ui/shortcutdialog.cpp
            ../src/ui/swatchpanel.cpp
            ../src/ui/toolslotbutton.cpp
            ../src/ui/refineedgedialog.cpp
            ../src/ui/adjustmentsdialog.cpp
            ../src/ui/adjustmentsection.cpp
            ../src/ui/webslicesdialog.cpp
            ../src/ui/layercompsdialog.cpp
            ../src/ui/curveeditor.cpp
            ../src/ui/gradientstopeditor.cpp
            ../src/ui/histogramview.cpp
            ../src/ui/batchdialog.cpp
            ../src/ui/workspacelayout.cpp
            ../src/services/minipaintbridge.cpp
            ../src/services/autosaveservice.cpp
            ../src/services/recentfiles.cpp
            ../src/services/presetstore.cpp
            ../src/services/textstylestore.cpp
            ../src/services/BatchProcessor.cpp            ${PROJECT_SOURCE_DIR}/src/ui/aibackgrounddialog.cpp
            ${PROJECT_SOURCE_DIR}/src/ui/mockupdialog.cpp
            ${PROJECT_SOURCE_DIR}/src/ui/puppetwarpdialog.cpp
            ${PROJECT_SOURCE_DIR}/src/ui/transformselectiondialog.cpp
            ${PROJECT_SOURCE_DIR}/src/ui/maskeditcanvas.cpp
            ${PROJECT_SOURCE_DIR}/src/services/autosaveservice.cpp
            ${PROJECT_SOURCE_DIR}/src/services/recentfiles.cpp
            ${PROJECT_SOURCE_DIR}/src/services/presetstore.cpp
            ${PROJECT_SOURCE_DIR}/src/services/textstylestore.cpp
            ${PROJECT_SOURCE_DIR}/src/services/BatchProcessor.cpp
)

cc_add_test(test_palette_detail unit/test_palette_detail.cpp
            ../src/ui/commandpalette.cpp
            ../src/ui/actionmanager.cpp
            ../src/ui/themeicons.cpp)

cc_add_test(test_idle_coach unit/test_idle_coach.cpp
            ../src/ui/idlecoach.cpp)

cc_add_test(test_quick_reference unit/test_quick_reference.cpp
            ../src/ui/quickreferencedialog.cpp)

cc_add_test(test_batch_dialog unit/test_batch_dialog.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/batchdialog.cpp)
cc_add_test(test_stress unit/test_stress.cpp
            ../src/ui/mainwindow.cpp
            ${PROJECT_SOURCE_DIR}/src/ui/packbrowser.cpp
            ${PROJECT_SOURCE_DIR}/src/ui/onboardingpanel.cpp
            ${PROJECT_SOURCE_DIR}/src/ui/onboardingtour.cpp
            ${PROJECT_SOURCE_DIR}/src/ui/commandpalette.cpp
            ${PROJECT_SOURCE_DIR}/src/ui/actionmanager.cpp
            ${PROJECT_SOURCE_DIR}/src/ui/welcomedialog.cpp
            ../src/ui/themeicons.cpp
            ../src/ui/dockvisibilitypolicy.cpp
            ../src/ui/transformselectiondialog.cpp
            ../src/ui/imagesizedialog.cpp
            ../src/ui/smartfilterdialog.cpp
            ../src/ui/newdocumentdialog.cpp
            ../src/ui/exportdialog.cpp
            ../src/ui/settingsdialog.cpp
            ../src/ui/collapsiblesection.cpp
            ../src/ui/startscreen.cpp
            ../src/ui/layerspanel.cpp
            ../src/ui/historypanel.cpp
            ../src/ui/textinspector.cpp
            ../src/ui/shapeinspector.cpp
            ../src/ui/imageinspector.cpp
            ../src/ui/puppetwarpdialog.cpp
            ../src/ui/darktheme.cpp
            ../src/ui/canvasview.cpp
            ../src/ui/canvastransform.cpp
            ../src/ui/canvasoverlayrenderer.cpp
            ../src/ui/canvasgesturehandler.cpp
            ../src/ui/canvascontextmenu.cpp
            ../src/ui/inlinetexteditor.cpp
            ../src/ui/maskeditcanvas.cpp
            ../src/ui/menubuilder.cpp
            ../src/ui/mainwindow_selection.cpp            ${PROJECT_SOURCE_DIR}/src/ui/transformbar.cpp
            ${PROJECT_SOURCE_DIR}/src/ui/tooloptionsbar.cpp
            ${PROJECT_SOURCE_DIR}/src/ui/navigatorpanel.cpp
            ${PROJECT_SOURCE_DIR}/src/ui/shortcutdialog.cpp
            ${PROJECT_SOURCE_DIR}/src/ui/swatchpanel.cpp
            ${PROJECT_SOURCE_DIR}/src/ui/toolslotbutton.cpp
            ${PROJECT_SOURCE_DIR}/src/ui/refineedgedialog.cpp
            ${PROJECT_SOURCE_DIR}/src/ui/adjustmentsdialog.cpp
            ${PROJECT_SOURCE_DIR}/src/ui/adjustmentsection.cpp
            ${PROJECT_SOURCE_DIR}/src/ui/smartfilterdialog.cpp
            ${PROJECT_SOURCE_DIR}/src/ui/webslicesdialog.cpp
            ${PROJECT_SOURCE_DIR}/src/ui/layercompsdialog.cpp
            ${PROJECT_SOURCE_DIR}/src/ui/curveeditor.cpp
            ${PROJECT_SOURCE_DIR}/src/ui/gradientstopeditor.cpp
            ${PROJECT_SOURCE_DIR}/src/ui/histogramview.cpp
            ${PROJECT_SOURCE_DIR}/src/ui/batchdialog.cpp
            ${PROJECT_SOURCE_DIR}/src/ui/workspacelayout.cpp
            ${PROJECT_SOURCE_DIR}/src/services/minipaintbridge.cpp
            ${PROJECT_SOURCE_DIR}/src/ui/aibackgrounddialog.cpp
            ${PROJECT_SOURCE_DIR}/src/ui/mockupdialog.cpp
            ${PROJECT_SOURCE_DIR}/src/ui/puppetwarpdialog.cpp
            ${PROJECT_SOURCE_DIR}/src/ui/transformselectiondialog.cpp
            ${PROJECT_SOURCE_DIR}/src/ui/maskeditcanvas.cpp
            ${PROJECT_SOURCE_DIR}/src/services/autosaveservice.cpp
            ${PROJECT_SOURCE_DIR}/src/services/recentfiles.cpp
            ${PROJECT_SOURCE_DIR}/src/services/presetstore.cpp
            ${PROJECT_SOURCE_DIR}/src/services/textstylestore.cpp
            ${PROJECT_SOURCE_DIR}/src/services/BatchProcessor.cpp
            ${PROJECT_SOURCE_DIR}/src/ui/slicepreviewwidget.cpp
            ${PROJECT_SOURCE_DIR}/src/ui/recoverydialog.cpp
            ${PROJECT_SOURCE_DIR}/src/ui/inlinetexteditor.cpp
            ${PROJECT_SOURCE_DIR}/src/ui/quickreferencedialog.cpp
            ${PROJECT_SOURCE_DIR}/src/ui/idlecoach.cpp
)

cc_add_test(test_sample_projects unit/test_sample_projects.cpp)

cc_add_test(test_onboarding_dismiss unit/test_onboarding_dismiss.cpp
            ../src/ui/onboardingpanel.cpp)

cc_add_test(test_onboarding unit/test_onboarding.cpp
            ../src/ui/onboardingpanel.cpp
            ../src/ui/onboardingtour.cpp
            ../src/ui/welcomedialog.cpp
            ../src/ui/themeicons.cpp)
cc_add_test(test_batch unit/test_batch.cpp)
cc_add_test(test_panels unit/test_panels.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/navigatorpanel.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/swatchpanel.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/tooloptionsbar.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/themeicons.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/canvasview.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/canvastransform.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/canvasoverlayrenderer.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/canvasgesturehandler.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/canvascontextmenu.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/inlinetexteditor.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/aibackgrounddialog.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/maskeditcanvas.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/actionmanager.cpp
)
cc_add_test(test_canvas_ops unit/test_canvas_ops.cpp)
cc_add_test(test_layer_render unit/test_layer_render.cpp)
cc_add_test(test_hit_alpha unit/test_hit_alpha.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/themeicons.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/inlinetexteditor.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/canvasgesturehandler.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/canvascontextmenu.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/canvasview.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/canvastransform.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/canvasoverlayrenderer.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/aibackgrounddialog.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/maskeditcanvas.cpp
)
cc_add_test(test_canvas_zoom unit/test_canvas_zoom.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/themeicons.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/inlinetexteditor.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/canvasgesturehandler.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/canvascontextmenu.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/canvasview.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/canvastransform.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/canvasoverlayrenderer.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/aibackgrounddialog.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/maskeditcanvas.cpp
)
cc_add_test(test_undo_render unit/test_undo_render.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/themeicons.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/inlinetexteditor.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/canvasgesturehandler.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/canvascontextmenu.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/canvasview.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/canvastransform.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/canvasoverlayrenderer.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/aibackgrounddialog.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/maskeditcanvas.cpp
)
cc_add_test(test_template_textfit unit/test_template_textfit.cpp)
cc_add_test(test_template_data_merge unit/test_template_data_merge.cpp)
cc_add_test(test_data_merge_dialog unit/test_data_merge_dialog.cpp)
target_link_libraries(test_data_merge_dialog PRIVATE cc_datamerge_dialog)
cc_add_test(test_macro_recorder unit/test_macro_recorder.cpp)
cc_add_test(test_scripting unit/test_scripting.cpp)
cc_add_test(test_ocr unit/test_ocr.cpp)
cc_add_test(test_ai_enhance unit/test_ai_enhance.cpp)
cc_add_test(test_perspective_transform unit/test_perspective_transform.cpp)
cc_add_test(test_command_locks    unit/test_command_locks.cpp)
cc_add_test(test_alignment        unit/test_alignment.cpp)
cc_add_test(test_layer_operations unit/test_layer_operations.cpp)
cc_add_test(test_canvas_context_menu unit/test_canvas_context_menu.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/themeicons.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/inlinetexteditor.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/canvasgesturehandler.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/canvascontextmenu.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/canvasview.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/canvastransform.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/canvasoverlayrenderer.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/aibackgrounddialog.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/maskeditcanvas.cpp
)
cc_add_test(test_inline_text_editor unit/test_inline_text_editor.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/inlinetexteditor.cpp
)
cc_add_test(test_export_dialog unit/test_export_dialog.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/exportdialog.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/themeicons.cpp
)
cc_add_test(test_canvas_transform unit/test_canvas_transform.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/canvastransform.cpp
)
cc_add_test(test_minipaint_bridge unit/test_minipaint_bridge.cpp
)
target_link_libraries(test_minipaint_bridge PRIVATE cc_ui_services)

# The vendored MiniPaint module's own smoke/regression tests (built only when
# CC_MINIPAINT_SOURCE_DIR resolved and SFML 3 is present). They need an OpenGL
# context; without one they exit 125, which CTest reports as skipped.
if(TARGET minipaint-tests)
    add_test(NAME minipaint_smoke COMMAND minipaint-tests)
    set_tests_properties(minipaint_smoke PROPERTIES SKIP_RETURN_CODE 125)
    # SFML aborta antes de retornar um código tratável quando não existe
    # servidor X11. Em CI/headless o teste fica explicitamente desabilitado;
    # em uma sessão gráfica ele continua sendo executado normalmente.
    set(_minipaint_display_available FALSE)
    if(DEFINED ENV{DISPLAY} AND NOT "$ENV{DISPLAY}" STREQUAL "")
        find_program(XDPYINFO_EXECUTABLE xdpyinfo)
        if(XDPYINFO_EXECUTABLE)
            execute_process(
                COMMAND ${XDPYINFO_EXECUTABLE} -display "$ENV{DISPLAY}"
                RESULT_VARIABLE _xdpyinfo_result
                OUTPUT_QUIET ERROR_QUIET)
            if(_xdpyinfo_result EQUAL 0)
                set(_minipaint_display_available TRUE)
            endif()
        endif()
    endif()
    if(NOT _minipaint_display_available)
        set_tests_properties(minipaint_smoke PROPERTIES DISABLED TRUE)
    endif()
endif()
cc_add_test(test_canvas_gesture_handler unit/test_canvas_gesture_handler.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/canvasgesturehandler.cpp
)
cc_add_test(test_image_presets unit/test_image_presets.cpp)
cc_add_test(test_mockup_dialog unit/test_mockup_dialog.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/mockupdialog.cpp
)
cc_add_test(test_coordinators unit/test_coordinators.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/exportcoordinator.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/batchcoordinator.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/mainwindowutil.cpp)
cc_add_test(test_performance_smoke unit/test_performance_smoke.cpp)
cc_add_test(test_mainwindow_tabs unit/test_mainwindow_tabs.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/dockvisibilitypolicy.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/commandpalette.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/actionmanager.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/onboardingpanel.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/onboardingtour.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/welcomedialog.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/packbrowser.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/transformselectiondialog.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/imagesizedialog.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/smartfilterdialog.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/mainwindow.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/newdocumentdialog.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/exportdialog.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/settingsdialog.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/themeicons.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/collapsiblesection.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/startscreen.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/layerspanel.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/historypanel.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/textinspector.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/shapeinspector.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/imageinspector.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/puppetwarpdialog.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/darktheme.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/canvasview.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/canvastransform.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/canvasoverlayrenderer.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/canvasgesturehandler.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/canvascontextmenu.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/inlinetexteditor.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/maskeditcanvas.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/aibackgrounddialog.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/adjustmentsdialog.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/layercompsdialog.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/webslicesdialog.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/slicepreviewwidget.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/transformbar.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/curveeditor.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/histogramview.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/adjustmentsection.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/refineedgedialog.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/gradientstopeditor.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/recoverydialog.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/mockupdialog.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/batchdialog.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/workspacelayout.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/tooloptionsbar.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/actionmanager.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/menubuilder.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/shortcutdialog.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/toolslotbutton.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/navigatorpanel.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/swatchpanel.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/mainwindow_selection.cpp
            ${PROJECT_SOURCE_DIR}/src/ui/quickreferencedialog.cpp
            ${PROJECT_SOURCE_DIR}/src/ui/idlecoach.cpp
)

add_executable(generate_sample_projects ${PROJECT_SOURCE_DIR}/tools/generate_sample_projects.cpp)
target_link_libraries(generate_sample_projects PRIVATE Qt6::Widgets cc_core cc_rendering miniz)
target_include_directories(generate_sample_projects PRIVATE ${PROJECT_SOURCE_DIR}/src)

# Projectos de exemplo construídos sobre o Pacote Inicial (resources/packs).
add_executable(generate_pack_samples ${PROJECT_SOURCE_DIR}/tools/generate_pack_samples.cpp)
target_link_libraries(generate_pack_samples PRIVATE Qt6::Widgets cc_core cc_rendering miniz)
target_include_directories(generate_pack_samples PRIVATE ${PROJECT_SOURCE_DIR}/src)

target_link_libraries(test_mainwindow_tabs PRIVATE cc_ui_services cc_channelspanel cc_ui_coordinators)
target_link_libraries(test_shortcuts_window PRIVATE cc_ui_services cc_channelspanel cc_ui_coordinators)
target_link_libraries(test_undo_toast PRIVATE cc_ui_services cc_channelspanel cc_ui_coordinators)
target_link_libraries(test_stress PRIVATE cc_ui_services cc_channelspanel cc_ui_coordinators)
