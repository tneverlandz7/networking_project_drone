#pragma once

bool start_network(const char *ssid, const char *passphrase, const char *broker_uri,
                   const char *ntp_server);
bool start_mqtt(const char *broker_uri);
bool clock_is_synced();
bool mqtt_ready();
bool publish_telemetry(const char *payload, int length);
