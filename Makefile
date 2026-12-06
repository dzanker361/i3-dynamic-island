CC ?= cc
CFLAGS ?= -O2 -Wall -Wextra
CPPFLAGS += $(shell pkg-config --cflags x11 json-c)
# Xft renders Commit Mono/Nerd fonts when development headers are present.
ifneq ($(shell pkg-config --exists xft fontconfig && echo yes),)
CPPFLAGS += -DHAVE_XFT $(shell pkg-config --cflags xft)
LDLIBS_PANEL += $(shell pkg-config --libs xft fontconfig xrender)
endif
# 1.9: input shape of the auto-hidden bar (libXext, part of every X install)
ifneq ($(shell pkg-config --exists xext && echo yes),)
CPPFLAGS += -DHAVE_XSHAPE
LDLIBS_PANEL += $(shell pkg-config --libs xext)
endif
LDLIBS_PANEL += $(shell pkg-config --libs x11 json-c) -lm
LDLIBS_HELPER := -lX11
all: i3-island i3-helper quick-notes-x11
i3-island: i3-island.c island-ui-model.h i3-notes-target.h island-czech-date.h island-conf.h island-launcher.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 -o $@ i3-island.c $(LDLIBS_PANEL)
i3-helper: i3-helper.c island-worktimer.h island-conf.h island-launcher.h
	$(CC) $(CFLAGS) -std=c11 -o $@ $< $(LDLIBS_HELPER)
NOTES_CFLAGS := $(shell pkg-config --cflags xft)
NOTES_LIBS := $(shell pkg-config --libs xft) -lX11
quick-notes-x11: quick-notes-x11.c
	$(CC) $(NOTES_CFLAGS) $(CFLAGS) -std=c11 -o $@ $< $(NOTES_LIBS)
test: all
	python3 -m unittest discover -s tests -v
clean:
	rm -f i3-island i3-helper quick-notes-x11
.PHONY: all test clean
