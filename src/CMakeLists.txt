# SPDX-License-Identifier: MPL-2.0

qt_add_executable(depot
    main.cpp
)

qt_add_qml_module(depot
    URI io.github.jedace07.depot
    VERSION 1.0
    DEPENDENCIES QtQuick org.kde.kirigami
    SOURCES
        host.h host.cpp
        package.h package.cpp
        packagemodel.h packagemodel.cpp
        packagefiltermodel.h packagefiltermodel.cpp
        remotemodel.h remotemodel.cpp
        userdatamodel.h userdatamodel.cpp
        snapshotmodel.h snapshotmodel.cpp
        searchmodel.h searchmodel.cpp
        taskqueue.h taskqueue.cpp
        promptterminal.h promptterminal.cpp
        snapshots.h snapshots.cpp
        flatpakstate.h flatpakstate.cpp
        flatpakbackend.h flatpakbackend.cpp
    QML_FILES
        qml/Main.qml
        qml/AboutPage.qml
        qml/SelectionPage.qml
        qml/SelectAction.qml
        qml/ClosePageAction.qml
        qml/PackagesPage.qml
        qml/PackageDelegate.qml
        qml/PackageIcon.qml
        qml/PropertiesPage.qml
        qml/UninstallDialog.qml
        qml/ChangeVersionPage.qml
        qml/RemotesPage.qml
        qml/AddRemoteDialog.qml
        qml/UserDataPage.qml
        qml/SnapshotsPage.qml
        qml/SnapshotListPage.qml
        qml/NewSnapshotDialog.qml
        qml/InstallPage.qml
        qml/InstallFileDialog.qml
        qml/InstallationComboBox.qml
        qml/TaskBar.qml
        qml/ErrorDialog.qml
)

# Compile QML to byte code only. The C++ that qmlcachegen would otherwise generate from it calls Qt's
# private API, which may change with every Qt minor version. Byte code from another Qt version is
# ignored instead, and Qt compiles the embedded QML source
set_property(TARGET depot APPEND PROPERTY QT_QMLCACHEGEN_ARGUMENTS "--only-bytecode")

target_include_directories(depot PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_compile_definitions(depot PRIVATE
    DEPOT_APP_ID="${APP_ID}"
    QT_NO_CAST_FROM_ASCII
)

target_link_libraries(depot PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::Widgets
    Qt6::DBus
    Qt6::Concurrent
    KF6::CoreAddons
    KF6::I18n
    KF6::I18nQml
    KF6::IconThemes
)

install(TARGETS depot ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
