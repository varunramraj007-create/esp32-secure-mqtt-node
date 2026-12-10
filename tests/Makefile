# Host unit tests for components/node_core (no ESP32 needed).
#   make        build and run all tests
#   make clean
CC      ?= gcc
CFLAGS  ?= -std=c11 -Wall -Wextra -Werror -O1 -g
CORE    := ../components/node_core
CPPFLAGS := -I$(CORE)/include
SRCS    := $(wildcard $(CORE)/src/*.c)
HDRS    := $(wildcard $(CORE)/include/*.h)
TESTS   := test_form test_json test_validate test_button test_led \
           test_net_validate test_topics test_command test_fsm test_discovery
BIN     := bin

.PHONY: all test clean
all test: $(addprefix $(BIN)/,$(TESTS))
	@fail=0; for t in $^; do ./$$t || fail=1; done; \
	if [ $$fail -eq 0 ]; then echo "ALL HOST TESTS PASSED"; else echo "SOME TESTS FAILED"; exit 1; fi

$(BIN)/%: %.c $(SRCS) $(HDRS) test_util.h | $(BIN)
	$(CC) $(CFLAGS) $(CPPFLAGS) -o $@ $< $(SRCS)

$(BIN):
	mkdir -p $@

clean:
	rm -rf $(BIN)
