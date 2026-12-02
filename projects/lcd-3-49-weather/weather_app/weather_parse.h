// SPDX-License-Identifier: MIT
#pragma once

#include "weather_model.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Parse http://ip-api.com/json/?fields=status,city,regionName,countryCode,lat,lon,offset */
bool weather_parse_ip_api(const char *json, weather_state_t *st);

/** Parse https://ipwho.is/ */
bool weather_parse_ipwhois(const char *json, weather_state_t *st);

/** Parse https://get.geojs.io/v1/ip/geo.json */
bool weather_parse_geojs(const char *json, weather_state_t *st);

/** Parse https://api.open-meteo.com/v1/forecast?... */
bool weather_parse_open_meteo(const char *json, weather_state_t *st);

/** Human-readable condition label for WMO weather code */
const char *weather_wmo_label(int code);

/** Icon / color palette category for WMO weather code */
weather_category_t weather_wmo_category(int code);

#ifdef __cplusplus
}
#endif
