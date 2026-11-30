// SPDX-License-Identifier: MIT
#include "eh_agent.h"
#include "example_gpio.h"

void app_main(void)
{
    ESP_ERROR_CHECK(eh_agent_start());
    ESP_ERROR_CHECK(eh_manage_wifi());
    example_blink(GPIO_NUM_42, 1);
}
