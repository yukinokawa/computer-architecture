CC = gcc
CFLAGS = -Wall -Wextra -std=c99 -g
TARGET = runfile
TESTS = $(basename $(notdir $(wildcard tests/*.s)))

all: $(TARGET)

$(TARGET): main.c
	$(CC) $(CFLAGS) -o $@ $<

test: $(TARGET)
	@failed=0; \
	for t in $(TESTS); do \
		if ./$(TARGET) tests/$$t.s && cmp -s tests/$$t.o tests/$$t.expected; then \
			echo "PASS $$t"; \
		else \
			echo "FAIL $$t"; failed=1; \
		fi; \
	done; \
	exit $$failed

clean:
	rm -rf $(TARGET) tests/*.o *.dSYM

.PHONY: all test clean
