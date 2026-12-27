# The program with test-front/front.c in place of src/main.c. Run it from the
# project's folder: make -f test-front/Makefile. It goes to CHQ_RUNS, outside the
# project, so z88dk's Docker image needs that folder too.
ifndef CHQ_RUNS
$(error set CHQ_RUNS to a folder for the build and the results)
endif
override BUILD_DIR := $(CHQ_RUNS)/build-front
include Makefile
SP_LIB_MOUNT += -v $(abspath $(BUILD_DIR)):$(abspath $(BUILD_DIR))
SP_SRCS_main := test-front/front.c $(filter-out src/main.c,$(SP_SRCS_main))
$(TMP_DIR)/main.o: test-front/front.c test-front/Makefile
