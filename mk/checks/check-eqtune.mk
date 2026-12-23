CHECKS += check-eqtune
#| the speaker's tuning (Improved Speaker's chain) on test tones: off touches nothing, each kind of
#| band does what its curve says, the compressor holds a tone where its threshold and ratio put
#| it, the limiter lets no sample past its ceiling, a change moves with no click, and the cost of
#| a second of 48 kHz stereo; its shared file and a profile's text read back what was written; a
#| program that follows the file tunes 16-bit sound, leaves it to the sample while its own hold
#| is set (the sound is not on the speaker) and takes the tuning back after; and every profile in
#| `res/speaker` is one the launcher takes, named for a handheld
