package com.zyperos.installer.core;

import java.io.EOFException;
import java.io.IOException;
import java.io.InputStream;

/**
 * A card image, unpacked, that can be read from any byte: an .img.xz seeks to the block that
 * byte is in (the release's are made with xz -T0, in blocks), a plain .img skips to it.
 */
public interface ImageSource {
    /** The image from byte {@code offset}, unpacked. The caller closes it. */
    InputStream openAt(long offset) throws IOException;

    /** The image's size, unpacked */
    long size();

    /** {@code n} bytes of {@code in} read whole: an image that ends before is an error */
    static byte[] readFully(InputStream in, int n) throws IOException {
        byte[] b = new byte[n];
        int got = 0;
        while (got < n) {
            int k = in.read(b, got, n - got);
            if (k < 0) throw new EOFException("The image ended early.");
            got += k;
        }
        return b;
    }

    /** {@code n} bytes of {@code in} passed over: an image that ends before is an error */
    static void skipFully(InputStream in, long n) throws IOException {
        while (n > 0) {
            long k = in.skip(n);
            if (k > 0) {
                n -= k;
                continue;
            }
            if (in.read() < 0) throw new EOFException("The image ended early.");
            n--;
        }
    }
}
