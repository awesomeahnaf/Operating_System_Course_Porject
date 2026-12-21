# Works two ways:
#  1) On Windows with MinGW/MSYS2 installed: run `make` (uses gcc).
#  2) Cross-compiling from Linux/WSL with mingw-w64 installed: run
#       make CC=x86_64-w64-mingw32-gcc
#     to produce a Windows .exe from a non-Windows machine.

CC = gcc
CFLAGS = -Wall -Wextra -O2
LDLIBS = -luser32

all: focus_jumper.exe

focus_jumper.exe: focus_jumper.c
	$(CC) $(CFLAGS) -o focus_jumper.exe focus_jumper.c $(LDLIBS)

clean:
	rm -f focus_jumper.exe
