#include "eh_agent.h"
#include "esp_err.h"

extern "C" void waveshare_phone_main(void);

extern "C" void app_main(void)
{
    ESP_ERROR_CHECK(eh_agent_start());
    ESP_ERROR_CHECK(eh_manage_wifi());
    waveshare_phone_main();
}
