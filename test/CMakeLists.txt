# --------------------------------------------------------------------------- #
#    CMake file for CSPBlock/test                                             #
#                                                                             #
#    In this file we define the unit tests for this library.                  #
#    Tests that should be supported by ctest executable must be added         #
#    with the add_test() command.                                             #
#                                                                             #
#                                Donato Meoli                                 #
#                         Dipartimento di Informatica                         #
#                             Universita' di Pisa                             #
# --------------------------------------------------------------------------- #

# The classes of the modules register themselves in the factories from
# static objects, which nothing here names: a shared library is kept by
# what its module asks of the linker, while an archive has to be taken
# whole [see SMSppModule.cmake of SMS++].
smspp_keep_modules()

# ----- CSPBlock_unit_test -------------------------------------------------- #

add_executable(${modName}_unit_test test.cpp)
target_link_libraries(${modName}_unit_test PRIVATE ${modNamespace}::${modName})

smspp_copy_runtime(${modName}_unit_test)

add_test(NAME ${modName}_unit_test
         COMMAND ${modName}_unit_test
         WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

# the stand-in for the backend of FlatZincCSPSolver, which the unit test
# finds on the PATH [see fake_backend.cpp and BSPar-process.txt]
add_executable(${modName}_fake_backend fake_backend.cpp)
target_link_libraries(${modName}_fake_backend PRIVATE Boost::boost
        ${CSPBLOCK_BOOST_PROCESS_LIB})
target_compile_definitions(${modName}_fake_backend PRIVATE
        ${CSPBLOCK_BOOST_PROCESS_DEF})
target_compile_features(${modName}_fake_backend PRIVATE cxx_std_20)
if (EXISTS ${CSPBLOCK_BOOST_SHIM_DIR})
    target_include_directories(${modName}_fake_backend PRIVATE
            ${CSPBLOCK_BOOST_SHIM_DIR})
endif ()
add_dependencies(${modName}_unit_test ${modName}_fake_backend)
set_tests_properties(${modName}_unit_test PROPERTIES ENVIRONMENT_MODIFICATION
        "PATH=path_list_prepend:$<TARGET_FILE_DIR:${modName}_fake_backend>")

# The label lets the module CI select exactly the tests exercising this
# module with `ctest -L <module>` (see tests/cmake/TestLabels.cmake in the
# umbrella for the system-tests counterpart).
set_tests_properties(${modName}_unit_test PROPERTIES LABELS "${modName}")

# ----- CSPBlock_battery_test ----------------------------------------------- #

# one test per line of the batch file: the family, the size, the number of
# the solutions of the instance and its BlockSolverConfig [see battery.cpp]
add_executable(${modName}_battery_test battery.cpp)
target_link_libraries(${modName}_battery_test PRIVATE
                      ${modNamespace}::${modName})

smspp_copy_runtime(${modName}_battery_test)

file(STRINGS batch batchLines REGEX "^[^#]")
foreach (line IN LISTS batchLines)
    separate_arguments(args UNIX_COMMAND "${line}")
    list(GET args 0 family)
    list(GET args 1 size)
    add_test(NAME ${modName}_battery_${family}_${size}
             COMMAND ${modName}_battery_test ${args}
             WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
    set_tests_properties(${modName}_battery_${family}_${size} PROPERTIES
                         LABELS "${modName}")
endforeach ()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS batch)

# ----- the configuration files -------------------------------------------- #

# the tests write their netCDF files in the build directory, where the
# BlockSolverConfig and the ComputeConfig they read are copied
foreach (cfg BPar-D.txt BPar-I.txt BPar-U.txt BPar-W.txt BSPar.txt
        BSPar-process.txt BSPar-soft.txt FZCfg.txt FZCfg-chuffed.txt
        FZCfg-gecode.txt)
    configure_file(${cfg} ${CMAKE_CURRENT_BINARY_DIR}/${cfg} COPYONLY)
endforeach ()

# the ComputeConfig of the backend, which they read as ../config/, as in the
# source tree
configure_file(../config/FlatZincCfg.txt
        ${CMAKE_CURRENT_BINARY_DIR}/../config/FlatZincCfg.txt COPYONLY)

# --------------------------------------------------------------------------- #
