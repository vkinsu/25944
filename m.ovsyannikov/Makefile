TASKS = task9 task10 task17 task18 task21 task25 task30 task31 task32

all clean:
	@set -e; libs=; if [ "$$(uname -s)" != SunOS ]; then libs=LIBS=; fi; for dir in $(TASKS); do (cd "$$dir" && $(MAKE) $$libs $@); done
