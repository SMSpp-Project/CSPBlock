##############################################################################
################################ makefile ####################################
##############################################################################
#                                                                            #
#   makefile of test (for CSPBlock)                                          #
#                                                                            #
#                             Antonio Frangioni                              #
#                         Dipartimento di Informatica                        #
#                             Universita' di Pisa                            #
#                                                                            #
##############################################################################

# module name, the name of the battery, and the stand-in for the backend
NAME = CSPBlock_unit_test
BNAME = CSPBlock_battery_test
FNAME = CSPBlock_fake_backend

# basic directory
DIR = .

# compiler
CC = clang++

# common flags
COMMON_SW = -std=c++20 $(SMSppSWERR) -Wno-enum-compare

# debug switches
SW_DEBUG = -g3 $(SMSppSWDBG) -fno-inline $(COMMON_SW)

# production switches
SW_RELEASE = -O3 $(COMMON_SW) -DNDEBUG

# default target - build in release mode
default: SW = $(SW_RELEASE)
default: $(DIR)/$(NAME) $(DIR)/$(BNAME) $(DIR)/$(FNAME)

# debug target - build in debug mode
debug: SW = $(SW_DEBUG)
debug: $(DIR)/$(NAME) $(DIR)/$(BNAME) $(DIR)/$(FNAME)

# define & include the necessary modules- - - - - - - - - - - - - - - - - - -

# SMS++
SMS++SDR = ../../SMS++
include $(SMS++SDR)/lib/makefile-inc

# CSPBlock
CSPBkSDR = ..
include $(CSPBkSDR)/makefile-s

# main module (linking phase) - - - - - - - - - - - - - - - - - - - - - - - -

# object files
MOBJ =  $(CSPBkOBJ) $(SMS++OBJ)

# libraries
MLIB =  $(CSPBkLIB) $(SMS++LIB)

$(DIR)/$(NAME): $(MOBJ) $(DIR)/test.o
	$(CC) -o $(DIR)/$(NAME) $(DIR)/test.o $(MOBJ) $(MLIB) $(SW)

$(DIR)/$(BNAME): $(MOBJ) $(DIR)/battery.o
	$(CC) -o $(DIR)/$(BNAME) $(DIR)/battery.o $(MOBJ) $(MLIB) $(SW)

# the unit test finds it on the PATH, e.g., PATH=.:$PATH
$(DIR)/$(FNAME): $(DIR)/fake_backend.cpp $(CSPBkSHIMH)
	$(CC) -o $(DIR)/$(FNAME) $(DIR)/fake_backend.cpp $(MINC) $(CSPBkBPDEF) \
	$(CSPBkBPLIB) $(SW)

# dependencies: every .o from its .cpp + every recursively included .h- - - -

# include directives
MINC =  $(SMS++INC) $(CSPBkINC)

# includes
MH =    $(SMS++H) $(CSPBkH)

# compile command
$(DIR)/test.o: $(DIR)/test.cpp $(MH)
	$(CC) -c $(DIR)/test.cpp -o $@ $(MINC) $(SW)

$(DIR)/battery.o: $(DIR)/battery.cpp $(MH)
	$(CC) -c $(DIR)/battery.cpp -o $@ $(MINC) $(SW)

# clean target
clean::
	rm -f $(DIR)/*.o $(DIR)/*~
	rm -f $(DIR)/$(NAME) $(DIR)/$(BNAME) $(DIR)/$(FNAME)

# phony targets
.PHONY: default debug clean

############################ End of makefile #################################
