// What the device knows about the connection with the printer.
//
// See mqtt_state.h for the story of the answers.

#include "mqtt_state.h"

volatile bool xtouchMqttTalking = false;
volatile bool xtouchMqttOnHold = false;

// The answer of the printer starts at "the device has not reached the
// printer yet".
//
// The answer 0 is the answer of a printer that took the device. A device that
// has not tried yet must not say that the printer took it: the page of the
// setup says what the device knows, and a device that knows nothing says
// nothing.
volatile int xtouchMqttAnswer = -1;
const char *xtouchMqttPrinterHost = "";
volatile bool xtouchDatasourceTalking = false;
volatile int xtouchDatasourceAnswer = -1;

// The words of an answer of the printer, in the language of a person.
//
// The answer -2 is the answer of a connection that did not open: the door of
// the printer may well be open, and the page of the setup says so in another
// line. The secure connection is the thing that did not open, and the words
// say that.
const char *xtouch_mqtt_printer_words(int answer)
{
    switch (answer)
    {
    case 0:
        return "the printer took the device";

    case 1:
        return "the printer does not speak the language of MQTT";

    case 2:
        return "another program is talking to the printer";

    case 3:
        return "the printer is not ready to talk";

    case 4:
        return "the access code is not the right one";

    case 5:
        return "the printer does not know the device";

    case -1:
        return "the device has not reached the printer yet";

    case -2:
        return "the secure connection with the printer did not open";

    case -3:
        return "the connection with the printer was lost";

    case -4:
        return "the printer did not answer in time";

    default:
        return "the printer said no";
    }
}

// The words of an answer of the broker of the messages.
//
// The words are the words of the printer, with the broker in them: the
// broker answers the same way and it is not the printer that is talking.
const char *xtouch_mqtt_broker_words(int answer)
{
    switch (answer)
    {
    case 0:
        return "the broker took the device";

    case 1:
        return "the broker does not speak the language of MQTT";

    case 2:
        return "another program is talking to the broker";

    case 3:
        return "the broker is not ready to talk";

    case 4:
        return "the name or the password of the broker is not the right one";

    case 5:
        return "the broker does not know the device";

    case -1:
        return "the device has not reached the broker yet";

    case -2:
        return "the secure connection with the broker did not open";

    case -3:
        return "the connection with the broker was lost";

    case -4:
        return "the broker did not answer in time";

    default:
        return "the broker said no";
    }
}
