#include "mqtt_client.h"

#include "config.h"
#include "rf_state.h"
#include "secrets.h"
#include "tx_transmitter.h"
#include "version.h"

#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <PubSubClient.h>
#include <time.h>

namespace
{
    WiFiClient wifiClient;
    PubSubClient mqttClient(wifiClient);

    uint32_t lastReconnectAttemptMs = 0;
    uint32_t lastDiagnosticsPublishMs = 0;
    bool mqttClientReady = false;

    constexpr char MQTT_CLIENT_ID[] =
        "outdoor-light-control";

    constexpr uint16_t MQTT_BUFFER_SIZE = 768;

    constexpr char TOPIC_STATUS[] =
        "outdoor-light-control/status";

    constexpr char TOPIC_DIAGNOSTICS[] =
        "outdoor-light-control/diagnostics";

    constexpr char TOPIC_C1_SET[] =
        "outdoor-light-control/circuit1/set";

    constexpr char TOPIC_C1_STATE[] =
        "outdoor-light-control/circuit1/state";

    constexpr uint32_t DIAGNOSTICS_PUBLISH_INTERVAL_MS =
        30000;


    bool publishDiscoveryConfig(
        const char *objectId,
        const char *name,
        const char *valueKey,
        const char *unit,
        const char *deviceClass,
        const char *stateClass
    )
    {
        String topic =
            Config::MQTT_DISCOVERY_PREFIX;
        topic += "/sensor/outdoor_light_control/";
        topic += objectId;
        topic += "/config";

        String config;
        config.reserve(512);
        config += "{\"name\":\"";
        config += name;
        config += "\",\"unique_id\":\"outdoor_light_control_";
        config += objectId;
        config += "\",\"state_topic\":\"";
        config += TOPIC_DIAGNOSTICS;
        config += "\",\"value_template\":\"{{ value_json.";
        config += valueKey;
        config += " }}\",\"availability_topic\":\"";
        config += TOPIC_STATUS;
        config += "\",\"payload_available\":\"online\",";
        config += "\"payload_not_available\":\"offline\"";

        if (unit != nullptr)
        {
            config += ",\"unit_of_measurement\":\"";
            config += unit;
            config += "\"";
        }

        if (deviceClass != nullptr)
        {
            config += ",\"device_class\":\"";
            config += deviceClass;
            config += "\"";
        }

        if (stateClass != nullptr)
        {
            config += ",\"state_class\":\"";
            config += stateClass;
            config += "\"";
        }

        config += ",\"device\":{\"identifiers\":[\"";
        config += MQTT_CLIENT_ID;
        config += "\"],\"name\":\"";
        config += FIRMWARE_NAME;
        config += "\",\"manufacturer\":\"DIY\",";
        config += "\"model\":\"ESP8266 NodeMCU + CC1101\",";
        config += "\"sw_version\":\"";
        config += FIRMWARE_VERSION;
        config += "\"}}";

        bool published =
            mqttClient.publish(
                topic.c_str(),
                config.c_str(),
                true
            );

        if (!published)
        {
            Serial.printf(
                "ERROR: Failed to publish MQTT discovery config: %s\n",
                topic.c_str()
            );
        }

        return published;
    }


    void publishDiscoveryConfigs()
    {
        publishDiscoveryConfig(
            "free_heap",
            "Free Heap",
            "free_heap_bytes",
            "B",
            "data_size",
            "measurement"
        );

        publishDiscoveryConfig(
            "cpu_frequency",
            "CPU Frequency",
            "cpu_frequency_mhz",
            "MHz",
            "frequency",
            "measurement"
        );

        publishDiscoveryConfig(
            "ipv4",
            "IPv4 Address",
            "ipv4",
            nullptr,
            nullptr,
            nullptr
        );

        publishDiscoveryConfig(
            "dns",
            "DNS Server",
            "dns",
            nullptr,
            nullptr,
            nullptr
        );

        publishDiscoveryConfig(
            "last_stats_update",
            "Last Stats Update",
            "last_updated",
            nullptr,
            "timestamp",
            nullptr
        );

        publishDiscoveryConfig(
            "device_dns_name",
            "Device DNS Name",
            "device_dns_name",
            nullptr,
            nullptr,
            nullptr
        );

        publishDiscoveryConfig(
            "uptime",
            "Uptime",
            "uptime_seconds",
            "s",
            "duration",
            "measurement"
        );

        publishDiscoveryConfig(
            "firmware_version",
            "Firmware Version",
            "firmware_version",
            nullptr,
            nullptr,
            nullptr
        );
    }


    String getLastUpdateTimestampUtc()
    {
        const time_t now = time(nullptr);

        if (now <= 1704067200)
        {
            return "";
        }

        struct tm utcTime;

        if (gmtime_r(&now, &utcTime) == nullptr)
        {
            return "";
        }

        char buffer[25];

        if (
            strftime(
                buffer,
                sizeof(buffer),
                "%Y-%m-%dT%H:%M:%SZ",
                &utcTime
            ) == 0
        )
        {
            return "";
        }

        return String(buffer);
    }


    void publishDiagnostics()
    {
        String payload;
        payload.reserve(320);
        payload += "{\"free_heap_bytes\":";
        payload += String(ESP.getFreeHeap());
        payload += ",\"cpu_frequency_mhz\":";
        payload += String(ESP.getCpuFreqMHz());
        payload += ",\"ipv4\":\"";
        payload += WiFi.localIP().toString();
        payload += "\",\"dns\":\"";
        payload += WiFi.dnsIP(0).toString();
        payload += "\",\"last_updated\":\"";
        payload += getLastUpdateTimestampUtc();
        payload += "\",\"device_dns_name\":\"";
        payload += Config::HOSTNAME;
        payload += ".local\",\"uptime_seconds\":";
        payload += String(millis() / 1000);
        payload += ",\"firmware_version\":\"";
        payload += FIRMWARE_VERSION;
        payload += "\"}";

        if (
            !mqttClient.publish(
                TOPIC_DIAGNOSTICS,
                payload.c_str(),
                true
            )
        )
        {
            Serial.println(
                "ERROR: Failed to publish MQTT controller diagnostics."
            );
        }

        lastDiagnosticsPublishMs = millis();
    }


    void publishCurrentState()
    {
        RfState::CircuitState state =
            RfState::getState(1);

        if (!state.known)
            return;

        mqttClient.publish(
            TOPIC_C1_STATE,
            state.isOn ? "ON" : "OFF",
            true
        );
    }


    void handleMessage(
        char *topic,
        byte *payload,
        unsigned int length
    )
    {
        String message;

        for (
            unsigned int i = 0;
            i < length;
            i++
        )
        {
            message +=
                static_cast<char>(
                    payload[i]
                );
        }

        message.trim();
        message.toUpperCase();

        Serial.printf(
            "MQTT RX  topic=%s  payload=%s\n",
            topic,
            message.c_str()
        );

        if (
            String(topic) ==
            TOPIC_C1_SET
        )
        {
            if (message == "ON")
            {
                TxTransmitter::sendCircuit1On();
            }
            else if (message == "OFF")
            {
                TxTransmitter::sendCircuit1Off();
            }
        }
    }


    bool connectMqtt()
    {
        Serial.printf(
            "Connecting to MQTT broker %s:%d...\n",
            Config::MQTT_BROKER_HOST,
            Config::MQTT_BROKER_PORT
        );

        bool connected =
            mqttClient.connect(
                MQTT_CLIENT_ID,
                MQTT_USERNAME,
                MQTT_PASSWORD,
                TOPIC_STATUS,
                0,
                true,
                "offline"
            );

        if (!connected)
        {
            Serial.printf(
                "MQTT connection failed. state=%d\n",
                mqttClient.state()
            );

            return false;
        }

        Serial.println(
            "MQTT connected successfully."
        );

        mqttClient.publish(
            TOPIC_STATUS,
            "online",
            true
        );

        publishDiscoveryConfigs();

        mqttClient.subscribe(
            TOPIC_C1_SET
        );

        Serial.printf(
            "MQTT subscribed: %s\n",
            TOPIC_C1_SET
        );

        publishCurrentState();
        publishDiagnostics();

        return true;
    }
}


namespace MqttClient
{
    void begin()
    {
        if (!mqttClient.setBufferSize(MQTT_BUFFER_SIZE))
        {
            Serial.println(
                "ERROR: Failed to allocate MQTT packet buffer."
            );
            return;
        }

        mqttClient.setServer(
            Config::MQTT_BROKER_HOST,
            Config::MQTT_BROKER_PORT
        );

        mqttClient.setCallback(
            handleMessage
        );

        mqttClientReady = true;
        connectMqtt();
    }


    void process()
    {
        if (!mqttClientReady)
        {
            return;
        }

        if (
            WiFi.status() != WL_CONNECTED
        )
        {
            return;
        }

        if (!mqttClient.connected())
        {
            if (
                millis() -
                lastReconnectAttemptMs >=
                5000
            )
            {
                lastReconnectAttemptMs =
                    millis();

                connectMqtt();
            }

            return;
        }

        mqttClient.loop();

        uint32_t nowMs = millis();

        if (
            nowMs - lastDiagnosticsPublishMs >=
            DIAGNOSTICS_PUBLISH_INTERVAL_MS
        )
        {
            publishDiagnostics();
        }
    }


    bool isConnected()
    {
        return mqttClient.connected();
    }


    void publishCircuitState(
        uint8_t circuit,
        bool isOn
    )
    {
        if (!mqttClient.connected())
            return;

        if (circuit != 1)
            return;

        mqttClient.publish(
            TOPIC_C1_STATE,
            isOn ? "ON" : "OFF",
            true
        );

        Serial.printf(
            "MQTT TX  topic=%s  payload=%s\n",
            TOPIC_C1_STATE,
            isOn ? "ON" : "OFF"
        );
    }
}
