CHECKS += check-pkmotor
#| a port's rumble on a motor that is a plain line (`tools/pkmotor.h`: the Brick's, the Brick Pro's
#| and the Smart Pro's), on a clock moved by hand: an effect's play, length, delay, repeats, change,
#| stop and erase as the kernel's ff-memless has them, two added up, all stopped for the in-game menu,
#| and `diatom/port/brick_motor.h`'s duty cycle and its stop for a port gone quiet; MENU > Sound >
#| Rumble's share and the port's gain (`pkcopy_share`: none at Off); which kernels may be given a pad
#| with force feedback (`pkcopy_ff_safe`: before 4.14 only one that shows it has the fix); and on Linux the helper that
#| drives the line, on a file: started by the first play alone, and the line low when portkeys closes
#| the pad, exits, is killed or gets a TERM with it

check-pkmotor:
	@mkdir -p build-native
	@$(CC) -std=gnu11 -Wall -Wextra -Werror -D_GNU_SOURCE -O1 -g -Isrc -Itools -o build-native/pkmotor-check \
		tools/pkmotor-check.c tools/pkmotor.c tools/pkcopy.c
	@./build-native/pkmotor-check
