.POSIX:

PREFIX = /usr/local
BINDIR = $(PREFIX)/bin

CXX = c++
CXXFLAGS = -O2

PKG_CONFIG = pkg-config

NAME = bsnes-example

FLAGS = -std=c++11 -Wall -Wextra -Wshadow -pedantic

CFLAGS_LIBBSNES = `$(PKG_CONFIG) --cflags libbsnes`
LIBS_LIBBSNES = `$(PKG_CONFIG) --libs libbsnes`

CFLAGS_SDL3 = `$(PKG_CONFIG) --cflags sdl3`
LIBS_SDL3 = `$(PKG_CONFIG) --libs sdl3`

CFLAGS_SAMPLERATE = `$(PKG_CONFIG) --cflags samplerate`
LIBS_SAMPLERATE = `$(PKG_CONFIG) --libs samplerate`

INCLUDES = $(CFLAGS_LIBBSNES) $(CFLAGS_SDL3) $(CFLAGS_SAMPLERATE)
LIBS = $(LIBS_LIBBSNES) $(LIBS_SDL3) $(LIBS_SAMPLERATE)

BUILD_FLAGS = $(CXXFLAGS) $(FLAGS) $(CPPFLAGS) $(INCLUDES)

all: $(NAME)

$(NAME): example.cpp
	$(CXX) $(BUILD_FLAGS) -o $@ $? $(LDFLAGS) $(LIBS)

install: all
	mkdir -p $(DESTDIR)$(BINDIR)
	cp $(NAME) $(DESTDIR)$(BINDIR)/

uninstall:
	rm -f $(DESTDIR)$(BINDIR)/$(NAME)

clean:
	rm -f $(NAME)
