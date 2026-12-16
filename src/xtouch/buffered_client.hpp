#ifndef _XLCD_BUFFERED_CLIENT
#define _XLCD_BUFFERED_CLIENT

// A connection that keeps what it reads.
//
// The client of the core reads one byte at a time and says "there is nothing
// here" when the network is a moment late. The library of the MQTT takes a
// byte of -1 for the end of the message: the bytes that are left in the
// connection are read as the beginning of the next message, and the messages
// and the answers get out of step with each other.
//
// The report of the printer is big: eight kilobytes and more when it comes
// through a bridge of BambuBuddy. It arrives in pieces, and the device has to
// wait for the pieces instead of throwing the message away.
//
// This connection reads the pieces in one go and keeps them, so a message
// that comes in pieces is read as one message.
//
// The connection underneath is the one of the chip: this one only keeps the
// bytes and waits for them.

#include <Arduino.h>
#include <Client.h>

#include "debug.h"
#include "outgoing_buffer.hpp"
#include "tls_room.hpp"

class XtouchBufferedClient : public Client
{
public:
    // How long a read waits for the bytes that are asked for.
    //
    // The wait is shorter than the time of the library of the MQTT, so the
    // library is the one that gives up: the connection is then closed and
    // made again, instead of going on with a message that is half read.
    static const uint32_t READ_WAIT = 5000;

    // The room of the pieces that are kept.
    //
    // The room does not have to hold a whole message: the library of the
    // MQTT takes the message a piece at a time. The room only has to be big
    // enough that the connection is not asked for one byte at a time.
    static const size_t BUFFER_SIZE = 512;

    explicit XtouchBufferedClient(Client &client) : _client(client)
    {
        _length = 0;
        _position = 0;
    }

    int connect(IPAddress ip, uint16_t port) override
    {
        return _client.connect(ip, port);
    }

    int connect(const char *host, uint16_t port) override
    {
        return _client.connect(host, port);
    }

    // True when the last reading gave up in the middle of a message.
    //
    // A message that is half read is not a message, and the bytes of it that
    // are already there must not be read as the beginning of the next one.
    // The library of the MQTT gives up on a message whose pieces do not come
    // and says nothing about it: the connection says here that it happened,
    // and the caller throws the half-read message away.
    bool readGaveUp() const
    {
        return xtouchReadGaveUp;
    }

    // Says that the half-read message has been thrown away.
    void clearReadGaveUp()
    {
        xtouchReadGaveUp = false;
    }

    size_t write(uint8_t byte) override
    {
        return write(&byte, 1);
    }

    size_t write(const uint8_t *buffer, size_t size) override
    {
        // The bytes are kept here and go out in one piece.
        //
        // The library of MQTT writes a packet in three pieces: the head, the
        // length, and the rest. Every piece is a write of its own, and every
        // write is a record of TLS of its own. The bridge of BambuBuddy that
        // stands in the place of the printer reads one record and wants a
        // whole packet of MQTT in it: when the packet comes in pieces, the
        // bridge closes the connection.
        //
        // The bytes therefore wait here, and they go out when the library
        // asks whether there is something to read. The library always asks
        // right after it has written a packet, and it never asks in the
        // middle of the writing of a packet.
#ifdef XTOUCH_TLS_ROOM_TRACE
        {
            char what[96];
            snprintf(what, sizeof(what), "the library of MQTT writes %u bytes: %02x %02x %02x %02x",
                     (unsigned)size,
                     size > 0 ? buffer[0] : 0,
                     size > 1 ? buffer[1] : 0,
                     size > 2 ? buffer[2] : 0,
                     size > 3 ? buffer[3] : 0);

            xtouch_tls_room_say(what);
        }
#endif

        return XtouchOutgoingWrite(_outgoing, _client, buffer, size);
    }

    // The number of bytes that are ready to be read.
    //
    // The pieces are taken from the connection underneath and kept, so the
    // bytes that are already there are not asked for twice.
    //
    // When there is nothing to read, the task waits for a moment. The
    // library of the MQTT asks again and again, and it does not wait
    // between the questions: a task that asks without waiting takes the
    // room of the chip away from the task that watches the time, and the
    // chip stops the device when it has been waiting for too long.
    int available() override
    {
        // What waits to go out goes out now.
        //
        // The library of MQTT asks whether there is something to read right
        // after it has written a packet, and that is the moment the packet
        // goes out, in one piece.
        flushOutgoing();

        if (_length > _position)
        {
            return (int)(_length - _position);
        }

        int ready = _client.available();

        if (ready < 0)
        {
            // The connection underneath is gone.
            return -1;
        }

        if (ready == 0)
        {
            // Nothing to read: the task gives the room of the chip back for
            // a moment, so the task that watches the time gets its turn.
            delay(1);

#ifdef XTOUCH_PROVISION_TRACE
            {
                // The hunt of a printer that stops talking: the length of the
                // quiet is said, so a quiet that is long is seen.
                static uint32_t quietSince = 0;

                if (quietSince == 0)
                {
                    quietSince = millis();
                }
                else if ((int32_t)(millis() - quietSince) > 1000)
                {
                    ConsoleError.printf("[TRACE] the printer says nothing for %u ms\n",
                                        (unsigned)(millis() - quietSince));
                    quietSince = millis();
                }
            }
#endif

            return 0;
        }

        int got = _client.read(_buffer, BUFFER_SIZE);

        if (got < 0)
        {
            // The connection said that there were bytes and then said that
            // there were none: the network of the user was a moment late.
            //
            // The client of the core asks the connection how much there is to
            // read, and then asks it again when it reads. When the answer of
            // the second question is "nothing", the read says -1, and the
            // library of the MQTT takes that -1 for a byte of the message.
            // The message then goes out of step with the answers and the
            // broker closes the connection.
            //
            // So a read that says -1 when there was something to read is not
            // an error: it is a moment where the bytes are not there yet. The
            // connection is asked again, and the answer of zero is given
            // back to the library, which asks again.
            if (!_client.connected())
            {
                // The connection is really gone.
                return -1;
            }

            delay(1);

            return 0;
        }

        if (got == 0)
        {
            return 0;
        }

        _length = (size_t)got;
        _position = 0;

#ifdef XTOUCH_PROVISION_TRACE
        {
            static uint32_t counted = 0;
            static uint32_t lastPrint = 0;
            static uint32_t pieces = 0;

            counted += (uint32_t)got;
            pieces++;

            if (lastPrint == 0)
            {
                lastPrint = millis();
            }
            else if ((int32_t)(millis() - lastPrint) > 1000)
            {
                ConsoleError.printf("[TRACE] the traffic of the printer: %u bytes in %u pieces in %u ms\n",
                                    counted, pieces, (unsigned)(millis() - lastPrint));
                counted = 0;
                pieces = 0;
                lastPrint = millis();
            }
        }
#endif

#ifdef XTOUCH_TLS_ROOM_TRACE
        {
            char what[96];
            snprintf(what, sizeof(what), "the printer says %u bytes: %02x %02x %02x %02x",
                     (unsigned)got,
                     got > 0 ? _buffer[0] : 0,
                     got > 1 ? _buffer[1] : 0,
                     got > 2 ? _buffer[2] : 0,
                     got > 3 ? _buffer[3] : 0);

            xtouch_tls_room_say(what);
        }
#endif

        return (int)_length;
    }

    int read() override
    {
        uint8_t byte = 0;
        int got = read(&byte, 1);

        return got < 0 ? got : (int)byte;
    }

    // Reads the bytes that are asked for.
    //
    // The read waits for the bytes when the network is a moment late: a read
    // that gives up in the middle of a message leaves the message half read,
    // and the library of the MQTT reads the rest of it as the beginning of
    // the next message.
    int read(uint8_t *buffer, size_t size) override
    {
        if (buffer == NULL || size == 0)
        {
            return 0;
        }

        uint32_t start = millis();

        while (_length <= _position)
        {
            int ready = available();

            if (ready < 0)
            {
                return -1;
            }

            if (ready > 0)
            {
                break;
            }

            if ((int32_t)(millis() - start) >= (int32_t)READ_WAIT)
            {
                // The connection is quiet for too long. The library of the
                // MQTT gives up on the message, and the connection is closed
                // and made again.
                //
                // The message is half read, and the bytes of it that came are
                // not a message: the caller is told, so that the bytes are
                // thrown away instead of being read as the beginning of the
                // next message.
                xtouchReadGaveUp = true;

#ifdef XTOUCH_PROVISION_TRACE
                ConsoleError.printf("[TRACE] the read of the printer gave up after %u ms, "
                                    "%d bytes are kept, the position is %u\n",
                                    (unsigned)(millis() - start), (int)_length, (unsigned)_position);
#endif
                return -1;
            }

            delay(1);
        }

        size_t take = _length - _position;

        if (take > size)
        {
            take = size;
        }

        memcpy(buffer, _buffer + _position, take);
        _position += take;

        if (_position >= _length)
        {
            _length = 0;
            _position = 0;
        }

        return (int)take;
    }

    int peek() override
    {
        if (_length <= _position && available() <= 0)
        {
            return -1;
        }

        return (int)_buffer[_position];
    }

    void flush() override
    {
        // The pieces that are half read are thrown away, and the bytes that
        // wait to go out go out now.
        //
        // A piece of a message that was half read is not a message, and the
        // device must not read it as the beginning of the next one.
        flushOutgoing();

        _length = 0;
        _position = 0;
    }

    void stop() override
    {
        _length = 0;
        _position = 0;

        // The connection is gone: a message that was half read is not a
        // message any more, and the bytes of it must not be read as the
        // beginning of the next one.
        xtouchReadGaveUp = true;

        // The bytes that wait to go out are thrown away with the connection:
        // they were meant for a connection that is not there any more.
        _outgoing.clear();

        _client.stop();
    }

    uint8_t connected() override
    {
        // What waits to go out goes out now.
        //
        // The library of MQTT asks whether the connection is there before it
        // asks whether there is something to read, and a packet that is
        // written while the library is asking is a packet that waits for
        // nothing.
        flushOutgoing();

        return _client.connected();
    }

    operator bool() override
    {
        return _client ? true : false;
    }

protected:
    // Sends the bytes that wait, in one piece.
    //
    // The bytes go out through the connection underneath, and they go out in
    // one write: one write is one record of TLS, and one record of TLS holds
    // one whole packet of MQTT.
    void flushOutgoing()
    {
#ifdef XTOUCH_DEBUG_NET
        if (_outgoing.length() > 0)
        {
            ConsoleError.printf("[TRACE][NET] the connection writes %d bytes in one piece\n",
                                (int)_outgoing.length());
        }
#endif

        XtouchOutgoingFlush(_outgoing, _client);
    }

    Client &_client;
    uint8_t _buffer[BUFFER_SIZE];
    size_t _length;
    size_t _position;

    // True when the last reading gave up in the middle of a message.
    bool xtouchReadGaveUp = false;

    // The bytes that wait to go out.
    XtouchOutgoingBuffer _outgoing;
};

#endif
