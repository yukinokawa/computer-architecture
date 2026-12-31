CC = gcc
CFLAGS = -Wall -Wextra -std=c99 -O2
TARGET = cacheSim.out
TESTS = $(basename $(notdir $(wildcard tests/*.txt)))
POLICIES = lru fifo lfu

all: $(TARGET)

$(TARGET): main.c
	$(CC) $(CFLAGS) -o $@ $<

test: $(TARGET)
	@failed=0; \
	for t in $(TESTS); do \
		for p in $(POLICIES); do \
			if ./$(TARGET) $$p tests/$$t.txt | cmp -s - tests/$$t.$$p.expected; then \
				echo "PASS $$t $$p"; \
			else \
				echo "FAIL $$t $$p"; failed=1; \
			fi; \
		done; \
	done; \
	exit $$failed

clean:
	rm -rf $(TARGET) *.dSYM

.PHONY: all test clean
