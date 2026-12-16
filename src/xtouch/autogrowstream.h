#ifndef XtouchAutoGrowBufferStream_h
#define XtouchAutoGrowBufferStream_h

#include <Arduino.h>
#include <Stream.h>

// XtouchAutoGrowBufferStream class definition
//
// The buffer holds a message of the printer. The message is read piece by
// piece, so the buffer grows when the message is bigger than the room it
// has.
//
// The buffer never loses a piece of a message: when it cannot grow, the
// message is marked as too big and the caller throws it away. A message
// with a hole in it is worse than no message at all: it looks like a
// message and says something that is not true.
class XtouchAutoGrowBufferStream : public Stream
{
private:
   // The length of the message and the size of the buffer are kept in the
   // whole numbers of the machine.
   //
   // They were kept in sixteen bits, and a sum that went over them made the
   // buffer smaller than it was: the buffer was then made smaller while the
   // message was still being written, and the message was written past the
   // end of it. The device stopped with "LoadStoreError" when that happened.
   size_t _len;        // Current length of data in the buffer
   size_t buffer_size; // Size of the buffer
   char* _buffer;      // Buffer pointer
   bool _overflowed;   // True when a piece of the message did not fit

public:
   // Constructor
   XtouchAutoGrowBufferStream();

   // Destructor
   ~XtouchAutoGrowBufferStream();

   // Conversion operators
   operator const uint8_t *() const { return NULL; }
   operator const char *() const { return (const char*)NULL; }

   // Get the current length of data in the buffer
   const size_t current_length() const { return _len; }

   // Get the room the buffer has
   const size_t capacity() const { return buffer_size; }

   // True when a piece of the message did not fit in the buffer.
   //
   // The message is not whole then, so it must not be read.
   bool overflowed() const { return _overflowed; }

   // Stream-related methods
   bool listen() { return true; }
   void end() {}
   bool isListening() { return true; }
   int peek();

   // Stream virtual methods
   virtual size_t write(uint8_t byte);
   virtual int read();
   virtual int available();
   virtual void flush();

   // Get the buffer pointer
   const char* get_buffer() const { return _buffer; }
   bool includes(const char* target);

   // Get the buffer as a null-terminated string
   const char* get_string() {
     // Null terminate, when there is room for it.
     if (_len < buffer_size) {
       _buffer[_len] = '\0';
     }
     return _buffer;
   }

   using Print::write; // Allow write methods from the Print class
};

#endif
