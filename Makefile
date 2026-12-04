CC      ?= gcc
CFLAGS  ?= -O3 -Wall -Wextra -Werror -std=c99
PREFIX  ?= $(HOME)/.local
BINDIR  := $(PREFIX)/bin
TARGET  := pfetch-fast

.PHONY: all clean install uninstall bench

all: $(TARGET)

$(TARGET): pfetch-fast.c
	$(CC) $(CFLAGS) $< -o $@

install: $(TARGET)
	install -d $(DESTDIR)$(BINDIR)
	install -m 755 $(TARGET) $(DESTDIR)$(BINDIR)/$(TARGET)

uninstall:
	rm -f $(DESTDIR)$(BINDIR)/$(TARGET)

bench: $(TARGET)
	@python3 -c 'import subprocess, time; t0 = time.perf_counter(); [subprocess.run(["./$(TARGET)"], stdout=subprocess.DEVNULL, check=True) for _ in range(100)]; dt = time.perf_counter() - t0; print(f"100 runs: {dt*1000:.2f} ms ({dt*10:.3f} ms/run)")'

clean:
	rm -f $(TARGET)
