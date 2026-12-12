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

    size_t write(uint8_t byte) override
    {
        return _client.write(byte);
    }

    size_t write(const uint8_t *buffer, size_t size) override
    {
        // What goes out is said here.
        //
        // A message that goes out when nothing asked for it is the reason
        // why the broker closes the connection, and the only way to see it
        // is to say what goes out.
#ifdef XTOUCH_DEBUG_TLS
        if (buffer != NULL && size > 0)
        {
            size_t shown = size < 8 ? size : 8;
            char head[17];

            for (size_t i = 0; i < shown; i++)
            {
                snprintf(head + (i * 2), 3, "%02x", buffer[i]);
            }

            head[shown * 2] = '\0';

            ConsoleError.printf("[TRACE][TLS] the connection writes %d bytes, the first ones are %s\n",
                                (int)size, head);
        }
#endif
        return _client.write(buffer, size);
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
        _length = 0;
        _position = 0;
    }

    void stop() override
    {
        _length = 0;
        _position = 0;
        _client.stop();
    }

    uint8_t connected() override
    {
        return _client.connected();
    }

    operator bool() override
    {
        return _client ? true : false;
    }

protected:
    Client &_client;
    uint8_t _buffer[BUFFER_SIZE];
    size_t _length;
    size_t _position;
};

#endif
