# SPDX-License-Identifier: MIT
# The receiver on the host, against web/ymodem.js, the web flasher's
# sender: `make && node send.mjs`.
#
# u-avoidant-0015: the receiver is feckless-libs' feckless_console now (its
# 9030), and so are rx_host.c, the stdio stand-in for the card writer and
# run.sh (the receiver against lrzsz's sz). FECKLESS is that component:
# managed_components/feckless_console after a build, or a checkout's
# components/feckless_console.
FECKLESS ?= ../../managed_components/feckless_console
CFLAGS ?= -O2 -Wall -Wextra -Werror
INC := -I $(FECKLESS)/include -I $(FECKLESS)/test/fake -I $(FECKLESS)/../feckless_storage_handler/include
rx_host: $(FECKLESS)/test/rx_host.c $(FECKLESS)/src/ymodem.c $(FECKLESS)/test/fakewriter.c
	$(CC) $(CFLAGS) $(INC) -o $@ $^
clean:
	rm -rf rx_host out
.PHONY: clean
