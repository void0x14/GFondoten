CC ?= gcc
CFLAGS ?= -O3 -mavx2
SRC = kaynak/hazirla.c

all: hazirla

hazirla: $(SRC) kaynak/media.h kaynak/write.h kaynak/ayrim.h
	$(CC) $(CFLAGS) -o $@ $(SRC) -lpthread

statik: $(SRC) kaynak/media.h kaynak/write.h kaynak/ayrim.h
	$(CC) $(CFLAGS) -static -o hazirla $(SRC) -lpthread

test: kaynak/bits_test.c kaynak/gps_test.c $(SRC) kaynak/media.h kaynak/write.h kaynak/ayrim.h
	$(CC) $(CFLAGS) -o /tmp/bits_test kaynak/bits_test.c -lpthread && /tmp/bits_test
	$(CC) $(CFLAGS) -o /tmp/gps_test kaynak/gps_test.c -lpthread && echo "gps_test derlendi"

temiz:
	rm -f hazirla /tmp/bits_test /tmp/gps_test

.PHONY: all statik test temiz
