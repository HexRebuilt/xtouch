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

Only the **core of TLS** is built again, together with the **cipher** (the
cipher of AES, of GCM and the rooms of the ciphers). The parts of the library
that do the certificates and the other numbers (`libmbedx509`, the rest of
`libmbedcrypto`) are the ones of the framework and are left alone: their
layout does not depend on the content length, and building them again would
mean that the two halves of the library are not the same version any more.

The cipher is built again because the cipher of the **hardware** of the chip
does not encrypt the body of the records: the reason is told in
[The body of the record that was in the clear](#the-body-of-the-record-that-was-in-the-clear).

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

## The rooms of the connections

There is **one room of a connection of TLS at a time**, and the rule that
follows from it is kept everywhere:

> **A question of the internet takes the printer off the air, and the two never
> share the room.**

The connection of the printer is made once, when the program starts, and it
stays. A question that goes out to the internet (the instance of Bambuddy, the
place of the updates, the test of a section of the page) makes a **connection
of its own**, and the connection of the printer is put on hold while the
question is made: the printer is disconnected, its room is given back, and it
is made again when the question is done.

The reason is the memory and not the comfort: a connection of TLS asks for
about **22 000 bytes** (the room of the context, 5 300, and the two buffers of
the records, 8 525 each), and the heap of eight bits of the chip has about
**45 000 bytes** free when the device is quiet. Two connections at the same
time do not fit, and the question that asks for its room when the memory is
full of small pieces does not get it: the library of the core asks with a
plain `new`, and a plain `new` that cannot be satisfied **stops the device
without a word**. That was the reason of the loop of stops of the summer of
2026, measured and proved: a second `WiFiClientSecure` that was made before
the scheduler of the system took 5 300 bytes of the memory of the chip, and
the idle task of the system had not enough room left for its stack.

The **lock of the connection** (`src/xtouch/client_lock.h`) is what keeps the
questions out of each other, and the **hold of the printer** is what gives the
room back before a question is made. The page of the portal takes the lock for
the whole time a browser is on the page, so the questions of the device wait
until the browser is gone.

### The room that the core of the chip empties

The core of the chip empties the room of a connection when it is closed: the
socket becomes the number zero, and a later close of the connection closes the
standard input of the program. The room is made ready again after every close
(`XtouchSecureClient::stop()` calls `ssl_init()` again), so the next use of
the connection finds a room the core understands.

## The name of the certificate

The core of the chip asks the certificate of the thing for the **address** of
the thing. The certificate of a printer carries the **serial** of the printer
in it, and not the address of the network, so a certificate that was good and
signed by the certificate of the user was refused for a name that was not in
it (`-9984`, `X509 - Certificate verification failed`).

The device asks now for the serial of the printer, and, when the certificate
carries another name, it **learns the name from the certificate itself**: the
thing is asked once without checking the certificate (only a name is taken
from the answer) and it is asked again with the certificate of the user and
with the name that the certificate carries. The certificate is always checked
in the question that counts — the name is a word and not a proof — and the
name that was learned is remembered, so the question is made once and not at
every connection.

The library of the chip does not say *what* was wrong with the certificate:
the answer is in the room of the connection, and the room is emptied when the
connection is closed. The device reads the answer before the room goes
(`XtouchSecureClient::rememberWhy()`), and it only learns a name when the
name was the **only** thing that was wrong. A certificate that is not good at
all is not a name that is wrong, and the device does not ask the thing again
for nothing.

## The big numbers of the certificates of the internet

The handshake of TLS checks the signature of the certificate of the thing, and
the numbers of a big key want room: a certificate with a key of **4096 bits**
(the kind of certificate that a public house gives today) wants about **4 000
bytes** of temporary numbers, and a certificate with a key of 2048 bits wants
about half of that.

The heap of eight bits of the chip has about 45 000 bytes free when the
device is quiet and about **13 000** while a question is in flight. A
handshake with a big key can therefore fail with `-17040`
(`MBEDTLS_ERR_RSA_PUBLIC_FAILED` + `MBEDTLS_ERR_MPI_ALLOC_FAILED`) when the
page of the setup is open, and it succeeds a second later when the page is
gone. The device says so when it happens: the test of a section tells the
user that the device **did not have the memory** for the question, and not
that the thing refused the certificate.

## One secure connection at a time

The chip has room for **one** secure connection of its own at a time. A
connection of TLS wants about twenty-two kilobytes in one piece (the room of
the records, in and out), and the pool of eight bits of the chip has about
forty-five thousand bytes free when the device is quiet.

The device therefore keeps **one** connection open and makes every question
through it. The connection with the instance of BambuBuddy is opened as soon
as the network of the user is there, and it is kept between the questions:
the handshake is made once, and the memory of the chip is the same after every
question.

Two things follow from that, and both were learned the hard way:

- **The connection with the instance is never closed.** A second handshake on
  this chip does not work: the pool is in pieces by then, the arithmetic of
  the key of four thousand and ninety-six bits cannot find its four pieces of
  a kilobyte, and the handshake says that the certificate is "not correctly
  signed by the trusted CA" — which is a lie: the truth is that the chip had no
  room left. The connection that is open is therefore **kept**, and a question
  that wants a room of its own has to wait for it.
- **The question of the certificate of the printer needs a room of its own**,
  and there is none while the connection with the instance is open. The test of
  the section `printer` says so instead of pretending that the certificate was
  refused:

  ```
  The certificate of the printer was not tried: the device is talking to the
  instance of Bambuddy, and the memory of the chip does not have room for two
  secure connections at the same time.
  ```

  That is not a fault: while the status comes from the instance, the printer is
  not asked over MQTT at all, and the certificate of the printer is not needed.
  When the device talks to the printer over MQTT, **that connection is the
  question of the certificate**, and the device remembers the answer.

The page of the setup holds the room of the chip while it writes a page, so
that the handshake of the printer does not walk into a memory that is in
pieces. The test of a section holds the room only while it is asking, so that
the page is not kept waiting for twenty seconds — and the page waits for the
room instead of being closed.

## The rooms that are asked for too late
A room that is asked for **after** the memory of the chip is in pieces is a
room that is not given. The handshake of TLS breaks the pool of the chip into
pieces of about five hundred bytes, and a room of four kilobytes that is
asked for after the handshake is a room that does not come.

Two rooms of the device were asked for at the wrong time, and both are asked
for **before** the question now:

| The room | How big | When it is asked for |
|---|---|---|
| The room of the answer of a question of the internet | 4 608 | At the start of the program, while the pool is whole |
| The room of the reading of the status of BambuBuddy | 4 096 | At the start of the program, while the pool is whole |
| The room of the filter of the status | 2 048 | At the start of the program, while the pool is whole |

The room of the answer is a `String` of the program that is **made once** and
kept. The `String` of the program grows by asking for more room every time it
grows, and the room it asks for is the room of the chip: a body of 3 965
bytes made the `String` ask for 2 308 bytes that the chip could not give, and
the answer was lost. The room is asked for **once**, at the start, and the
reader refuses a piece that does not fit instead of reading half of an answer.

The reading of the status and its filter are the same story: ArduinoJson
takes **one flat room** for the whole of the document, so a room of four
kilobytes is one piece of memory that has to be there in one piece.

## The rooms that are not needed at all

A room that is not used is a room that is taken away from the rooms that are
used. When the source of the status is the **API of BambuBuddy**, the
connection of the MQTT of the printer is not opened at all, and the rooms of
the MQTT are not asked for:

| The room | How big |
|---|---|
| The reader of the messages of the printer | 8 192 |
| The filter of the messages of the printer | 2 048 |
| The stream of the messages of the printer | 12 288 |

That is more than **twenty-two kilobytes** of the pool of eight bits of the
chip, and the pool of the chip is the thing that is tight. The rooms of the
MQTT are made **on demand** now: they are asked for when the first message of
the printer comes, and they are never asked for when the source of the status
is not the printer.

## The name of the server that is not found

The core of the chip asks the name of the server and, when the answer of the
network does not come, it **returns without a word**: the call returns zero and
the number of the last failure of the library of TLS is still in the
connection. The device read that old number and told the user that the
certificate of the server "wanted its data to be aligned" — a lie about a
thing that was never asked.

The device asks the name itself now (`XtouchSecureClient::connectNamed()`), and
when the answer does not come it says so:

```
the name of the server was not found
```

The question of the section that failed says the same thing, and the test of
the address of the instance is honest about it. A name that is not found is
not a certificate that is bad, and the two are told apart.

## The address of the instance and its key go together

The address of the instance of BambuBuddy and its key are **two halves of one
setting**, and they are read as one piece
(`src/xtouch/instance_pair.hpp`, `src/xtouch/instance_pair.cpp`).

The task of the instance is asking the instance at this moment, and the page of
the setup writes the settings while the device is running. A reader that took
the address and the key at two different moments could get the address of one
instance and the key of another one — and the instance refuses the key of
another instance with the number `401`, which looks like a wrong key and is
not one.

The pair is therefore written and read under a lock of the chip
(`portMUX_TYPE`), and the reader takes a **copy** of the pair and not the two
halves one after the other. The rule is tried on the computer
(`test/native/instance_pair_test.cpp`): a value that is too long is cut
without touching the one that comes after it, and the two that come out of
the pair belong to the same instance.

The pair is published when the settings are read into the memory of the chip
(`xtouch_settings_loadSettings()`), and therefore also when the page of the
setup saves them without a restart.

## A change of the place of the status starts the device again

The status of the printer comes from a connection of its own: the connection
with the instance of BambuBuddy, the connection with the printer itself, or
the connection with a broker of messages. **A change of the source of the
status, or of the address of the instance, wants a connection that is not
there yet** — and a connection that is made while the device is running asks
for its room from a memory that is in pieces.

The device therefore **starts itself again** when the place of the status
changes, and it says so on the page:

```
The device xTouch-GLKM starts itself again in a few seconds to make the
connection with the new source of the status.
```

The rule is in `src/xtouch/settings_policy.hpp`
(`xtouch_settings_status_place_changed()`), it is tried on the computer
(`test/native/settings_policy_test.cpp`), and it has two edges that are easy
to get wrong:

- **An empty field keeps what the device knows.** A browser that sends the
  form without the radio of the source must not turn the device into another
  source: the device went on with the source it had.
- **The address of the instance matters only when the instance is the place of
  the status.** The address of an instance that is not used is not a change of
  the place of the status, and the device does not start itself again for it.

Everything else — the name of the network, the code of the printer, the
certificate of the user, the slot of the filament — is taken by the device
that is running, **without a restart**: the page saves, the device applies the
settings to itself and the screen goes on working.

## What the verdict of the verification says

The library of TLS says what is wrong with a certificate in a number of
flags, and the device writes them out when the handshake fails
(`src/xtouch/tls_handshake.cpp`):

| the flag | what it says |
|---|---|
| `0x0100` | the certificate is over |
| `0x0200` | the certificate is of the future |
| `0x08` | the certificate is **not trusted** |
| `0x10` | nobody signed the certificate |
| `0x20` | the signature does not fit |
| `0x80` | nobody vouches for the certificate |

The flag `0x08` is the one that lies. A certificate that is "not trusted" is
what the library says when the **arithmetic of the key did not come out
right**: the key of four thousand and ninety-six bits of a certificate of the
internet wants four pieces of a kilobyte in one piece each, and a chip whose
memory is in pieces cannot give them. The verdict is not a verdict about the
certificate — it is a verdict about the room of the chip.

The library of mbedTLS 2.28.7 makes it worse: it does not look at the answer
of the function that makes the room of Montgomery, so a room that could not be
made leaves the room of the power full of a number that is too big, and the
answer of the power is wrong without a word. The archive that the build makes
carries the fix (`tools/mbedtls/build.sh`, `library/bignum.c`):

```c
MBEDTLS_MPI_CHK(mbedtls_mpi_get_mont_r2_unsafe(&RR, N));
```

The fix makes the library **say that it had no room** instead of saying that
the certificate is bad. The big numbers are made by the **software** of the
library and not by the assembler of the chip: the assembler is faster, but the
build of the software is the one that the framework of Espressif uses, and the
two halves of the library have to be the same build.

## The body of the record that was in the clear

The device connected to the broker of the printer and the broker **refused the
connection without a word**. The handshake was good, the words of the MQTT were
good, and the answer of the broker never came.

### What was measured

The traffic of the device was captured on its way to the printer
(`192.168.0.205:8883`). The handshake of TLS is complete and is good:

```
ClientHello → ServerHello → ClientKeyExchange → CCS → Finished
            → NewSessionTicket → CCS → Finished
```

The **only** record that is wrong is the first record of the application:

```
17 03 03 00 54                      the frame of the record is right
00 00 00 00 00 00 00 01             the number of the record
10 3a 00 04 4d 51 54 54 04 c2 ...  the MQTT CONNECT, IN THE CLEAR
75 a7 58 79 34 82 b2 bb 32 8d ...  the mark of sixteen bytes
```

The body of the record of TLS was **not encrypted**. The frame was right, the
mark was there, and the words of the MQTT were in the clear between the two.

### What it was not

The fault was looked for everywhere else before it was found in the cipher,
and everything else was proved innocent:

| the suspect | the proof that it is innocent |
|---|---|
| the words of the MQTT | the same CONNECT, made by the computer, is answered with `CONNACK 20 02 00 00` |
| the code of the printer | `bblp` and the code of the printer are accepted by the broker |
| the frame of the record | the frame is right, and the mark of sixteen bytes is there |
| the pieces of the record | PubSubClient 2.8 writes a packet in **one** write, and the computer works with the pieces broken on purpose |
| the shape of the structures of TLS | the same version of the library works on the computer, and the sizes of the structures do not change between the two |
| the room of the records | the room is 8 192 bytes, and the body of the record is 84 bytes |

### Where the fault was

The configuration of Espressif takes the cipher of AES and of GCM from the
**hardware** of the chip when the build says so
(`CONFIG_MBEDTLS_HARDWARE_AES` → `MBEDTLS_AES_ALT` and `MBEDTLS_GCM_ALT`). The
hook of the hardware is `esp_aes_gcm_crypt_and_tag`, and it copies the tail of
the body through the stream of the hardware (`esp_aes_process_dma_gcm`). The
body of the record came out of it in the clear.

### The fix

The **cipher of the software** of mbedTLS is used instead of the hook of the
hardware:

1. `include/mbedtls/esp_config.h` takes the hook of the hardware away:

   ```c
   #undef MBEDTLS_AES_ALT
   #undef MBEDTLS_GCM_ALT
   ```

   The two lines come **after** the inclusion of the configuration of
   Espressif, which is what turns the hook on.

2. `tools/mbedtls/build.sh` builds `aes.c`, `gcm.c`, `cipher.c` and
   `cipher_wrap.c` into the archive of the chip.

The **whole** of `cipher.c` has to be built again, and not only the two files of
the cipher: the `cipher.c` of the framework is written against the hook of the
hardware, so the hook cannot be dodged without also replacing the file that
uses it.

And the **table of the ciphers** has to be built again too (`cipher_wrap.c`).
The GCM of mbedTLS is not a cipher of its own: it is built **on top of** the
table (it takes the AES of the table and makes the mode of GCM with it), so a
table of the hardware would make the cipher of the software go through the
hardware again. The table of the project has a **name of its own**
(`xtouch_cipher_definitions`), so the table of the framework can stay in the
program for the parts of the framework that need it (the numbers of the OIDs)
without the two tables fighting over one name.

### What the table is, and why it is not in the header

The table of the ciphers is a list of the ciphers and of the room of each of
them. The shape of the room of a cipher is **not** in the header of mbedTLS:
the header only says that the room exists (`mbedtls_cipher_base_t` is a name
without a shape there), and the shape is decided by `cipher_wrap.c`, which is
the file that builds the table.

So the file that uses the table and the file that builds it have to be of the
same build. The table of the framework and the `cipher.c` of the project were
two different builds, and the room of one was used with the code of the other:
the handshake of the printer failed with `-24832` (`CIPHER - Bad input
parameters`) before it was understood.

The shape of the **other** structures of mbedTLS does not depend on the table:
`mbedtls_cipher_info_t` and `mbedtls_cipher_context_t` are in the header, and
the header of the framework is **the same file, byte for byte**, as the header
of the release of 2.28.7 that the archive of the project is built from. That
was checked before the change was made:

```sh
diff test/host/.cache/mbedtls-mbedtls-2.28.7/include/mbedtls/cipher.h \
     $SDK/include/mbedtls/mbedtls/include/mbedtls/cipher.h
```

(no output means they are the same)

### Why the shapes do not change

The room of the cipher is pointed at by a **pointer**
(`mbedtls_cipher_context_t` holds a `void *cipher_ctx`), and the room of GCM is
not inside the table of the ciphers (`mbedtls_cipher_info_t` of 2.28 has no
room of GCM of its own). The only thing that changes is the **size** of the
room of the cipher, which the cipher decides for itself: a little more room is
asked for in the heap of every connection.

### Why the link does not shout

The archive of the framework defines the same names: `cipher.c.obj` defines
the whole public API of the ciphers (but not `mbedtls_cipher_self_test`),
`gcm.c.obj` defines only `mbedtls_gcm_self_test` and `aes.c.obj` only
`mbedtls_aes_self_test`. The archive of the project is put **in front** of the
one of the framework (`tools/mbedtls/platformio_mbedtls.py`), so the names are
taken from the archive of the project and there is no repeated symbol.
`MBEDTLS_USE_PSA_CRYPTO` is not turned on, so no room of PSA is needed.

### The proof that the cipher is right

The body of the MQTT CONNECT of the device is **60 bytes**, and the test tries
the cipher of the software with a body of that length
(`test/native/cipher_test.cpp`). The answer is the published one of NIST (the
case 17 of GCM, with a key of 256 bits):

```
the body of the software: 16 checks, 0 failures
```

The same test reads the configuration of the project and says that the hook of
the hardware is taken away **after** the configuration of the framework is
included, and that the archive carries the cipher of the software. A cipher
that is wrong, or a configuration that asks for the hardware, breaks the test.

### What it cost

The cipher of the software takes a little more room in the heap of every
connection, and the **memory of the program** was full: the link of the firmware
did not fit any more (272 bytes too much). The store of the materials of the
user (64 materials of 80 bytes) was therefore moved from the memory of the
program to the memory of the chip, where there is room for it. The number of
materials did not change.

## The clock of the chip

The certificate of a thing carries the dates between which it is good, and
the library of the chip looks at the clock of the chip to know whether the
thing is inside those dates. The clock of the chip of the device was at the
epoch **four** — the chip has no battery for the clock, and the framework of
Espressif only asks the network for the time when the program says so.

The device asks now (`src/xtouch/clock_of_day.cpp`): the network of the time
is asked once the WiFi is up, and the answer of a server carries the time of
the day in its head `Date`. The time is **trusted** when it comes from the
network of the time or from the head of an answer of a server, and a time
that is only *plausible* (after the first of January of 2024) is not a time
that a certificate may be checked against.

## The network of the chip and the pieces of its messages

The printer's reports stopped after a few seconds, the page of the setup came
half way and then stopped, and the device said nothing about either. The
fault was not in the TLS, and it was not in the MQTT: it was in the **network
of the chip**.

### The piece of a kilobyte and a half that lwIP always wants

ESP-IDF's lwIP is built with

```
components/lwip/port/include/lwipopts.h:744
#define LWIP_NETIF_TX_SINGLE_PBUF 1
```

With that flag, `tcp_pbuf_prealloc()` (lwip/src/core/tcp_out.c:225-272) gives
up the length of the message and asks for a piece of the **full MSS** (1436
bytes) **whatever the size of the message is**:

```c
alloc = max_length;                 /* the MSS, 1436 bytes */
...
pbuf_alloc(PBUF_TRANSPORT, alloc, PBUF_RAM)   /* -> mem_malloc(1536) */
```

The 1536 bytes are the 1436 of the message and the hundred bytes of the heads
of the piece and of the address of the internet.

So **every** message that the chip sends, and **every** copy that the chip
makes of a message that it receives, wants a piece of 1536 bytes **in one
piece** of the memory of the chip. A window update of forty bytes wants the
same 1536 bytes as a full segment.

And the memory of the chip was in bits: the biggest piece fell to **356 bytes**
at the very moment the data of the broker began to arrive. The network could
then neither copy the data of the broker out nor answer the browser, and the
printer went quiet. The heap was not full — there were 45 732 bytes free — it
was in pieces.

### What is not the reason

Two theories were measured and are **not** the reason. They are written here
because they are the two that look right and are wrong:

| the theory | the measurement |
|---|---|
| the room of the socket of the sender is full | the socket of the printer had sent 952 bytes of a room of 5760 bytes; the room of the socket was empty |
| the pieces of the network are counted in bytes and the count is wrong | `pcb->snd_queuelen` counts **pieces**, not bytes, and `TCP_SND_QUEUELEN` is 17 pieces. The theory of "forty bytes" was wrong |
| Nagle gathers the little messages | `getsockopt(TCP_NODELAY)` answers **1** on the socket of the browser: Nagle was off |
| the memory of the chip is exhausted | the memory of the chip had 45 732 bytes free and the biggest piece of it was 1 268 bytes. The refusal was `errno 11` (`EWOULDBLOCK`) with `SO_ERROR == 0`, and **every** size of the piece failed, down to 32 bytes |
| the heap is the problem and the room of the page is enough | the room of the page made the biggest piece of the chip fall to 1 396 bytes, and the record of the printer was cut at 1 356 bytes of 1 604 |

### The room of the pieces of the network

The pieces of the network are now taken from a room of their own
(`src/xtouch/net_room.cpp`, `src/xtouch/net_room.hpp`):

* the room lives in the **slow memory of the clock** of the chip
  (`rtc_slow_seg`, 7 680 bytes, about 7 560 of them free; the room takes
  6 400). The radio of the chip and the two connections of TLS cannot break
  that memory in pieces and cannot take it away;
* the room is a **free list**, and not a row of boxes: the first attempt used
  four boxes of 1600 bytes and the device proved it wrong — lwIP asks for
  pieces of 16, 24 and 96 bytes as well, and a box per size starved the piece
  of 1536 bytes. Every piece has a head of eight bytes in front of it, and
  the pieces are joined when they come back;
* the room serves **only the pieces of 1024 bytes and more**. lwIP's
  `sys_mbox_new()` and `sys_thread_sem_init()` ask for their room with
  `mem_malloc()` and give it back with the **system** `free()`, and a piece
  that the room gave was then given to a memory that does not know it: the
  device stopped with `assert failed: heap_caps_free heap_caps.c:381 (heap !=
  NULL && "free() target pointer is outside heap areas")`. The little pieces
  come from the heap of the chip, and the `free` of the room is strict: a
  piece that is inside the room and is not the start of a piece of the room
  is kept and never given to the raw `free()`;
* when the room of the network is full, the piece of 1024 bytes and more goes
  to the **room of TLS** (`xtouch_tls_room_take_piece()` and
  `xtouch_tls_room_give_piece()`), which is already carved out of the chip.

### The room that was carved out of the memory of the chip — and why it was not

A second room of 16 384 bytes was carved out of the memory of the chip
**after the radio was up**, to give the pieces of the network a place of
their own. The device associated with the network and then nothing went out:

```
the chip has 56840 bytes free, 11764 in one piece
Connected to the WiFi network with IP: 192.168.0.83
ERROR opening socket
start_ssl_client: -1
---- CONNECTION FAIL ----: -2
```

The radio had the memory it needed to associate and not the memory it needed
to carry a packet. **No room is carved out of the memory of the chip after the
radio is up.** The pieces of the network come from the room of TLS (49 152
bytes, carved out **before** the radio) and from the slow memory of the
clock.

## The wall of the room of the chip

The room of TLS is **49 152 bytes** (`XTOUCH_TLS_ROOM_SIZE`, with a reserve
of 51 200). The number is not a taste: it is a measurement.

| the size of the room | what happened |
|---|---|
| 86 016 | `esp_wifi_init` answered **257** (`ESP_ERR_NO_MEM`): "STA enable failed!". The device had no network at all |
| 53 248 | the printer connected and then stopped after three messages. The room is carved out of the **biggest piece** of the chip (112 628 bytes at the start): the leftover was 59 380 bytes with this room and 63 476 with the room of 49 152, and the radio of the chip broke that leftover differently — 20 468 bytes in one piece instead of 42 996. The biggest piece of the chip then fell to 356–3 188 bytes, and the piece of 1536 bytes of the network could not be made |
| 49 152 | the printer connected and stayed connected: **19 readings a second for 84 seconds**, and the page came whole 8 times out of 8 |

The reserve of 51 200 is the wall: the room never takes so much that less
than that much of the biggest piece is left.

### The room always serves

There was a switch that said "the room does not serve while the page is being
prepared". The switch was **written and never read**, and the device said the
wrong thing while it served all the same:

```
[XTouch][TLS room] the room is not serving: the pieces go to the chip
```

The switch is gone. The room always serves, and the numbers say why:

| who | the bytes of the room that are out |
|---|---|
| the printer | 25 800 (62 pieces) |
| the browser of the page | 24 765–24 882 (65 pieces), and it gives them back when it is gone |
| the two of them together | 50 582 of 49 152 — the peak of the room is 32 599, because the two of them do not have their peak at the same time |

The pieces of the secure side of the page were measured in the memory of the
chip as well, and the memory of the chip went from 63 476 bytes in one piece
to 1396: **the room always serves**.

### The room's arithmetic is tried

The room once said that 43 972 bytes of it were out while the pieces that
were really out were a fraction of that: the room had lost the chain of its
pieces and the numbers it said were not true. The rules of the room are now
tried under the pressure of the arithmetic of a key
(`test/native/tls_room_test.cpp`): twenty thousand rounds of pieces of 68, 32,
64, 36, 21, 12 and 4 bytes, given back in a mixed order, and after every
round the number of the room and the sum of the chain of its pieces have to be
the same.

## The size of the records of TLS

The record of a connection of TLS is made of a buffer of
`content + 333` bytes (mbedTLS 2.28.7: the head of thirteen bytes, the room
of the overhead of the cipher of three hundred and twenty bytes, and the
content itself).

| the room of the record | the buffer |
|---|---|
| 8192 | 8525 bytes |
| 5120 (the inward room now) | 5453 bytes |
| 2048 (the outward room now) | 2381 bytes |
| the room of the handshake | 2264 bytes |

A connection of the printer is therefore 5453 + 2381 + 2264 = 10 098 bytes,
and the little pieces of the arithmetic of the key are about 15 700 more: the
printer's connection has **25 800 bytes** out of the room.

### The ask of the small pieces, and the two rules of it

The device asks the broker to cut its records in pieces
(`src/xtouch/tls_frag.cpp`). The ask has **two** rules, and both of them were
learned the hard way:

1. **the ask cannot be bigger than the smaller of the inward and the outward
   room.** `mbedtls_ssl_conf_max_frag_len()` refuses silently any ask that is
   bigger than `MBEDTLS_TLS_EXT_ADV_CONTENT_LEN` (`ssl_internal.h:204`, the
   smaller of the two). An ask of 4096 with an outward room of 2048 went on
   the wire **without the extension**, and the broker sent its records of
   9528 and 9530 bytes, and the room of 5453 bytes refused them with
   `-28928` (`MBEDTLS_ERR_SSL_BAD_INPUT_DATA`).
2. **the ask has to be bigger than the biggest message of the handshake of the
   other side.** The certificate of the broker of the printer is 1608 bytes.
   An ask of 1024 split that certificate in two records, and mbedTLS 2.28
   cannot read a handshake that is split over two records: the handshake died
   with `-28800` (`MBEDTLS_ERR_SSL_FEATURE_UNAVAILABLE`, "TLS handshake
   fragmentation not supported").

The ask is therefore **2048 bytes**. It goes on the wire as the **draft**
extension `0x0001` (mbedTLS 2.28 sends the extension of the draft, and not the
number `0x0017` of the RFC), and the broker **does not echo it**: the size of
the records of the broker follows the size of the message of the MQTT.

| the ask | the records of the broker |
|---|---|
| none | 9528 and 9530 bytes |
| 1024 | the handshake dies with -28800 |
| 2048 | 2048 and 2072 bytes |
| 4096 | 4096 and 4120 bytes |

The broker sends **one record per MQTT PUBLISH**, and the report of the printer
is one MQTT message of about 9500 bytes.

### What was proved innocent

The suspicion fell on the library of TLS, on the ask and on the way the core
of the chip reads. All three were proved innocent on the computer:

* the cache of the library is **byte for byte the release of 2.28.7** (the
  only file that differs is `bignum.c`, and the difference is the fix of the
  room of Montgomery). The record layer of 2.28.7 is a backport of the layer
  of 3.x, and it is the release itself;
* a computer that is built with the **same configuration** (IN 5120, OUT 2048)
  and that asks for 2048 receives every message of the broker;
* a computer that does what the core of the chip does — the probe of
  `mbedtls_ssl_read(ssl, NULL, 0)` before every reading — receives every
  message of the broker as well.

The real cause of the printer's silence was the **size of the room of the
chip** (53 248 instead of 49 152), and the reason why the size of the room
matters is the piece of 1536 bytes of the network.

## The page of the setup and the printer at the same time

The page of the setup holds the lock of the room of the chip for the whole
handshake of the browser, and the handshake takes about two seconds, and the
server flight waits for a piece of the network that cannot be made for up to
three seconds. The printer was not read during that time, and a printer that
is not read closes its window: the window of the device went down to 0, 16, 27
and 281 bytes, the broker stopped sending, and the printer was silent for as
long as the page was there.

There are **two** locks now (`src/xtouch/client_lock.cpp`):

| the lock | what it keeps | who wants it |
|---|---|---|
| the lock of the **room of the chip** | the memory of the chip: two handshakes of TLS at the same time do not fit in it | the connection of the printer, the questions to the internet, the browser of the page |
| the lock of the **connection to the printer** | the connection itself: two tasks that drive a connection of TLS at the same time break it in ways that nobody can explain | the task of the user interface (which reads the messages of the printer) and the task of the try (which makes the connection) |

The reading of the messages of the printer wants the second lock and **not**
the first: the reading of a message does not want the room of the chip, and it
must go on while the page holds the room. (The page of the setup puts the
printer on hold for the whole visit of a browser, and that is a different
thing, told in [The page that would not open after the printer
connected](#the-page-that-would-not-open-after-the-printer-connected).)

## The page that would not open after the printer connected

The page of the setup opened the **first** time and not after. The measure is
in the log of the device:

```
   9.3 | the browser: 16784 of 49152 bytes out ... the chip has 56620 bytes free, 7924 in one piece
  13.2 | ---- CONNECTED ----
  13.2 | the printer: 20536 of 49152 bytes out ... the chip has 48024 bytes free, 2292 in one piece
  24.0 | The secure connection was not made in time
  34.6 | The secure connection was not made in time
  50.4 | start_ssl_client: -1
```

The first browser came **before** the printer connected, and the chip had 7924
bytes in one piece: the handshake of the browser was made in good time. The
printer connected at 13.2 s, and the biggest piece of the memory of the chip
fell to **2292 bytes** — and it did not come back. Every browser after that
waited ten seconds and was sent away, and the printer itself could not make the
connection again (`start_ssl_client: -1`, forever).

### The room of the chip was not the problem

The pieces of the browser and of the printer both fit in the room of the chip:
the two of them together were **38104 of 49152 bytes, 0 refused**. The room
served every piece of TLS. The problem is the **memory of the chip** and not
the room: an open connection of the printer keeps the pieces of the network and
of the socket, and the biggest piece of the memory of the chip falls below what
the handshake of the browser needs. The handshake of the browser wants a piece
of the memory of the chip that the room does not serve, and 2292 bytes is too
small for it. The measure of the memory of the chip is the number that matters,
and not the number of the room.

### The fix: one connection of TLS at a time

The portal therefore puts the printer **on hold for the whole visit** of a
browser: the connection of the printer is closed, the memory of the chip that it
kept is free, and the handshake of the browser is made in the memory that is
free. The printer is made again when the browser is gone, so that only **one**
connection of TLS lives in the memory of the chip at a time.

This is the hold of the printer (`xtouch_client_lock_hold_printer`) that the
questions to the internet already use; the portal of the page of the setup uses
it too now (`src/xtouch/provisioning.cpp`, in the task of the portal). The hold
is counted, so a question that is already asking does not fight the browser for
the printer. The hold is made while the room of the chip is held, and that is
safe: the rule of the device is that the room of the chip is taken **before**
the lock of the connection everywhere (`src/xtouch/mqtt.h`), so the two of them
are never waited for in the wrong order, and the hold cannot meet the try at
the printer in a knot.

### The measure after the fix

The browser that came **while the printer was connected** was put on hold at the
moment it came ("The connection with the printer is put on hold"), and the page
was served in **4.2 s** with the answer of **27239 bytes** — and not the ten
seconds of the wait that ended in nothing. The printer was made again when the
browser was gone.

## The two teardowns of the same connection

The device died with

```
CORRUPT HEAP: Bad head at 0x3fff38f8. Expected 0xabba1234 got 0x3ffe4364
```

and the log showed the teardown of the connection **twice**, with the two
`free` of the library of TLS **after** the two traces of the teardown. Two
teardowns of the same `mbedtls_ssl_context` free the two buffers of the
records twice, and the TLSF of the chip says that the piece is not a piece.

The two teardowns were not the same task: the core of the chip calls `stop()`
of its own when a reading fails, and it does it **inside** the reading. The
answer is a lock of its own for every connection
(`src/xtouch/secure_client.h`): a recursive mutex of FreeRTOS around
`connect()`, `stop()`, `available()` and `write()`. It is recursive because
the core of the chip calls our `stop()` from inside our `available()`.

## The message of the MQTT and the buffer that holds it

The report of the printer is one MQTT message of about 9500 bytes, and the
library of the MQTT keeps it in a buffer that grows. The buffer was kept in
**sixteen bits**, and the sum of the size of the buffer and of half of itself
went over them: the buffer was then made **smaller** while the message was
still being written, and the message was written past the end of it. The
device stopped with `Guru Meditation Error: Core 1 panic'ed (LoadStoreError)`.

The length and the size are kept in the whole numbers of the machine now
(`src/xtouch/autogrowstream.cpp`), the buffer grows by half until it is 65 535
bytes, and a message that does not fit in that is **thrown away** instead of
being read in half.

## The stacks of the tasks

| the task | the stack | why |
|---|---|---|
| the page of the setup | 12 288 (static) | the handshake of TLS and the writing of the page: the mark of the stack was 1 500 bytes free after the page |
| the try of the printer | 8 192 | the old stack of 5 120 overflowed in the middle of the handshake of the printer: the panic was in `mbedtls_sha256_update_ret` |
| the question of BambuBuddy | 12 288 | the answer of the status is nearly four kilobytes and is parsed in that stack |
| the test of a section | 8 192 | the question to the instance and its answer |
| the objects of the plate | 8 192 | the list of the objects and the answer of the instance |

## The certificate of the user is read back

The device has been seen with a certificate of the user in the folder and a
certificate of the user that **cannot be read**: the folder of the device says
that the file is there, and the file cannot be opened. The device said "the
device has a certificate of the user" and went on without checking the
printer.

The file is read back after it is written, and the answer of the device is the
answer of the file (`src/xtouch/certificate.cpp`): a file that was written and
that cannot be read is not a certificate, and a file that cannot be written is
cut away and written again. The device that has a certificate of the user and
that cannot read it says so in the log and in the page of the setup.

## The device never talks to a thing without checking its certificate

A connection that is not checked is a connection that anybody may read and
anybody may write to. The device has secrets to say (the key of BambuBuddy,
the commands of the user) and it has things to show (the state of the printer),
and none of them may go over a connection that is not checked.

The rule is in `src/xtouch/certificate_policy.hpp`:

```c
#if defined(XTOUCH_ALLOW_UNCHECKED_TLS)
#define XTOUCH_UNCHECKED_TLS_IS_ALLOWED 1
#else
#define XTOUCH_UNCHECKED_TLS_IS_ALLOWED 0
#endif
```

The firmware that ships never asks for the try without a certificate: the
order of the certificates has **no last try** in it, a certificate that is
missing takes the certificate of the connection away
(`client.setCACert(NULL)`, and not `setInsecure()`), and the device says why:

* the printer: "THE CERTIFICATE WAS REFUSED — THE PRINTER DID NOT TAKE IT.
  SCAN THE CODE TO GIVE IT.";
* the instance: the page of the setup says that the device does not talk to the
  printer until it has a certificate it trusts, and it offers the field where
  the certificate of the user is given.

The switch is for the **bench of the test** (`tools/host/broker_bench.py`),
which talks to a printer of the test whose certificate is not known. It is
never set in `platformio.ini`.

The rule is tried on the host: `test/native/certificate_policy_test.cpp` says
that the order of the certificates of the firmware that ships has **no try
without a certificate**, and that the build of the bench has one.

## The report of the printer that came in halves

The device was connected to the broker, the broker answered, and the report of
the printer never arrived whole. The log said:

```
deserializeJson failed: IncompleteInput(2014 bytes)
```

The report of the printer is one MQTT PUBLISH of about 9500 bytes. The broker
sent it in **one record of 2048 bytes** and cut the rest away: the payload
that arrived was 2014 bytes and the JSON of the printer was not finished.

The cause was the ask of the size of the records (`src/xtouch/tls_frag.cpp`) and
the size of the buffer of the MQTT (`src/xtouch/mqtt.h`, `setBufferSize(2048)`).
The ask of 2048 makes the broker cut the **publish** at 2048 bytes instead of
splitting it into pieces that the other side can read one after the other: the
broker of the printer does not fragment, it truncates.

Measured on the device: with the ask of 2048 the stream of the message stopped
at 2014 bytes. Measured on the computer against the same broker
(`tools/host/broker_bench.py`): the records of the handshake of the broker are
`[(22,65),(22,1604),(22,300),(22,4),(22,186),(20,1),(22,40)]`, and the
certificate of the broker arrives whole (1604 bytes) when no ask is
advertised.

**The ask is gone.** The device does not ask the broker to cut its records any
more, and the room of the inward records is 10 240 bytes, so that the whole
report of the printer fits in one record.

| the room of the inward records | the report of the printer |
|---|---|
| 5120 | refused: the record is bigger than the room (-28928) |
| 10 240 | the whole report arrives (the room holds 36040 bytes with the printer) |

## The two rules of the size of a record

1. **The room of the inward records has to be bigger than the biggest message
   of the other side.** mbedTLS 2.28.7 reads a record of TLS in one piece:
   `ssl_msg.c:3762` refuses a record that is bigger than
   `MBEDTLS_SSL_IN_CONTENT_LEN` with `MBEDTLS_ERR_SSL_INVALID_RECORD`. A
   report of the printer of 9533 bytes needs a room of about 9536 bytes.
2. **The shape of the room of the records may not be changed at run time.**
   `MBEDTLS_SSL_VARIABLE_BUFFER_LENGTH` changes the shape of
   `mbedtls_ssl_context`, and the framework of the chip comes with libraries
   that were built without it: every part of the program has to agree on the
   shape of the context. The same is true of `MBEDTLS_AES_ALT`: the room of the
   random number of the chip holds the room of the cipher **by value**, and the
   size of it decides the size of the whole context (2200 bytes with the cipher
   of the hardware, 2440 with the cipher of the program). The framework wipes
   the context with a `memset` of its own size, and our times out were wiped
   with it.

The room of the records is therefore fixed in
`include/mbedtls/esp_config.h` (MAX and IN 14 336, OUT 1 024 — the report
grew with the material of the printer, and the sizes are told below), and the
buffers of the records are `content + 333` bytes each.

## The report that grew: a second AMS unit

The printer was given a second AMS unit, and the report of the printer grew
with it: from about nine and a half kilobytes (one unit) to **12 586–12 591
bytes** (two units; 21 records were measured, the biggest one 12 591). The
broker sends the report in ONE record of TLS, and the library of the chip
refuses a record that is bigger than the inward length. The inward length was
10 240, and **every** report was refused:

```
[XTouch][TLS] the record of the connection with the printer was refused on the
socket 49: -28 928 (SSL - Bad input parameters to function); ... the type of
the record is 23, its length is 12589, and 5 of 0 bytes were read
```

The connection died on every report, and the printer came and went every
sixteen seconds: connect, one refused report, quiet, the connection is made
again, and the refusal again. The status never arrived, the filaments of the
second unit were never read, and the log said nothing about the material.

The report grew again after that, as the material was filled in: **13 761 to
13 763 bytes** (the records of the measure on the day of the full trays). The
inward length of 13 312 — chosen for the report of 12 591 — was too small for
it, and every report was refused again with the same `-28 928`:

```
[XTouch][TLS] the record of the connection with the printer was refused on the
socket 49: -28 928 (SSL - Bad input parameters to function); ... the type of
the record is 23, its length is 13763, and 5 of 0 bytes were read
```

The measure on the device, with the inward length of 14 336: the report of
two AMS units is read whole — the number of the AMS units changed on the
screen of the log, and nothing was refused and nothing grew.

### The new sizes

The inward length is **14 336** and the outward length is **1 024**
(`include/mbedtls/esp_config.h`; the archive that is built again with
`tools/mbedtls/build.sh` takes the same numbers, because the build puts the
folder of this configuration in front of the one of the framework):

| the length | the buffer | why |
|---|---|---|
| inward 14 336 | 14 672 | the report of the printer as it stands (13 763) with 573 bytes to spare |
| outward 1 024 | 1 360 | the biggest thing the device sends whole is the handshake of the page of the setup: the ServerHello, the certificate of the page (ECDSA P-256, 341 bytes in DER), the ServerKeyExchange and the ServerHelloDone — about 600 bytes together. 512 was measured not to be enough for it |

The page of the setup is written in pieces of 2 048 bytes, and the library
splits a bigger write into records of the outward length by itself: the
smaller outward length costs a record and nothing else.

### The four walls behind the new sizes

The new lengths were measured on the device, and each of them hit a wall
that the old lengths never reached. The rule behind all four is the one this
whole document is about: **a big room is taken while the memory of the chip is
still in one piece, or it is taken from the room of the chip — a big room
asked for at run time is a room that is not given.**

1. **The cap of the room** (`XTOUCH_TLS_ROOM_PIECE`, `src/xtouch/tls_room.cpp`).
   The room serves the pieces of the library up to a cap, and the bigger
   pieces go to the memory of the chip. The cap was the old inward buffer and
   a little more (10 752 = 10 573 + 179). The new inward buffer is 14 669
   bytes: bigger than the cap, so it went to the memory of the chip — at the
   very moment the radio is up and the memory is in pieces. The connection of
   the printer died at its first try with `-32 512`
   (`MBEDTLS_ERR_SSL_ALLOC_FAILED`, "Memory allocation failed") and never
   came. The cap follows the buffer: it is **14 848** now (14 669 + the same
   179 bytes of margin), and the comment in the file says that it follows the
   configuration. The measure of the device with the cap at 14 848: nothing
   is refused and nothing goes to the memory of the chip (0 and 0 at every
   connection).
2. **The buffer of the message** (`BUFFER_START`, `src/xtouch/autogrowstream.cpp`).
   The report of the printer is read into a buffer that starts at 12 288
   bytes and grows by half when a message is bigger. The report of two AMS
   units is **12 591 bytes** and then **13 763**: the buffer had to grow, and
   the growth is a `realloc` at run time, from a memory of the chip whose
   biggest piece is 2 292 bytes. The growth fails, the message is marked as
   too big and it is thrown away: the status never arrives even when the
   record fits. The buffer starts at **14 336** bytes now — the report as it
   stands fits from the start with 573 bytes to spare, and the growth stays
   what it always was: a last resort. Sixteen kilobytes was tried and is more
   than the report needs; the smaller start leaves the memory of the chip to
   the stack of the task (wall 4). A printer of three AMS units (about fifteen
   and a half kilobytes) does not fit, and that is the wall above.
3. **The reader of the message** (`XTOUCH_MQTT_DOCUMENT_ROOM`,
   `src/xtouch/mqtt.h`). The filter of the reader keeps the **whole** of the
   AMS, and the AMS grows with the material of the printer. The document was
   8 192 bytes and it doubles at run time when a message does not fit — the
   doubled document is asked for from a memory of the chip that is in pieces,
   and it does not find its room. The measure of the device says the room of
   **8 192** bytes holds the filtered document of two AMS units: the raw
   report is 13 763, the filter keeps the keys the device reads, and the
   filtered document is read whole — no error and no growing, and the number
   of the AMS units changed on the screen of the log. The document that grew
   is the record of TLS, and not the document of the reader: the room of the
   reader stays at 8 192, made once at the start of the device while the
   memory of the chip is in one piece, as the document was always meant to
   be. A printer of three AMS units (a filtered document above 8 192) needs
   this room to be re-thought, and that is a work of its own.
4. **The stack of the task of the try** (`src/xtouch/mqtt.h`). The bigger
   buffer and the bigger reader take kilobytes more of the memory of the chip
   at the start of the device, and after the radio is up and the page of the
   setup is made the biggest piece of the memory of the chip fell to **6 900
   bytes** (the measure of the chip: 51 920 free and 6 900 in one piece). The
   stack of the task is eight kilobytes in one piece: it did not fit, the
   task "could not be made", and the printer was never reached again — the
   device came up with a page and no printer at all.

   **The first answer was wrong, and the device proved it.** The task was
   made **early**, in the prepare of the MQTT, while the memory of the chip
   is still in one piece. Two holes showed the way:

   - A warm restart (`rst:0xc`, SW_CPU_RESET — the restart after a stop, or
     the restart that the page of the setup asks for) did not read the file
     of the configuration before the prepare: the coldboot check reads it
     **only when the device was given power**. The printer was "not known",
     the early task was skipped in silence, and the task of the setup failed
     exactly as before.
   - And the fatal one: **a task that stands before the radio breaks the
     start of the radio.** With the early task, every boot died at
     `begin(): set config failed!` (WiFiSTA.cpp), fell back to its own
     network, and the memory of the chip ran dry (152 bytes left) — the
     device stopped and started itself again, in a loop. Four boots with the
     early task: the radio refused every time. Every boot without it: the
     radio connected. Why a waiting task standing before the radio breaks
     the start of the radio was not found; the measurement is the law.

   **The answer that stands:** the task is made in the setup of the MQTT and
   nowhere else — after the radio is up, as it always was. The stack of eight
   kilobytes fits in what is left because the two rooms of wall 2 and wall 3
   are **sized as a budget**: 14 336 + 8 192 bytes at the prepare, and the
   stack of eight kilobytes finds its room at the setup of the MQTT (the
   measure of the device: the task was made, and the printer was reached).
   Every byte of those rooms is a byte the stack does not have later, which
   is why they are not bigger.

   The same measure showed a **hole that was there before**: when the radio
   fails and the device opens its own network, the memory of the chip runs
   dry in the second (44 820 bytes free and then 152, measured) and the
   device stops. That is a fault of its own, in the path of the own network,
   and it is in the backlog (B33).

### Why the room still holds

The buffers are pieces of the room of 49 152 bytes. The measure of the chip
with the new buffers: the connection of the printer holds **23 608 bytes, its
peak is 30 472, and nothing is refused** (0 refused and 0 to the memory of
the chip at every connection of the measure). The page of the setup holds
about 17 808 bytes and does not let them go once it is made (the measure with
the old buffers was 16 784 held and 23 456 at the peak, and the bigger
inward buffer adds 1 024 to each). The worst moment at the same time — the
page of the setup held and the printer at its handshake peak — is about
**48 280 of 49 152**, and the room holds it. The two connections never make
their handshake at the same time: the printer is put on hold while a browser
is on the page of the setup (see [The page that would not open after the
printer connected](#the-page-that-would-not-open-after-the-printer-connected)).

### The wall above

The wall above 14 336 is the room, and not the report: a printer of three AMS
units (a report of about fifteen and a half kilobytes, the measure says one
unit adds about three kilobytes) needs the room to be re-thought — the
inward length, the cap of the room, the buffer of the message and the
document of the reader grow together, and the worst moment of the room grows
with them. The measure on the device tells when the wall is reached: the
refused record comes back with the same `-28 928`, or the buffer of the
message says the growth failed.

## The pieces of the room that were not in their place

The room of the pieces of TLS (`src/xtouch/tls_room.hpp`) hands out the pieces
of the memory of the chip to the library of TLS. A piece of memory has to be
**in place**: the chip reads the memory by the word, and a piece that begins
in the middle of a word makes the chip stop with an error of the bus.

The room cut a piece at `bytes + 8` without rounding the size of the piece up
to a whole word. The check of the chain of the instance (RSA of 4096 bits) then
died with `-16` (`MBEDTLS_ERR_MPI_ALLOC_FAILED`), and the device said that the
certificate of the instance was not trusted (`-9984`, with the flag
`00000008`, `BADCERT_NOT_TRUSTED`): the arithmetic of the big numbers had no
memory to work in.

The size of the piece is now rounded up to a whole word
(`wanted = ((bytes + 7u) / 8u) * 8u`), and the check of the chain of the
instance gives back **0**.

## The device that stopped itself and started itself again

The device came back every twelve or thirteen seconds, and the page of the
setup was not there any more. The log said:

```
[XTouch][Panic] the device stopped in abort
rst:0xc (SW_CPU_RESET)
```

The device prints the trace of the stop now (`src/xtouch/panic.cpp`, with the
name of the task and the mark of its stack), and the trace said:

```
provision → xtouch_objects_read_the_plate → xtouch_objects_fetch →
xtouch_printer_id → xtouch_http_bambuddy_get → xtouch_http_ask →
xtouch_internet_ask → xtouch_internet_open → new XtouchSecureClient() →
WiFiClientSecure::WiFiClientSecure() → operator new → std::bad_alloc →
std::terminate → abort()
```

The `new (std::nothrow)` was an illusion: the **father** throws, not the
child. The room of the context of the client of the chip is 2200 bytes, and the
memory of the chip had 2612 bytes free with the biggest piece of them at 1588
bytes: the piece did not fit.

The client of the internet was made **late** — when the page of the setup asks
the instance for the objects of the plate — and the warm-up of the boot was
skipped when the status does not come from the instance. The first answer was
to make the clients of the program **global objects**, the way the client of
the printer is: they are built before `main()`, while the memory of the chip is
still in one piece.

**That was wrong, and it was measured.** Three more clients of the chip are
6600 bytes of the heap and 832 bytes of the static memory of the program, and
the memory of the chip is cut in pieces by the exact size of the static
memory: the biggest piece that holds a byte fell to **308 bytes**. The page of
the setup could not be written any more ("the page could not be written" after
the eight seconds of `XTOUCH_PROVISION_TIMEOUT`), and the name of the server
could not be asked for.

The lesson: **the static memory of the program decides how the heap of the
chip is cut in pieces.** A change of 24 bytes was enough to bring the biggest
piece of the memory that holds a byte down to **zero**. The build that ships
has `_bss_end` at `0x3ffdb060`, and that number is part of the program.

The clients stay late and small, and the allocator of the program is a net
(`src/xtouch/room_allocator.cpp`): the `new` of the program that does not find
a piece takes it from the room of TLS, and a `new` that finds nothing at all
gives back a piece of nothing instead of stopping the device. Every late
client is made inside a `try`.

## The name of the server

The device asks the network for the name of the server with the **callback** of
lwIP (`dns_gethostbyname`) and waits up to twenty seconds for the answer
(`XTOUCH_DNS_WAIT_MS`). The blocking form of the call is not in the lwIP of
this build (2.1.3 with `MEM_LIBC_MALLOC 1`), and the device said that the
certificate of the server was refused when the name was never asked for.

The device says the two things apart now ("the name %s was not asked for: the
network says %d" and "the name %s was not answered by the network"), and an
address that is written as a number is used as it is.

## The browser that waits

The server of the page of the setup is **not blocking**: the core of the chip
opens the socket with `fcntl(O_NONBLOCK)` and `lwip_accept` gives back the
error 11 (`EAGAIN`) when no browser is waiting. The page of the setup says
"The portal waits" every ten seconds while it is alone.

Two waits stand between the browser and the page:

* the **reading of the plate** is made in the task of the page of the setup, and
  it takes up to thirty seconds (the question to the instance of BambuBuddy with
  a chain of RSA of 4096 bits);
* the **lock of the room of the chip** is held by the try of the printer while
  its handshake goes on (nineteen seconds in one run), and the browser waits
  for the lock.

In one run the browser was accepted at 35.3 seconds and the handshake of the
browser began at 53.6 seconds: the browser of the user waited for the printer.

## The count of the room that did not match the chain

At the moment of the failure the room said "43277 of 49152 bytes out, 77
pieces" and the chain of the pieces said 35471: the count was 7806 bytes too
high. Every other report of the room agrees with its chain (17663/17663,
36040/36040). The reason is **not known**.

## The quiet connection is not killed

The device was thought to throw away the connection of the printer every time
it asked it whether there was something to read. The suspicion came from the
core of the chip: `NetworkClientSecure::available()` calls `stop()` when the
reading of the library of TLS goes wrong.

The core of the chip (2.0.17) does **not** do that. `available()` goes to
`data_to_read()`, which asks the library of TLS for a reading of **no** bytes
(`mbedtls_ssl_read(&ssl_ctx, NULL, 0)`), and the answer that means "not yet"
(`MBEDTLS_ERR_SSL_WANT_READ` and `MBEDTLS_ERR_SSL_WANT_WRITE`) is **left out
of the path of the error**. The connection is not stopped, and the quiet
connection of the printer stays open.

The suspicion was wrong, and it was written down so that nobody spends a day
on it again.

## The room that ran out of pieces

The reading of the plate holds the connection of the printer (its room is given
back) and makes the connection of the instance. At the height of the two
together the room said:

```
the room: 47933 of 49152 bytes out, 77 pieces, the peak 47933, 11 refused
```

The **eleven refused pieces** were the little pieces of the arithmetic of the
key of four thousand and ninety-six bits (about 2080 bytes each): the room
could not give them, and they went to the memory of the chip — which was in
pieces by then. The chain of the certificates could not be made, and the
device said that the certificate of the instance was not trusted
(`-9984`, with the flag `00000008`).

Three things made it work, and all three are measured on the device:

1. **The pieces of the room are in their place.** A piece that begins in the
   middle of a word makes the chip stop with an error of the bus; the size of
   the piece is rounded up to a whole word now.
2. **The browser of the page does not hold a room of its own from the start.**
   The context of the browser is made when a browser asks for the page and is
   given back when the browser is gone. Before the change the context of the
   browser was made at the start of the program, and the room was already
   17 663 bytes out before the printer came.
3. **The connection of the internet is closed after a question that does not
   need it.** The reading of the plate asks the instance of BambuBuddy, and the
   connection is given back when the status of the printer does not come from
   that instance (`src/xtouch/http.hpp`).

After the three changes the reading of the plate says:

```
[XTouch][Objects] 3 objects on the plate
```

with **0 refused** in the room.

**Where the buffers of the records come from.** `mbedtls_ssl_setup()` asks for
the two buffers of the records with `mbedtls_calloc`, and the room of the
program is the one that answers
(`mbedtls_platform_set_calloc_free`). The size of the buffers does **not**
change the shape of `mbedtls_ssl_context`: the shape is decided by the
configuration and not by the size of the room. That is why
`MBEDTLS_SSL_VARIABLE_BUFFER_LENGTH` stays forbidden even though it would
make the room of the inward records smaller.

## The broker that says nothing

The device is connected to the broker and the broker answers, and the broker
never sends a status. The topic of the device and the certificate of the
broker do not belong to the same printer:

| the device | the broker |
|---|---|
| the serial of the printer: `01P00A380200138` | the certificate: `CN=01P00A391800001` |
| the topic it listens to: `device/01P00A380200138/report` | the topic it publishes to: the one of its own serial |

The device is set up with the serial of the **virtual** printer of BambuBuddy
and the broker of the bench is a different one. The firmware cannot fix that:
the topic of the status is the topic of the printer, and a broker that
publishes to another topic is a broker that is silent for this device.

The connection itself is good: the answer of the broker is `20 02 00 00`, and
the certificate of the printer is checked against the certificate of the user
before the connection is made.



