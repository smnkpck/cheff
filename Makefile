CC=g++
CFLAGS=-Wall -Wextra -pedantic -std=c++23

build:
	$(CC) $(CFLAGS) main.cpp -o cheff

all: build

run: build
	./cheff
