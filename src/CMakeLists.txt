configure_file(app/appinfo.h.in ${CMAKE_CURRENT_BINARY_DIR}/app/appinfo.h @ONLY)

# Everything except main() lives in a library so the tests can link to it.
# Files are globbed so that adding one needs no edit here.
file(GLOB_RECURSE app_sources CONFIGURE_DEPENDS *.cpp *.h)
list(REMOVE_ITEM app_sources ${CMAKE_CURRENT_SOURCE_DIR}/main.cpp)

add_library(applib STATIC ${app_sources})
target_compile_definitions(applib PUBLIC TRANSLATION_DOMAIN="${APP_NAME}")
target_include_directories(applib PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_BINARY_DIR}
)
target_link_libraries(applib PUBLIC
    Qt6::Core
    Qt6::Gui
    Qt6::Network
    Qt6::Widgets
    KF6::ConfigCore
    KF6::CoreAddons
    KF6::I18n
    KF6::SyntaxHighlighting
    KF6::WidgetsAddons
    KF6::XmlGui
)

add_executable(app main.cpp)
set_target_properties(app PROPERTIES OUTPUT_NAME ${APP_NAME})
target_link_libraries(app PRIVATE applib)
install(TARGETS app ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
