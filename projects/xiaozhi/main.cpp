// SPDX-License-Identifier: MIT
// Entry point for Waveshare ESP32-S3-Touch-LCD-3.49 (V2 PCB) Xiaozhi port.
#include "eh_agent.h"

extern "C" void xiaozhi_main();

extern "C" void app_main()
{
    ESP_ERROR_CHECK(eh_agent_start());
    xiaozhi_main();
}
