// SPDX-License-Identifier: MIT
#include "eh_agent.h"
#include "weather_app.h"

void app_main(void)
{
    ESP_ERROR_CHECK(eh_agent_start());
    ESP_ERROR_CHECK(eh_manage_wifi());
    weather_app_start();
}
