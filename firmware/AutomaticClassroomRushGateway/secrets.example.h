#pragma once

#define WIFI_SSID     "YOUR_WIFI_NAME"
#define WIFI_PASSWORD "YOUR_WIFI_PASSWORD"

// Use a public HTTPS deployment URL. ESP32 cannot reach localhost on your computer.
#define API_BASE      "https://YOUR-PROJECT.vercel.app"
#define DEVICE_TOKEN  "YOUR_DEVICE_TOKEN"

// Paste the trusted root CA certificate for API_BASE in PEM format.
static const char ROOT_CA[] = R"PEM(
-----BEGIN CERTIFICATE-----
PASTE_ROOT_CA_HERE
-----END CERTIFICATE-----
)PEM";
