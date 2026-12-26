# --------------------------------------------------------------------------- #
#    Main CMake file for SMS++ CSPBlock                                       #
#                                                                             #
#    This file allows one to build the library using CMake.                   #
#    To do so, you can use the following commands:                            #
#                                                                             #
#        $ cmake -S <source-path> -B <build-path>                             #
#        $ cmake --build <build-path>                                         #
#                                                                             #
#    The following command also installs the library in the system:           #
#                                                                             #
#        $ cmake --build <build-path> --target install                        #
#                                                                             #
#                                Donato Meoli                                 #
#                         Dipartimento di Informatica                         #
#                             Universita' di Pisa                             #
# --------------------------------------------------------------------------- #
cmake_minimum_required(VERSION 3.24)
cmake_policy(VERSION 3.15)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/DeriveVersion.cmake)
smspp_derive_version(SMSPP_MODULE_VERSION)

project(CSPBlock
        VERSION ${SMSPP_MODULE_VERSION}
        DESCRIPTION "SMS++ Block for constraint programming (CP) problems"
        HOMEPAGE_URL https://gitlab.com/smspp/cspblock
        LANGUAGES C CXX)

# These variables make the code harder to read but easier to change.
set(modName ${PROJECT_NAME})

# C-safe form of modName for the preprocessor macros in <modName>Config.h
string(MAKE_C_IDENTIFIER "${modName}" modMacro)
set(modNamespace "SMS++")

# Find out if it's being called by the umbrella.
get_directory_property(hasParent PARENT_DIRECTORY)

# This adds the cmake directory to the module search paths,
# allowing us to use our modules.
list(APPEND CMAKE_MODULE_PATH ${CMAKE_CURRENT_SOURCE_DIR}/cmake)

# ----- Settings ------------------------------------------------------------ #
# Sets the default build type (if none was specified).
# See: https://cmake.org/cmake/help/latest/variable/CMAKE_BUILD_TYPE.html
include(BuildType)

# ----- Requirements -------------------------------------------------------- #
# If it's not being called by the umbrella, we need to
# look for the system-installed libraries.
if (NOT hasParent)
    find_package(SMS++ REQUIRED)
endif ()

# FlatZincCSPSolver runs its backend by Boost.Process 1, header-only, which
# takes its paths from the std::filesystem from Boost 1.80 on, where
# BOOST_PROCESS_USE_STD_FS selects it (boost/process/filesystem.hpp is
# there only from 1.80), and from the compiled Boost.Filesystem before: the
# floor of Boost is that of SMS++, and below 1.80 the library links
# Boost::filesystem [see src/FlatZincCSPSolver.cpp]
find_package(Boost 1.72 REQUIRED)
if ("${Boost_VERSION_MAJOR}.${Boost_VERSION_MINOR}" VERSION_LESS 1.80)
    find_package(Boost 1.72 OPTIONAL_COMPONENTS filesystem)
    if (NOT TARGET Boost::filesystem)
        message(FATAL_ERROR "CSPBlock: Boost ${Boost_VERSION} needs its "
                "compiled Filesystem library for Boost.Process (e.g., the "
                "package libboost-filesystem-dev), which Boost 1.80 or later "
                "does not need")
    endif ()
    set(CSPBLOCK_BOOST_FILESYSTEM ON)
    set(CSPBLOCK_BOOST_PROCESS_LIB Boost::filesystem)
    set(CSPBLOCK_BOOST_PROCESS_DEF)
else ()
    set(CSPBLOCK_BOOST_FILESYSTEM OFF)
    set(CSPBLOCK_BOOST_PROCESS_LIB)
    set(CSPBLOCK_BOOST_PROCESS_DEF BOOST_PROCESS_USE_STD_FS)
endif ()

# ----- Compatibility shim for Boost.Process 1 ------------------------------ #
# The sources include Boost.Process 1 from boost/process/v1, where Boost has
# it from 1.86 on, in the namespace boost::process::v1. On an older Boost,
# which has it only at the top of boost/process, the configure step writes
# into the build tree, for each header there, one in boost/process/v1 that
# includes it and makes boost::process::v1 a name of boost::process [see
# shim/boost_process_v1.hpp.in]; the shim is not written, and an old one is
# removed, on a Boost that has boost/process/v1.
set(CSPBLOCK_BOOST_SHIM_DIR ${CMAKE_CURRENT_BINARY_DIR}/boost-shim)
unset(_bp_dir CACHE)
find_path(_bp_dir boost/process.hpp
        PATHS ${Boost_INCLUDE_DIRS} NO_DEFAULT_PATH)
if (NOT _bp_dir)
    message(FATAL_ERROR "CSPBlock: Boost.Process not found in "
            "${Boost_INCLUDE_DIRS}")
endif ()
if (NOT EXISTS ${_bp_dir}/boost/process/v1/child.hpp)
    file(GLOB _bp_hdrs RELATIVE ${_bp_dir}/boost/process
            ${_bp_dir}/boost/process/*.hpp)
    list(REMOVE_ITEM _bp_hdrs v2.hpp)
    foreach (hdr IN LISTS _bp_hdrs)
        configure_file(shim/boost_process_v1.hpp.in
                ${CSPBLOCK_BOOST_SHIM_DIR}/boost/process/v1/${hdr} @ONLY)
    endforeach ()
    message(STATUS "CSPBlock: Boost.Process 1 shimmed in "
            "${CSPBLOCK_BOOST_SHIM_DIR}/boost/process/v1")
else ()
    file(REMOVE_RECURSE ${CSPBLOCK_BOOST_SHIM_DIR})
endif ()
unset(_bp_dir CACHE)

# ----- Configuration header ------------------------------------------------ #
# This will generate a *Config.h header in the build directory.
configure_file(cmake/${modName}Config.h.in ${modName}Config.h)

# ----- RPATH --------------------------------------------------------------- #
# The installed libraries and executables look for the libraries of the same
# installation relative to their own location, so that the installed tree can
# be moved as a whole [see SMSppModule.cmake of SMS++].
include(GNUInstallDirs)
smspp_install_rpath()

# ----- Library ------------------------------------------------------------- #
# With the BUILD_SHARED_LIBS variable we can specify if the library will
# be STATIC or SHARED, so no reason to do it now.
add_library(${modName})
target_compile_features(${modName} PUBLIC cxx_std_20)

# The name of the shared library carries the version of its binary interface,
# which any minor release may change while the major version is 0, and then
# any major release.
if (PROJECT_VERSION_MAJOR EQUAL 0)
    set(soVersion ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR})
else ()
    set(soVersion ${PROJECT_VERSION_MAJOR})
endif ()
set_target_properties(${modName} PROPERTIES
        VERSION ${PROJECT_VERSION}
        SOVERSION ${soVersion})

# The classes of the module register themselves in the factory from a static
# initialiser, and a linker that drops what looks unused takes the
# registration away with it: whoever links the target calls the function
# that forces the module in [see SMSppModule.cmake of SMS++].
smspp_keep_module(${modName})

# When adding source files with target_sources(), PRIVATE means that the files
# should only be added to this library, whereas PUBLIC means they should be
# added to this library and to any target that links to it.
# INTERFACE can be used for sources that should not be added to this library
# but should be added to anything that links to it.
# Note: do not GLOB files here.
target_sources(${modName} PRIVATE
        src/CSPBlock.cpp
        src/FlatZincCSPSolver.cpp
        src/TableCSPSolver.cpp)

# When using target_include_directories(), PUBLIC means that any targets
# that link to this target also need that include directory.
# Other options are PRIVATE (only affect the current target, not dependencies),
# and INTERFACE (only needed for dependencies).

# Different INSTALL_INTERFACE and BUILD_INTERFACE paths are used when
# generating the target import file (***Targets.cmake).
# This means that if a target finds this library in its build directory
# will look into the BUILD_INTERFACE path for its headers, if it finds it
# installed in the system will look into the INSTALL_INTERFACE path.
target_include_directories(
        ${modName} PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}>
        $<INSTALL_INTERFACE:include/${modNamespace}>)

# only the sources include Boost.Process, so the shim is not installed, and
# Boost.Filesystem is found again by the package configuration file
if (EXISTS ${CSPBLOCK_BOOST_SHIM_DIR})
    target_include_directories(${modName} PRIVATE ${CSPBLOCK_BOOST_SHIM_DIR})
endif ()
target_compile_definitions(${modName} PRIVATE ${CSPBLOCK_BOOST_PROCESS_DEF})
target_link_libraries(${modName} PRIVATE ${CSPBLOCK_BOOST_PROCESS_LIB})

# When linking other targets to the library with target_link_libraries(),
# PRIVATE means that the libraries will be linked only to this library,
# PUBLIC means they will be linked also to the targets that depend on this
# library, INTERFACE means they will be linked only to the targets that depend
# on this library.
target_link_libraries(${modName} PUBLIC ${modNamespace}::SMS++)

# This alias is defined so that executables in this same project can use
# the library with this notation.
add_library(${modNamespace}::${modName} ALIAS ${modName})

# ----- C++20 module -------------------------------------------------------- #
# The module smspp.cspblock (src/CSPBlock.cppm) exports the names of
# the headers and re-exports those of the modules it depends on; like the
# module smspp of the core, it is built when SMSpp_BUILD_MODULE is ON, which
# needs CMake 3.28 or later, the Ninja or Visual Studio generator and a
# compiler that scans the dependencies of the modules. The interface is written
# by cmake/smspp_module_exports.py of SMS++, to be run again whenever a header
# gains or loses a name. Where the generator or the compiler cannot build it,
# or a module it imports is not there, the option is turned off with a
# warning [see CheckModule.cmake of SMS++].
smspp_check_module(${modNamespace}::SMS++_module)
if (SMSpp_BUILD_MODULE)
    # the scan of the module dependencies, and $<LINK_ONLY> honoured also for
    # the target itself, which cmake_policy(VERSION 3.15) above leaves off
    cmake_policy(SET CMP0155 NEW)
    cmake_policy(SET CMP0131 NEW)

    add_library(${modName}_module)
    target_sources(${modName}_module PUBLIC
            FILE_SET CXX_MODULES
            BASE_DIRS ${CMAKE_CURRENT_SOURCE_DIR}/src
            FILES src/${modName}.cppm)
    target_compile_features(${modName}_module PUBLIC cxx_std_20)
    # the interface takes the include paths and the definitions of the
    # library, but not its compile options (e.g., the -fopenmp of a source,
    # which no header needs), so that it agrees with the module it imports;
    # the installed package takes them from the installed library, whose
    # target of this name is not there, and gives the include paths as -I
    # options, before which CMake puts no prefix of the package
    set(_inc $<TARGET_PROPERTY:${modName},INTERFACE_INCLUDE_DIRECTORIES>)
    set(_def $<TARGET_PROPERTY:${modName},INTERFACE_COMPILE_DEFINITIONS>)
    target_include_directories(${modName}_module PRIVATE
            $<BUILD_INTERFACE:${_inc}>)
    target_compile_definitions(${modName}_module PRIVATE
            $<BUILD_INTERFACE:${_def}>)
    set(_lib ${modNamespace}::${modName})
    set(_inc $<TARGET_PROPERTY:${_lib},INTERFACE_INCLUDE_DIRECTORIES>)
    set(_def $<TARGET_PROPERTY:${_lib},INTERFACE_COMPILE_DEFINITIONS>)
    target_compile_options(${modName}_module PRIVATE
            $<INSTALL_INTERFACE:$<LIST:TRANSFORM,${_inc},PREPEND,-I>>)
    target_compile_definitions(${modName}_module PRIVATE
            $<INSTALL_INTERFACE:${_def}>)
    unset(_lib)
    unset(_inc)
    unset(_def)
    target_link_libraries(${modName}_module PUBLIC $<LINK_ONLY:${modName}>
            ${modNamespace}::SMS++_module)
    add_library(${modNamespace}::${modName}_module ALIAS ${modName}_module)
endif ()

# ----- Data ---------------------------------------------------------------- #
# The instances are, in FlatZinc, a selection of the RCPSP of PSPLIB, graphs
# of the DIMACS colouring benchmark, Golomb rulers and quasigroup completion
# problems of the MiniZinc benchmarks, written by the gen_*.py scripts in
# data/ [see the README of each family in data/fzn].
#
# The instances the tests read are, for each <fmt> of DATA_FORMATS, the
# archive <fmt>.tgz in the GitLab Package Registry of the project
# DATA_PROJECT, extracted into data/<fmt>. Nothing of this is built with the
# module: extract_<DATA_PREFIX>_<fmt> downloads the archive (by building
# download_<DATA_PREFIX>_<fmt>) and extracts it, and it is built when the
# tests that read the instances are run, by a test that sets up the fixture
# <DATA_PREFIX>_<fmt>_extracted they require.
#
# A published version is never replaced: new data go out under a new
# version, written here first [see the upload scripts in data/], and the
# archive and the marker of its extraction carry it in their name, so that a
# tree holding the data of an older version (a cache of the CI, or a clone
# that has been extracted before) downloads and extracts again instead of
# taking them for the current ones.
set(DATA_VERSION 2026-11-27)
set(DATA_PROJECT 89161198)
set(DATA_PREFIX csp)
set(DATA_FORMATS fzn)

foreach (fmt ${DATA_FORMATS})
    set(url "https://gitlab.com/api/v4/projects/${DATA_PROJECT}/packages/\
generic/${fmt}/${DATA_VERSION}/${fmt}.tgz")
    set(archive ${CMAKE_CURRENT_SOURCE_DIR}/data/${fmt}-${DATA_VERSION}.tgz)
    set(script
        ${CMAKE_CURRENT_BINARY_DIR}/download_${DATA_PREFIX}_${fmt}.cmake)
    # the marker of the extraction, on which what is made from the instances
    # depends too
    set(DATA_MARKER_${fmt}
        ${CMAKE_CURRENT_SOURCE_DIR}/data/.extracted-${fmt}-${DATA_VERSION})

    file(WRITE ${script} "
file(DOWNLOAD \"${url}\" \"${archive}\" SHOW_PROGRESS STATUS _status)
list(GET _status 0 _code)
list(GET _status 1 _message)
if(NOT _code EQUAL 0)
  # what is on disk is whatever the server answered with, and leaving it there
  # would let the build take it for the archive: the next attempt has to
  # download again rather than fail while extracting it
  file(REMOVE \"${archive}\")
  message(FATAL_ERROR \"cannot download ${url}: \${_message}\")
endif()
file(SIZE \"${archive}\" _size)
if(_size LESS 1024)
  file(REMOVE \"${archive}\")
  message(FATAL_ERROR \"${archive} came down with \${_size} bytes, so the \
server answered but not with the archive: try again later\")
endif()
")

    add_custom_command(
            OUTPUT ${archive}
            COMMAND ${CMAKE_COMMAND} -P ${script}
            COMMENT "Downloading ${fmt}.tgz from the GitLab Package Registry"
            VERBATIM)
    add_custom_target(download_${DATA_PREFIX}_${fmt} DEPENDS ${archive})

    add_custom_command(
            OUTPUT ${DATA_MARKER_${fmt}}
            COMMAND ${CMAKE_COMMAND} -E tar xzf ${archive}
            COMMAND ${CMAKE_COMMAND} -E touch ${DATA_MARKER_${fmt}}
            WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/data
            COMMENT "Extracting ${fmt}.tgz"
            VERBATIM
            DEPENDS ${archive})
    add_custom_target(extract_${DATA_PREFIX}_${fmt}
                      DEPENDS ${DATA_MARKER_${fmt}})
    # the archive is the output of a command in both targets: it has to be
    # downloaded once, before it is extracted
    add_dependencies(extract_${DATA_PREFIX}_${fmt}
                     download_${DATA_PREFIX}_${fmt})
endforeach ()

# ----- Tests --------------------------------------------------------------- #
if (BUILD_TESTING)
    # enable testing in this directory's scope: the umbrella calls
    # enable_testing() only after this subdirectory has been processed, so the
    # test would otherwise not be registered with CTest
    enable_testing()
    add_subdirectory(test)
endif ()

# ----- Subdirectories ------------------------------------------------------ #
# after the tests, so that the test of the tools is registered with CTest
add_subdirectory(tools)

# ----- Install instructions ------------------------------------------------ #
# The following commands are used when installing the library
# and its CMake configuration files on the system.
# They are not required for local builds (see below).

include(GNUInstallDirs)

# Install the library
install(TARGETS ${modName}
        EXPORT ${modName}Targets
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} # .dll
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR} # .so .dylib
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}) # .lib

# Install the module, whose interface is compiled again by each importer
if (SMSpp_BUILD_MODULE)
    install(TARGETS ${modName}_module
            EXPORT ${modName}Targets
            RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
            LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
            ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
            FILE_SET CXX_MODULES
            DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/${modNamespace}/modules)
endif ()

# Install the headers
install(DIRECTORY include/
        DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/${modNamespace})

# Install the auto-generated configuration header (see above).
install(FILES ${PROJECT_BINARY_DIR}/${modName}Config.h
        DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/${modNamespace})

# (Generate and) install the target import file, that allows other
# CMake projects to import the target.
install(EXPORT ${modName}Targets
        NAMESPACE ${modNamespace}::
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/${modName})

# Generate the package version file, that allows other
# CMake projects to know the version.
include(CMakePackageConfigHelpers)
write_basic_package_version_file(
        ${CMAKE_CURRENT_BINARY_DIR}/${modName}ConfigVersion.cmake
        VERSION ${PROJECT_VERSION}
        COMPATIBILITY AnyNewerVersion)

# Generate the package configuration file, that allows other
# CMake projects to find the library with find_package().
configure_package_config_file(
        ${CMAKE_CURRENT_LIST_DIR}/cmake/${modName}Config.cmake.in
        ${CMAKE_CURRENT_BINARY_DIR}/${modName}Config.cmake
        INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/${modName})

# Install the package version and configuration files.
install(FILES
        ${CMAKE_CURRENT_BINARY_DIR}/${modName}Config.cmake
        ${CMAKE_CURRENT_BINARY_DIR}/${modName}ConfigVersion.cmake
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/${modName})

# Install the README and LICENSE files.
install(FILES
        ${CMAKE_CURRENT_LIST_DIR}/README.md
        ${CMAKE_CURRENT_LIST_DIR}/LICENSE
        DESTINATION ${CMAKE_INSTALL_DATADIR}/${modName})

# Install the ComputeConfig of the backend of FlatZincCSPSolver, which the
# tool cspblock_solver reads from there.
install(FILES ${CMAKE_CURRENT_LIST_DIR}/config/FlatZincCfg.txt
        DESTINATION ${CMAKE_INSTALL_DATADIR}/${modName}/config)

# ----- Add the build tree to RPATH------------------------------------------ #
# Add the binary directory to RPATH, so executables that use
# dynamic loading will look into it.
if (hasParent)
    set(SMSPP_BUILD_RPATH
            "${SMSPP_BUILD_RPATH};${CMAKE_CURRENT_BINARY_DIR}"
            PARENT_SCOPE)
endif ()

# ----- Packaging support --------------------------------------------------- #
# The following commands allow one to build a proper package using CPack.
# See: https://cmake.org/cmake/help/latest/manual/cpack.1.html

# Using this with the umbrella project is too messy.
if (NOT hasParent)
    set(CPACK_PACKAGE_VENDOR "SMS++ Team")
    set(CPACK_PACKAGE_CONTACT "Donato Meoli")
    set(CPACK_PACKAGE_DESCRIPTION_SUMMARY ${PROJECT_DESCRIPTION})
    set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_CURRENT_LIST_DIR}/LICENSE")
    set(CPACK_RESOURCE_FILE_README "${CMAKE_CURRENT_LIST_DIR}/README.md")
    set(CPACK_SOURCE_IGNORE_FILES
            \\\\.git/
            \\\\.gitignore$
            \\\\.gitattributes$)
    include(CPack)
endif ()

# --------------------------------------------------------------------------- #
# Remove from the search paths the cmake directory we added at the beginning.
list(REMOVE_AT CMAKE_MODULE_PATH -1)

# --------------------------------------------------------------------------- #
