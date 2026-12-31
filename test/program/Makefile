# Tests for the program upload, run from this directory with make. The data
# flash is an array here, see fake_store.h.

ROOT = ../..
BUILD = build
SANITIZE = -g -O1 -fsanitize=address,undefined

.PHONY: host clean
host: $(BUILD)/program_test
	$(BUILD)/program_test

$(BUILD)/program_test: $(ROOT)/src/program.c program_test.c fake_store.h
	@mkdir -p $(BUILD)
	$(CC) $(SANITIZE) -Wall -Werror -I$(ROOT)/src -DPROGRAM_HOST_TEST -include fake_store.h \
		$(ROOT)/src/program.c program_test.c -o $@

clean:
	rm -rf $(BUILD)
