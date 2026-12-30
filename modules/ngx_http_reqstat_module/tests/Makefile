# Stand-alone unit tests for the reqstat JSON serialization.
#
# The test binary stubs the handful of ngx primitives the header needs, so
# nothing here requires a built tengine.
#
#   make        - build and run every test
#   make clean  - remove the built binaries
#   make SANITIZE=  - build without the sanitizers
#
# Zone keys come from the client, so the tests run under AddressSanitizer and
# UndefinedBehaviorSanitizer by default: an out-of-bounds access fails the run
# even when the result looks right.

CC       ?= cc
CFLAGS   ?= -Wall -Wextra -Werror -g -O0
SANITIZE ?= -fsanitize=address,undefined -fno-sanitize-recover=all \
            -fno-omit-frame-pointer

BINS    := test_reqstat_json

.PHONY: all check clean

all: check

test_reqstat_json: test_reqstat_json.c ../ngx_http_reqstat_json.h
	$(CC) $(CFLAGS) $(SANITIZE) -o $@ $<

# Runs every binary; fails the target if any of them fails, after running all.
check: $(BINS)
	@rc=0; \
	for t in $(BINS); do \
		echo "== ./$$t"; \
		./$$t || rc=1; \
	done; \
	exit $$rc

clean:
	rm -rf $(BINS) *.dSYM *.o
