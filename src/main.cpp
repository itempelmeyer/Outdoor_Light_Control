#include <Arduino.h>

#include "rx_receiver.h"
#include "web_server.h"
#include "tx_transmitter.h"
#include "mqtt_client.h"
#include "version.h"

void handleSerialDiagnostics()
{
    if (!Serial.available())
    {
        return;
    }

    char command = Serial.read();

    switch (command)
    {
        case '1':
            TxTransmitter::sendCircuit1On();
            break;

        case '0':
            TxTransmitter::sendCircuit1Off();
            break;
    }
}

void setup()
{
    Serial.begin(115200);
    delay(1000);

    Serial.println();
    Serial.println(
        "============================"
    );
    Serial.println(
        FIRMWARE_NAME
    );
    Serial.print("Version: ");
    Serial.println(FIRMWARE_VERSION);
    Serial.println(
        "============================"
    );
    Serial.println();

    RxReceiver::begin();
    TxTransmitter::begin();
    WebServerApp::begin();
    MqttClient::begin();
}

void loop()
{
    WebServerApp::process();
    RxReceiver::process();
    MqttClient::process();
    handleSerialDiagnostics();

}
