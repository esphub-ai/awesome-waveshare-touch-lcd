// SPDX-License-Identifier: MIT
#include "eh_agent.h"
#include "example_chip_info.h"

void app_main(void)
{
    ESP_ERROR_CHECK(eh_agent_start());
    ESP_ERROR_CHECK(eh_manage_wifi());
    example_chip_info("Waveshare ESP32-C6-Touch-LCD-1.47");
}
