# --------------------------------------------------------------------------- #
#    cwgen_seed.cmake: cwgen twice with the same seed, then with another one; #
#    the first two instances must be the same, the third a different one      #
# --------------------------------------------------------------------------- #

foreach (run a b)
    execute_process(COMMAND ${CWGEN} -n 5 -d 0.2 -s 7 cwgen_${run}.fzn
                    RESULT_VARIABLE res)
    if (NOT res EQUAL 0)
        message(FATAL_ERROR "cwgen failed")
    endif ()
endforeach ()
execute_process(COMMAND ${CWGEN} -n 5 -d 0.2 -s 8 cwgen_c.fzn
                RESULT_VARIABLE res)
if (NOT res EQUAL 0)
    message(FATAL_ERROR "cwgen failed")
endif ()

file(READ cwgen_a.fzn a)
file(READ cwgen_b.fzn b)
file(READ cwgen_c.fzn c)
if (NOT a STREQUAL b)
    message(FATAL_ERROR "the same seed gave two different instances")
endif ()
if (a STREQUAL c)
    message(FATAL_ERROR "two seeds gave the same instance")
endif ()
