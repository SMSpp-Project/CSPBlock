# --------------------------------------------------------------------------- #
#    CMake file for CSPBlock/tools                                            #
# --------------------------------------------------------------------------- #

# This is needed for setting the runtime path when installing.
set(CMAKE_INSTALL_RPATH_USE_LINK_PATH TRUE)

# The classes of the modules register themselves in the factories from
# static objects, which nothing here names: a shared library is kept by
# what its module asks of the linker, while an archive has to be taken
# whole [see SMSppModule.cmake of SMS++].
smspp_keep_modules()

# ----- cwgen --------------------------------------------------------------- #
# random crosswords with a planted fill, written as FlatZinc or as a netCDF
# CSPBlock whose groups are the slots
add_executable(cwgen cwgen.cpp)
set_target_properties(cwgen PROPERTIES OUTPUT_NAME smspp_cwgen)
target_link_libraries(cwgen PRIVATE SMS++::CSPBlock)
# the DLLs next to it, so that its test and the batteries of tests/CSPBlock
# that run it from the build tree start it on Windows
smspp_copy_runtime(cwgen)

include(GNUInstallDirs)
install(TARGETS cwgen
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

if (BUILD_TESTING)
    add_test(NAME cwgen_seed
             COMMAND ${CMAKE_COMMAND}
                     -DCWGEN=$<TARGET_FILE:cwgen>
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/cwgen_seed.cmake
             WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
    set_tests_properties(cwgen_seed PROPERTIES LABELS CSPBlock)
endif ()
