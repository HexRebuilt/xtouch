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


