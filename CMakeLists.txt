cmake_minimum_required(VERSION 3.28)

# The application's name is defined here and nowhere else.
# C++ code reads it from the generated appinfo.h, and packaging/build-rpm.sh from this file.
set(APP_NAME "offshoot")            # executable, config file and translation domain
set(APP_DISPLAY_NAME "Offshoot")    # what the user sees
set(APP_VERSION "0.1.0")
set(APP_ID "org.example.offshoot") # names the launcher entry and icon; a placeholder domain
set(APP_LICENSE "MIT") # an SPDX id; the text is in LICENSE, and src/app/application.cpp names it too
set(APP_REPOSITORY "drittich/offshoot") # on GitHub; its releases are the updates

# The scripts in packaging/ set this to the end of the package's file name, so that the app can find its own kind among a
# release's files. Without it, the app only points at the download page.
set(APP_PACKAGE "" CACHE STRING "End of the package file name, such as fc45.x86_64.rpm")

project(${APP_NAME} VERSION ${APP_VERSION} LANGUAGES CXX)

set(QT_MIN_VERSION "6.8.0")
set(KF_MIN_VERSION "6.12.0")

find_package(ECM ${KF_MIN_VERSION} REQUIRED NO_MODULE)
list(APPEND CMAKE_MODULE_PATH ${ECM_MODULE_PATH})

include(KDEInstallDirs)
include(KDECMakeSettings)
include(KDECompilerSettings NO_POLICY_SCOPE)
include(FeatureSummary)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Core Gui Network Widgets)
find_package(KF6 ${KF_MIN_VERSION} REQUIRED COMPONENTS
    Config
    CoreAddons
    I18n
    SyntaxHighlighting
    WidgetsAddons
    XmlGui
)

add_subdirectory(src)
add_subdirectory(data)
if(BUILD_TESTING)
    find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Test)
    add_subdirectory(tests)
endif()

include(packaging/deb.cmake)

feature_summary(WHAT ALL FATAL_ON_MISSING_REQUIRED_PACKAGES)
