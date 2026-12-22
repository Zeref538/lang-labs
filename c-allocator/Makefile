CFLAGS = -std=c17 -Wall -Wextra -Werror

test:
	$(CC) $(CFLAGS) -g -fsanitize=address,undefined -o /tmp/heap-test test.c heap.c
	/tmp/heap-test

bench:
	@$(CC) $(CFLAGS) -O2 -o /tmp/heap-sim sim.c heap.c
	@for t in gcc python git; do gunzip -c traces/$$t.gz > /tmp/$$t.trace; \
	  echo; echo "**$$t**, $$(($$(wc -c < /tmp/$$t.trace) / 8)) calls"; echo; \
	  echo "| Allocator | Asked for | Used | Wasted | Per call |"; echo "|---|---|---|---|---|"; \
	  for a in 0 1 2 3; do /tmp/heap-sim /tmp/$$t.trace $$a; done; done

record:
	sh record.sh

.PHONY: test bench record
