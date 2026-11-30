// SPDX-License-Identifier: MIT
#include "eh_agent.h"

extern "C" void waveshare_349_v2_factory_main(void);

extern "C" void app_main(void)
{
    ESP_ERROR_CHECK(eh_agent_start());
    ESP_ERROR_CHECK(eh_manage_wifi());
    waveshare_349_v2_factory_main();
}
