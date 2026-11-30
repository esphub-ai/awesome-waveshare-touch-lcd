#include "eh_agent.h"
#include "esp_err.h"

void waveshare_factory_main(void);

void waveshare_start_network(void)
{
    ESP_ERROR_CHECK(eh_agent_start());
    ESP_ERROR_CHECK(eh_manage_wifi());
}

void app_main(void)
{
    waveshare_factory_main();
}
