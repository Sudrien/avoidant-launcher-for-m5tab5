# main/i18n.c over the committed main/i18n_tab.c, on the host
# (u-avoidant-0016), and tools/i18n.py check: the YAML and the table
# agree with the source. u-avoidant-0017: and tools/gen_uifont.py check,
# main/uifont_tab.c against the YAML, i18n/apps.txt and the fonts of
# FECKLESS_GFX (a feckless_graphics_handler; managed_components/ after a
# build), skipped, and said so, without one.
#
#   make -C m5tab5/test/i18n [MINIZ=<dir with miniz.c and miniz.h>] [FECKLESS_GFX=<dir>]
#
# The firmware inflates with the ROM's tinfl; here it is miniz's, the
# same code: pngle's copy (kikuchan/pngle, src/), or feckless-libs'
# feckless_image_handler/vendor after its configure. Without one, only
# the check runs, and says so. miniz itself is built without the
# sanitizers: it stores unaligned words on purpose.
#
# SPDX-License-Identifier: MIT
CC ?= cc
MINIZ ?=
FECKLESS_GFX ?= $(firstword $(wildcard ../../managed_components/feckless_graphics_handler))
CFLAGS := -std=gnu11 -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined \
          -fno-sanitize-recover=all -Ifake -I../../main
LDFLAGS := -fsanitize=address,undefined

all: run

miniz.o: $(MINIZ)/miniz.c
	$(CC) -O1 -w -c -o $@ $<

i18ntest: i18ntest.c ../../main/i18n.c ../../main/i18n.h ../../main/i18n_tab.c miniz.o
	$(CC) $(CFLAGS) -I$(MINIZ) -o $@ i18ntest.c ../../main/i18n.c ../../main/i18n_tab.c \
	    miniz.o $(LDFLAGS)

run:
	python3 -I ../../tools/i18n.py check
	@if [ -n "$(FECKLESS_GFX)" ]; then python3 -I ../../tools/gen_uifont.py check --feckless $(FECKLESS_GFX); \
	else echo "uifont: no FECKLESS_GFX=<dir> (or build first); not checked"; fi
	@if [ -n "$(MINIZ)" ] && [ -f "$(MINIZ)/miniz.c" ]; then $(MAKE) i18ntest && ./i18ntest; \
	else echo "i18n: no MINIZ=<dir> with miniz.c; the C test not run"; fi

clean:
	rm -f i18ntest miniz.o
.PHONY: all run clean
