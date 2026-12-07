# The TLS memory of the chip

## The problem

The device must hold two TLS contexts at the same time:

* the **portal** — the HTTPS page of the setup (a server context), and
* the **printer** — the MQTT connection of the printer (a client context).

The Arduino core's mbedTLS is built with `CONFIG_MBEDTLS_SSL_MAX_CONTENT_LEN = 16384`.
Every context therefore asks for two buffers of 16 717 bytes, plus the structures of
the handshake: about **36 600 bytes** each, **73 000 bytes for the two**.

The chip has one block of 110 580 bytes at the start. The WiFi takes 28 672 of it and
the two task stacks take 9 216. What is left is not enough for the handshake of the
printer, and the handshake dies with `-17040`
(`MBEDTLS_ERR_RSA_PUBLIC_FAILED` + `MBEDTLS_ERR_MPI_ALLOC_FAILED`).

## The numbers

| what | bytes |
|---|---|
| the block of the heap at the start | 110 580 |
| the secure side of the portal | 33 434 |
| the network of the WiFi | 28 672 |
| the stacks of the two tasks | 9 216 |
| the secure side of the printer | 36 642 |
| **what is left for the handshake** | **2 616** |

The handshake of the printer needs about 5 000 bytes (the temporary numbers of the
big-number operations of RSA) and the reading of the certificate of the broker needs
about 2 000 (the certificate of the broker is 1 609 bytes). So the handshake cannot
fit, and the portal cannot be used while the printer is connected.

## The fix

The buffers of the two contexts are the only big thing that can be made smaller.
`MBEDTLS_SSL_MAX_CONTENT_LEN` decides their size, and it is a number of the build,
not a number of the run: the prebuilt library of the core cannot be shrunk at run
time (it has no `MBEDTLS_SSL_VARIABLE_BUFFER_LENGTH`).

So the library is built again, for the same chip, with the same version (2.28.7) and
the same configuration of Espressif, but with a smaller content length:

* `MBEDTLS_SSL_MAX_CONTENT_LEN = 8192` — the buffers of a context become **8 525
  bytes** each (measured on the device, not calculated), a context **17 050 bytes**,
  the two about **34 100**.

The size of the reports of the printer (7 149 bytes today) is not a problem:
the broker honours the extension of TLS `max_fragment_length` (proved with
`openssl s_client -maxfraglen 4096`: 59 records instead of 36), so the reports can
be split into records that fit.

The layout of the structures of mbedTLS does not depend on the content length, so the
library that is built again fits with the parts of the framework that were built
before (`libesp-tls` and friends) — only the size of the buffers changes.

### What was built again, and what was not

Only the **core of TLS** is built again. The parts of the library that do the
numbers and the certificates (`libmbedx509`, `libmbedcrypto`) are the ones of the
framework and are left alone: their layout does not depend on the content length,
and building them again would mean that the two halves of the library are not the
same version any more.

The two halves have to agree about one thing: the **configuration**. The build of
the project puts its own `include/mbedtls/esp_config.h` in front of the one of
Espressif, so the library that is built again and the library of the framework are
configured the same way.

### The steps

1. `tools/mbedtls/build.sh` — builds the library for the chip from the sources of
   mbedTLS 2.28.7 with the configuration of Espressif and the smaller content length.
2. `include/mbedtls/esp_config.h` — the configuration of the build: the
   configuration of Espressif, with the smaller content length. It is in front of
   the one of the framework, so the two halves of the library are configured the
   same way.
3. `src/xtouch/mbedtls_hw.cpp` — the source of the random numbers for the entropy
   of mbedTLS (the build of Espressif has its own; ours uses the random of the chip).
4. `tools/mbedtls/platformio_mbedtls.py` — a **pre** extra script of the build: it
   puts the library that is built again in front of the library of the core.
5. The measure on the device: the block of the heap at the connection of the printer,
   the connection itself, and the portal next to it.

### The proof that it worked

The number is in the program itself, and it can be read out of it:

```sh
xtensa-esp32-elf-objdump -d .pio/build/xtouch28-ota/firmware.elf | grep -A 4 mbedtls_ssl_setup
```

`mbedtls_ssl_setup` asks for **8 525** bytes per buffer. The same run on the
device shows the portal and the printer talking at the same time, with the page
of the setup answering while the printer pushes its status every second.

### The memory that is left

The room that the fix gives back is not spent on nothing: the pool of the screen
of the device is 44 KB (it was 32 KB while the TLS problem was open), the buffer
of the drawing is 2 048 lines, and the room of the pieces of the screen of the
portal is 8 216 bytes (a head of twelve bytes and the colours of 2 048 pixels,
twice) and is only asked for when a browser asks for it.

The two connections no longer take turns: the secure side of the portal is made
**once**, at the start, while the memory of the chip is still in one piece, and
every browser that comes takes it again with `mbedtls_ssl_session_reset`. The
context is never given back — it is made once and it stays.

### The record of the page

The page of the portal goes out in **pieces of two kilobytes**: the pieces are
gathered in a buffer of their own before they are written, so the page is a
handful of records of TLS and not two hundred small ones. The overhead of a
record is twenty-one bytes (the head of five and the mark of sixteen), so two
hundred records would carry four kilobytes of nothing on top of a page of
seventeen.

The write does not wait for the browser: the socket is asked whether it can
take the bytes now, and the answer "not now" goes back to the library of TLS,
which comes back later. The framework of the network writes in blocks and waits
for the socket when it is full — and it waits for ten whole seconds, which
would close the page of the setup for everybody else.

