#include "autogrowstream.h"
#include <Arduino.h>

#define BUFFER_INCREMENTS 128

// The room the buffer has when it is made.
//
// A message of the printer is a few kilobytes, so the buffer is made big
// enough for the biggest of them in one go. The measure of the chip: a
// printer with one AMS unit sends a report of about nine and a half
// kilobytes; the second unit made it 12 591 bytes, and the material that
// was filled in after that made it **13 761 bytes** (the records of the
// measure: 13 761 to 13 763). The buffer is fourteen kilobytes and three
// hundred and thirty-six: the report of the printer as it stands, with five
// hundred and seventy-five bytes to spare. A third AMS unit (a report of
// about fifteen and a half kilobytes) does not fit, and the wall is the
// memory of the chip: see docs/TLS-MEMORY.md.
//
// The room is not made later, when the first big message comes: the memory
// of the chip is in pieces by then, and a buffer that has to grow leaves a
// hole behind every time it moves. A buffer that is made once, while the
// memory of the chip is still in one piece, takes its room and keeps it.
// The growth of the buffer is a last resort and not a way of life: on the
// memory of the chip that is in pieces, a buffer that has to grow does not
// find its room, and the message is thrown away. The buffer has to hold the
// biggest message from the start.
//
// The size is a budget, and not only the message: every byte of this buffer
// is a byte the stack of the task of the try does not have later, when the
// radio is up and the memory of the chip is in pieces (the stack of eight
// kilobytes must fit in what is left at the setup of the MQTT). The four
// kilobytes above the report of three units are what the budget leaves.
#define BUFFER_START 14336

// The biggest size the buffer may have.
//
// The message of the printer is about nine kilobytes, and the buffer starts
// with the room of it. The buffer grows when a message is bigger than that,
// and it stops growing here: a message that does not fit in sixty-five
// kilobytes is a message that the device cannot hold, and it is thrown away.
#define XTOUCH_STREAM_MAX_SIZE 65535

// Constructor for XtouchAutoGrowBufferStream
XtouchAutoGrowBufferStream::XtouchAutoGrowBufferStream()
{
    this->_len = 0;
    this->buffer_size = BUFFER_START;
    this->_overflowed = false;
    this->_buffer = (char*)malloc(this->buffer_size); // Allocate initial buffer

    if (this->_buffer == NULL)
    {
        this->buffer_size = 0;
    }
}

// Destructor for XtouchAutoGrowBufferStream
XtouchAutoGrowBufferStream::~XtouchAutoGrowBufferStream()
{
    free(this->_buffer); // Free dynamically allocated memory
    this->_buffer = NULL;
}

// Looks for a piece of text in the message.
//
// The message is not a string: it is not ended with a zero, so the search
// stops at the end of the message and does not read past it.
bool XtouchAutoGrowBufferStream::includes(const char *target)
{
    if (target == NULL || this->_buffer == NULL)
    {
        return false;
    }

    size_t targetLen = strlen(target);

    if (targetLen == 0 || targetLen > this->_len)
    {
        return false;
    }

    for (size_t i = 0; i + targetLen <= this->_len; i++)
    {
        if (memcmp(this->_buffer + i, target, targetLen) == 0)
        {
            return true;
        }
    }

    return false;
}

// Write a byte to the buffer
size_t XtouchAutoGrowBufferStream::write(uint8_t byte)
{
    if (this->_buffer == NULL)
    {
        this->_overflowed = true;
        return 0;
    }

    // Check if there is enough space in the buffer
    if (this->_len + 1 > this->buffer_size)
    {
        // The buffer grows by half of its size, so a big message does not
        // move the buffer once for every hundred bytes it holds.
        //
        // The arithmetic is made with the whole numbers of the machine: the
        // size of the buffer is kept in sixteen bits, and a sum that goes
        // over them would make the buffer smaller than it was.
        size_t wanted = this->buffer_size + this->buffer_size / 2;

        if (wanted > XTOUCH_STREAM_MAX_SIZE)
        {
            wanted = XTOUCH_STREAM_MAX_SIZE;
        }

        if (wanted <= this->buffer_size)
        {
            // The buffer is at its biggest and the message does not fit in
            // it. The message is marked as too big, and the caller throws it
            // away instead of reading a piece of it.
            //
            // The buffer is never made smaller here: a buffer that is made
            // smaller while the message is written is a message that is
            // written past the end of the buffer.
            this->_overflowed = true;

            return 0;
        }

        auto tmp = (char*)realloc(this->_buffer, wanted);

        // Check if the buffer growing operation was successful
        if (tmp == NULL)
        {
            // The message does not fit in the memory of the chip. The
            // message is marked as too big, so the caller throws it away
            // instead of reading a piece of it.
            this->_overflowed = true;
            return 0;
        }

        // Update the buffer pointer and size after successful growth
        this->_buffer = tmp;
        this->buffer_size = wanted;
    }
    // Write the byte to the buffer at the current position
    this->_buffer[this->_len] = byte;

    // Increment the buffer length to reflect the added byte
    this->_len++;

    // Return the number of bytes written (always 1 in this case)
    return 1;
}

// Flush the buffer, resetting its length and potentially shrinking it
void XtouchAutoGrowBufferStream::flush()
{
    this->_len = 0;
    this->_overflowed = false;

    // Shrink the buffer, when it is bigger than the room a small message
    // needs. The memory goes back to the chip: the printer needs it more
    // than the buffer does.
    if (this->_buffer != NULL && this->buffer_size > BUFFER_START)
    {
        auto tmp = (char*)realloc(this->_buffer, BUFFER_START);

        if (tmp != NULL)
        {
            this->_buffer = tmp;
            this->buffer_size = BUFFER_START;
        }
    }
}

// Dummy read method (not implemented)
int XtouchAutoGrowBufferStream::read()
{
    return 0;
}

// Dummy peek method (not implemented)
int XtouchAutoGrowBufferStream::peek()
{
    return 0;
}

// Dummy available method (always returns 1)
int XtouchAutoGrowBufferStream::available()
{
    return 1;
}
