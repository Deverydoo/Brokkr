# The app: the window and its pages (QML), the model catalog and downloads,
# the gallery, and the client that drives BrokkrWorker.

# Everything but main(), as a library the app and the tests share.
qt_add_library(brokkr_ui STATIC
    src/AppSettings.h
    src/AppSettings.cpp
    src/Catalog.h
    src/Catalog.cpp
    src/Downloads.h
    src/Downloads.cpp
    src/Gallery.h
    src/Gallery.cpp
    src/Generator.h
    src/Generator.cpp
    src/Log.h
    src/Log.cpp
    src/Loras.h
    src/Loras.cpp
    src/VideoReader.h
    src/VideoReader.cpp
    src/VideoView.h
    src/VideoView.cpp
)
target_include_directories(brokkr_ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(brokkr_ui PUBLIC Qt6::Quick Qt6::QuickControls2 Qt6::Network crypt32)
target_compile_definitions(brokkr_ui PUBLIC BROKKR_VERSION="${PROJECT_VERSION}")

# The theme: tokens, the theme in use, and the themes themselves. A new theme
# is one more file under qml/theme/themes/, listed here and in Theme.qml.
set(THEME_FILES
    qml/theme/Theme.qml
    qml/theme/ThemeSpec.qml
    qml/theme/ColorTokens.qml
    qml/theme/SizeTokens.qml
    qml/theme/FontTokens.qml
    qml/theme/Icons.qml
    qml/theme/themes/ForgeTheme.qml
    qml/theme/themes/DaylightTheme.qml
)
set_source_files_properties(qml/theme/Theme.qml qml/theme/Icons.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_qml_module(brokkr_ui
    URI Brokkr
    VERSION 1.0
    QML_FILES
        qml/Main.qml
        ${THEME_FILES}
        qml/components/Glyph.qml
        qml/components/AppButton.qml
        qml/components/IconButton.qml
        qml/components/AppTextField.qml
        qml/components/AppTextArea.qml
        qml/components/AppScrollBar.qml
        qml/components/AppMenu.qml
        qml/components/AppMenuItem.qml
        qml/components/AppMenuSeparator.qml
        qml/components/AppDialog.qml
        qml/components/AppToolTip.qml
        qml/components/AppCheckBox.qml
        qml/components/AppComboBox.qml
        qml/components/Badge.qml
        qml/components/Banner.qml
        qml/components/NumberField.qml
        qml/components/ProgressLine.qml
        qml/components/SectionHeading.qml
        qml/components/Toast.qml
        qml/components/UpscaleButton.qml
        qml/views/TopBar.qml
        qml/views/CreateView.qml
        qml/views/GalleryView.qml
        qml/views/ModelsView.qml
        qml/views/SettingsView.qml
)

# The model catalog, built in (":/catalog/models.json").
qt_add_resources(brokkr_ui catalog PREFIX "/catalog" BASE catalog FILES catalog/models.json)

configure_file(resources/Brokkr.rc.in ${CMAKE_CURRENT_BINARY_DIR}/Brokkr.rc @ONLY)
qt_add_executable(Brokkr WIN32 src/main.cpp ${CMAKE_CURRENT_BINARY_DIR}/Brokkr.rc)
target_link_libraries(Brokkr PRIVATE brokkr_ui brokkr_uiplugin)

# Qt's DLLs and QML beside the exe in the build folder (for running and testing there).
set(DEPLOY_FLAGS --no-translations --no-system-d3d-compiler --no-system-dxc-compiler --no-opengl-sw)
add_custom_command(TARGET Brokkr POST_BUILD
    COMMAND "$<TARGET_FILE:Qt6::windeployqt>" ${DEPLOY_FLAGS} --qmldir "${CMAKE_CURRENT_SOURCE_DIR}/qml" "$<TARGET_FILE:Brokkr>"
    COMMENT "Deploying Qt beside Brokkr.exe")
