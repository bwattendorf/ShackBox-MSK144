CFLAGS = -O3 -Wall -Wextra -Werror -IMSK144
CODE = MSK144/msk.c MSK144/msk.h MSK144/msk_tables.h MSK144/ftext.c MSK144/ftext.h
test: test_msk test_text test_wav MSK144/pings.wav
	./test_text && ./test_msk
test_msk: tests/test_msk.c $(CODE)
	$(CC) $(CFLAGS) tests/test_msk.c MSK144/msk.c -lm -o $@
test_text: tests/test_text.c $(CODE)
	$(CC) $(CFLAGS) tests/test_text.c MSK144/ftext.c -o $@
test_wav: tests/test_wav.c $(CODE)
	$(CC) $(CFLAGS) tests/test_wav.c MSK144/msk.c MSK144/ftext.c -lm -o $@
.PHONY: test
MSK144/pings.wav: tests/mkwav.c $(CODE)
	$(CC) $(CFLAGS) tests/mkwav.c MSK144/msk.c -lm -o mkwav && ./mkwav $@
