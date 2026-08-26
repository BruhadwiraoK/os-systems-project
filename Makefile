CC = gcc
CFLAGS = -Wall -Wextra -O2 -std=c11 -D_POSIX_C_SOURCE=200809L -D_DEFAULT_SOURCE
SRC = src

all: scheduler_sim allocator_bench ipc_demo

scheduler_sim: $(SRC)/scheduler.c
	$(CC) $(CFLAGS) -pthread $(SRC)/scheduler.c -o scheduler_sim

allocator_bench: $(SRC)/allocator.c $(SRC)/allocator_bench.c $(SRC)/allocator.h
	$(CC) $(CFLAGS) $(SRC)/allocator.c $(SRC)/allocator_bench.c -o allocator_bench

ipc_demo: $(SRC)/ipc_demo.c
	$(CC) $(CFLAGS) $(SRC)/ipc_demo.c -o ipc_demo

run-all: all
	@echo "=================== SCHEDULER SIMULATION ===================="
	./scheduler_sim
	@echo ""
	@echo "=================== ALLOCATOR BENCHMARK ======================"
	./allocator_bench
	@echo ""
	@echo "=================== IPC / SYSTEM CALLS DEMO ==================="
	./ipc_demo

clean:
	rm -f scheduler_sim allocator_bench ipc_demo

.PHONY: all run-all clean
