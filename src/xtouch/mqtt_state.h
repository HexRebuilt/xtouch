#ifndef _XLCD_MQTT_STATE
#define _XLCD_MQTT_STATE

// What the device knows about the connection with the printer.
//
// The page of the setup asks the device what it knows about the printer, and
// the device must say the truth. A page that says that everything is well
// while the screen of the device shows nothing is worse than no page at all.
//
// The answers are the ones of the MQTT:
//    0  the printer took the device
//    1  the printer does not speak the language of MQTT
//    2  the name of the device is taken: another program is talking
//    3  the printer is not ready to talk
//    4  the access code is not the right one
//    5  the printer does not know the device
//   -1  the device is not talking to the printer
//   -2  the door of the printer did not open
//   -3  the connection with the printer was lost
//   -4  the printer did not answer in time

// True when the device is talking to the printer right now.
extern volatile bool xtouchMqttTalking;

// True when the connection with the printer is put on hold for a question to
// the internet. The device is not talking to the printer while the question
// is made, and it starts again right after: that is not a failure.
extern volatile bool xtouchMqttOnHold;

// The last answer of the printer to the wish of the device to talk to it.
extern volatile int xtouchMqttAnswer;

// The address of the printer that the device is talking to.
//
// A test about another printer cannot say anything about the connection of
// the device.
extern const char *xtouchMqttPrinterHost;

// True when the device is talking to the broker of the messages.
extern volatile bool xtouchDatasourceTalking;

// The last answer of the broker of the messages.
extern volatile int xtouchDatasourceAnswer;

// The words of an answer, in the language of a person.
//
// The thing that is talked to is named in the words: the words of the
// printer are about the printer, and the words of the broker are about the
// broker. A page that says "the device is not talking to the broker: the
// door of the printer did not open" says two things at once, and the second
// one is about the wrong thing.
//
// The door of the thing and the secure connection with the thing are two
// different things as well: a door that opens and a connection that does not
// open are two different problems, and the page has to say which one it is.
const char *xtouch_mqtt_printer_words(int answer);
const char *xtouch_mqtt_broker_words(int answer);

#endif
