#include <stdio.h>
#include <string.h>

#include "bsp_wifi.h"
#include "eh_agent_ext.h"
#include "esp_netif.h"

bool bsp_wifi_scan(wifi_ap_record_t *records, uint16_t *count, uint16_t capacity)
{
    eh_ap_t results[20];
    int scanned = eh_wifi_scan(results, capacity < 20 ? capacity : 20, 5000);
    *count = scanned > 0 ? scanned : 0;
    for (uint16_t i = 0; i < *count; i++) {
        strlcpy((char *)records[i].ssid, results[i].ssid, sizeof(records[i].ssid));
        records[i].rssi = results[i].rssi;
    }
    return scanned >= 0;
}

void bsp_wifi_get_ip(char *ip)
{
    esp_netif_ip_info_t info = {0};
    esp_netif_t *station = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    if (station) {
        esp_netif_get_ip_info(station, &info);
    }
    snprintf(ip, 16, IPSTR, IP2STR(&info.ip));
}
