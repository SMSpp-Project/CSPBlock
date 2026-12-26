##############################################################################
################################ makefile ####################################
##############################################################################
#                                                                            #
#   makefile of CSPBlock                                                     #
#                                                                            #
#   Note that $(SMS++INC) is assumed to include any -I directive             #
#   corresponding to external libraries needed by SMS++, at least to the     #
#   extent in which they are needed by the parts of SMS++ used by            #
#   CSPBlock.                                                                #
#                                                                            #
#   Input:  $(CC)        = compiler command                                  #
#           $(SW)        = compiler options                                  #
#           $(SMS++INC)  = the -I$( core SMS++ directory )                   #
#           $(SMS++OBJ)  = the libSMS++ library itself                       #
#           $(CSPBkSDR)  = the directory where the source is                 #
#                                                                            #
#   Output: $(CSPBkOBJ)  = the final object(s) / library                     #
#           $(CSPBkH)    = the .h files to include                           #
#           $(CSPBkINC)  = the -I$( source directory )                       #
#           $(CSPBkBPLIB) = Boost.Filesystem, for Boost.Process below 1.80   #
#                                                                            #
#                             Antonio Frangioni                              #
#                         Dipartimento di Informatica                        #
#                             Universita' di Pisa                            #
#                                                                            #
##############################################################################

# macros to be exported - - - - - - - - - - - - - - - - - - - - - - - - - - -

CSPBkOBJ = $(CSPBkSDR)/obj/CSPBlock.o \
           $(CSPBkSDR)/obj/FlatZincCSPSolver.o \
           $(CSPBkSDR)/obj/TableCSPSolver.o

CSPBkINC = -I$(CSPBkSDR)/include

# compatibility shim for Boost.Process 1, which the sources include from
# boost/process/v1: a Boost older than 1.86 has it only at the top of
# boost/process, and for each header there one in $(CSPBkSHIM) includes it,
# as in the CMake build [see shim/boost_process_v1.hpp.in]; the headers of
# Boost are looked for in $(BOOST_ROOT), in the usual directories and in
# those that the compiler searches by itself, as on MSYS2 [see
# extlib/makefile-sysinc]
CSPBkBOOST = $(firstword $(foreach d, $(libBOOSTBSCDIR)/include /usr/include \
	/usr/local/include /opt/homebrew/include /opt/local/include \
	$(SMSppSYSDIRS), $(if $(wildcard $(d)/boost/process.hpp),$(d))))
CSPBkSHIM = $(CSPBkSDR)/obj/boost-shim
ifeq ($(wildcard $(CSPBkBOOST)/boost/process/v1/child.hpp),)
CSPBkBPH = $(filter-out %/v2.hpp,$(wildcard $(CSPBkBOOST)/boost/process/*.hpp))
CSPBkSHIMH = $(addprefix $(CSPBkSHIM)/boost/process/v1/,$(notdir $(CSPBkBPH)))
CSPBkINC += -I$(CSPBkSHIM)
endif

# Boost.Process takes its paths from the std::filesystem from Boost 1.80 on,
# where BOOST_PROCESS_USE_STD_FS selects it, and from the compiled
# Boost.Filesystem before, which $(CSPBkBPLIB) links from the lib directory
# beside the headers, as in the CMake build
CSPBkBOOSTV = $(shell sed -n 's/^.define BOOST_VERSION //p' \
	$(CSPBkBOOST)/boost/version.hpp)
ifeq ($(shell test 0$(CSPBkBOOSTV) -ge 108000 && echo y),y)
CSPBkBPDEF = -DBOOST_PROCESS_USE_STD_FS
CSPBkBPLIB =
else
CSPBkBPDEF =
CSPBkBPLIB = -L"$(dir $(CSPBkBOOST))lib" -lboost_filesystem
endif

CSPBkH   = $(CSPBkSDR)/include/CSPBlock.h \
           $(CSPBkSDR)/include/CSPGlobalConstraints.h \
           $(CSPBkSDR)/include/FlatZincCSPSolver.h \
           $(CSPBkSDR)/include/TableCSPSolver.h

# the C++20 module [see makefile-mod of SMS++] - - - - - - - - - - - - - - -
# the prefixes of the modules of the dependencies (e.g., UCBck) go in place
# of SMS++

$(eval $(call SMSppMODrule,CSPBk,$(CSPBkSDR),CSPBlock,\
	smspp.cspblock,SMS++))

# clean - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

clean::
	rm -f $(CSPBkOBJ) $(CSPBkSDR)/*~
	rm -rf $(CSPBkSHIM)

# dependencies: every .o from its .cpp + every recursively included .h- - - -

$(CSPBkSDR)/obj/CSPBlock.o: $(CSPBkSDR)/src/CSPBlock.cpp \
	$(CSPBkSDR)/include/CSPBlock.h \
	$(CSPBkSDR)/include/CSPGlobalConstraints.h $(SMS++H) $(SMS++OBJ)
	$(CC) -c $(CSPBkSDR)/src/CSPBlock.cpp -o $@ \
	$(CSPBkINC) $(SMS++INC) $(SW)

$(CSPBkSDR)/obj/FlatZincCSPSolver.o: \
	$(CSPBkSDR)/src/FlatZincCSPSolver.cpp $(CSPBkH) $(CSPBkSHIMH) $(SMS++OBJ)
	$(CC) -c $(CSPBkSDR)/src/FlatZincCSPSolver.cpp -o $@ \
	$(CSPBkINC) $(SMS++INC) $(CSPBkBPDEF) $(SW)

$(CSPBkSDR)/obj/TableCSPSolver.o: \
	$(CSPBkSDR)/src/TableCSPSolver.cpp $(CSPBkH) $(SMS++OBJ)
	$(CC) -c $(CSPBkSDR)/src/TableCSPSolver.cpp -o $@ \
	$(CSPBkINC) $(SMS++INC) $(SW)

$(CSPBkSHIM)/boost/process/v1/%.hpp: $(CSPBkSDR)/shim/boost_process_v1.hpp.in
	mkdir -p $(@D)
	sed 's|@hdr@|$*.hpp|g' $< > $@

########################## End of makefile ###################################
