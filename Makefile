CC ?= gcc
CXX ?= g++
CFLAGS := -std=c11 -O2 -Wall -Wextra -Wno-format-truncation
GTK_CFLAGS := $(shell pkg-config --cflags gtk+-3.0)
GTK_LDFLAGS := $(shell pkg-config --libs gtk+-3.0)
QT_CFLAGS := -std=c++17 -O2 -Wall -Wextra $(shell pkg-config --cflags Qt6Widgets 2>/dev/null)
QT_LDFLAGS := $(shell pkg-config --libs Qt6Widgets 2>/dev/null)

TARGET_GTK := lintoys
TARGET_QT := lintoys-qt

.PHONY: all gtk qt both clean install

all: gtk

gtk: $(TARGET_GTK)

qt: $(TARGET_QT)

both: $(TARGET_GTK) $(TARGET_QT)

src/sysinfo.o: src/sysinfo.c src/sysinfo.h
	$(CC) $(CFLAGS) -c src/sysinfo.c -o src/sysinfo.o

src/yt_engine.o: src/yt_engine.c src/yt_engine.h
	$(CC) $(CFLAGS) -c src/yt_engine.c -o src/yt_engine.o

$(TARGET_GTK): src/main.c src/sysinfo.o src/yt_engine.o src/sysinfo.h src/yt_engine.h src/style.h src/icons.h
	$(CC) $(CFLAGS) $(GTK_CFLAGS) src/main.c src/sysinfo.o src/yt_engine.o -o $(TARGET_GTK) $(GTK_LDFLAGS)

$(TARGET_QT): src/main_qt.cpp src/sysinfo.o src/yt_engine.o src/sysinfo.h src/yt_engine.h src/icons.h
	$(CXX) $(QT_CFLAGS) src/main_qt.cpp src/sysinfo.o src/yt_engine.o -o $(TARGET_QT) $(QT_LDFLAGS)

install: $(TARGET_GTK)
	install -Dm755 $(TARGET_GTK) $(HOME)/.local/bin/$(TARGET_GTK)
	install -Dm644 lintoys.desktop $(HOME)/.local/share/applications/lintoys.desktop

clean:
	rm -f $(TARGET_GTK) $(TARGET_QT) src/*.o
