// SPDX-License-Identifier: MIT
#include "weather_parse.h"
#include "cJSON.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void copy_str(char *dst, size_t dst_sz, const char *src)
{
    if (!dst || dst_sz == 0) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    snprintf(dst, dst_sz, "%s", src);
}

static int day_of_week(int y, int m, int d)
{
    /* Sakamoto's algorithm: 0=Sun, 1=Mon, ..., 6=Sat */
    static const int t[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    if (m < 3) y -= 1;
    return (y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7;
}

static void iso_date_to_weekday(const char *iso, char out[4])
{
    static const char *names[7] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
    int y = 0, m = 0, d = 0;
    if (iso && sscanf(iso, "%d-%d-%d", &y, &m, &d) == 3 && m >= 1 && m <= 12 && d >= 1 && d <= 31) {
        int wd = day_of_week(y, m, d);
        if (wd >= 0 && wd < 7) {
            memcpy(out, names[wd], 4);
            return;
        }
    }
    memcpy(out, "---", 4);
}

static void extract_hhmm(const char *iso, char out[8])
{
    if (!iso) {
        copy_str(out, 8, "--:--");
        return;
    }
    const char *t = strchr(iso, 'T');
    if (t && strlen(t + 1) >= 5) {
        memcpy(out, t + 1, 5);
        out[5] = '\0';
    } else {
        copy_str(out, 8, "--:--");
    }
}

bool weather_parse_ip_api(const char *json, weather_state_t *st)
{
    if (!json || !st) return false;
    cJSON *root = cJSON_Parse(json);
    if (!root) return false;

    cJSON *status = cJSON_GetObjectItemCaseSensitive(root, "status");
    cJSON *lat = cJSON_GetObjectItemCaseSensitive(root, "lat");
    cJSON *lon = cJSON_GetObjectItemCaseSensitive(root, "lon");
    if (!cJSON_IsString(status) || strcmp(status->valuestring, "success") != 0 ||
        !cJSON_IsNumber(lat) || !cJSON_IsNumber(lon)) {
        cJSON_Delete(root);
        return false;
    }

    cJSON *city = cJSON_GetObjectItemCaseSensitive(root, "city");
    cJSON *region = cJSON_GetObjectItemCaseSensitive(root, "regionName");
    cJSON *country = cJSON_GetObjectItemCaseSensitive(root, "countryCode");
    cJSON *offset = cJSON_GetObjectItemCaseSensitive(root, "offset");

    copy_str(st->city, sizeof(st->city),
             (cJSON_IsString(city) && city->valuestring[0]) ? city->valuestring : "Unknown City");
    copy_str(st->region, sizeof(st->region),
             cJSON_IsString(region) ? region->valuestring : "");
    copy_str(st->country, sizeof(st->country),
             cJSON_IsString(country) ? country->valuestring : "");
    st->lat = lat->valuedouble;
    st->lon = lon->valuedouble;
    if (cJSON_IsNumber(offset)) {
        st->utc_offset_sec = (int32_t)offset->valuedouble;
    }
    st->has_location = true;

    cJSON_Delete(root);
    return true;
}

bool weather_parse_ipwhois(const char *json, weather_state_t *st)
{
    if (!json || !st) return false;
    cJSON *root = cJSON_Parse(json);
    if (!root) return false;

    cJSON *success = cJSON_GetObjectItemCaseSensitive(root, "success");
    cJSON *lat = cJSON_GetObjectItemCaseSensitive(root, "latitude");
    cJSON *lon = cJSON_GetObjectItemCaseSensitive(root, "longitude");
    if (!cJSON_IsTrue(success) || !cJSON_IsNumber(lat) || !cJSON_IsNumber(lon)) {
        cJSON_Delete(root);
        return false;
    }

    cJSON *city = cJSON_GetObjectItemCaseSensitive(root, "city");
    cJSON *region = cJSON_GetObjectItemCaseSensitive(root, "region");
    cJSON *country = cJSON_GetObjectItemCaseSensitive(root, "country_code");
    cJSON *tz = cJSON_GetObjectItemCaseSensitive(root, "timezone");

    copy_str(st->city, sizeof(st->city),
             (cJSON_IsString(city) && city->valuestring[0]) ? city->valuestring : "Unknown City");
    copy_str(st->region, sizeof(st->region),
             cJSON_IsString(region) ? region->valuestring : "");
    copy_str(st->country, sizeof(st->country),
             cJSON_IsString(country) ? country->valuestring : "");
    st->lat = lat->valuedouble;
    st->lon = lon->valuedouble;
    if (cJSON_IsObject(tz)) {
        cJSON *offset = cJSON_GetObjectItemCaseSensitive(tz, "offset");
        if (cJSON_IsNumber(offset)) {
            st->utc_offset_sec = (int32_t)offset->valuedouble;
        }
    }
    st->has_location = true;

    cJSON_Delete(root);
    return true;
}

bool weather_parse_geojs(const char *json, weather_state_t *st)
{
    if (!json || !st) return false;
    cJSON *root = cJSON_Parse(json);
    if (!root) return false;

    cJSON *lat = cJSON_GetObjectItemCaseSensitive(root, "latitude");
    cJSON *lon = cJSON_GetObjectItemCaseSensitive(root, "longitude");
    if (!cJSON_IsString(lat) || !cJSON_IsString(lon)) {
        cJSON_Delete(root);
        return false;
    }

    double lat_v = strtod(lat->valuestring, NULL);
    double lon_v = strtod(lon->valuestring, NULL);
    cJSON *city = cJSON_GetObjectItemCaseSensitive(root, "city");
    cJSON *region = cJSON_GetObjectItemCaseSensitive(root, "region");
    cJSON *country = cJSON_GetObjectItemCaseSensitive(root, "country_code");

    copy_str(st->city, sizeof(st->city),
             (cJSON_IsString(city) && city->valuestring[0]) ? city->valuestring : "Unknown City");
    copy_str(st->region, sizeof(st->region),
             cJSON_IsString(region) ? region->valuestring : "");
    copy_str(st->country, sizeof(st->country),
             cJSON_IsString(country) ? country->valuestring : "");
    st->lat = lat_v;
    st->lon = lon_v;
    st->has_location = true;

    cJSON_Delete(root);
    return true;
}

bool weather_parse_open_meteo(const char *json, weather_state_t *st)
{
    if (!json || !st) return false;
    cJSON *root = cJSON_Parse(json);
    if (!root) return false;

    cJSON *current = cJSON_GetObjectItemCaseSensitive(root, "current");
    if (!cJSON_IsObject(current)) {
        cJSON_Delete(root);
        return false;
    }

    cJSON *utc_off = cJSON_GetObjectItemCaseSensitive(root, "utc_offset_seconds");
    if (cJSON_IsNumber(utc_off)) {
        st->utc_offset_sec = (int32_t)utc_off->valuedouble;
    }

    cJSON *temp = cJSON_GetObjectItemCaseSensitive(current, "temperature_2m");
    cJSON *feels = cJSON_GetObjectItemCaseSensitive(current, "apparent_temperature");
    cJSON *hum = cJSON_GetObjectItemCaseSensitive(current, "relative_humidity_2m");
    cJSON *wind = cJSON_GetObjectItemCaseSensitive(current, "wind_speed_10m");
    cJSON *press = cJSON_GetObjectItemCaseSensitive(current, "surface_pressure");
    cJSON *code = cJSON_GetObjectItemCaseSensitive(current, "weather_code");
    cJSON *is_day = cJSON_GetObjectItemCaseSensitive(current, "is_day");
    cJSON *cur_time = cJSON_GetObjectItemCaseSensitive(current, "time");

    if (!cJSON_IsNumber(temp) || !cJSON_IsNumber(code)) {
        cJSON_Delete(root);
        return false;
    }

    st->temp_c = (float)temp->valuedouble;
    st->feels_like_c = cJSON_IsNumber(feels) ? (float)feels->valuedouble : st->temp_c;
    st->humidity = cJSON_IsNumber(hum) ? (int)hum->valuedouble : 0;
    st->wind_kmh = cJSON_IsNumber(wind) ? (float)wind->valuedouble : 0.0f;
    st->pressure_hpa = cJSON_IsNumber(press) ? (int)(press->valuedouble + 0.5) : 1013;
    st->wmo_code = (int)code->valuedouble;
    st->is_day = cJSON_IsNumber(is_day) ? (is_day->valuedouble != 0.0) : true;

    /* Extract current hour index from current.time ("YYYY-MM-DDTHH:MM") for hourly slicing */
    char cur_hour_prefix[14] = {0};
    if (cJSON_IsString(cur_time) && strlen(cur_time->valuestring) >= 13) {
        memcpy(cur_hour_prefix, cur_time->valuestring, 13);
        cur_hour_prefix[13] = '\0';
        /* Also bootstrap local time if SNTP has not synced yet */
        if (!st->has_time) {
            int y = 0, mo = 0, d = 0, hh = 0, mm = 0;
            if (sscanf(cur_time->valuestring, "%d-%d-%dT%d:%d", &y, &mo, &d, &hh, &mm) == 5) {
                st->local_hour = (uint8_t)hh;
                st->local_min = (uint8_t)mm;
                st->local_sec = 0;
                st->local_day = (uint8_t)d;
                st->local_month = (uint8_t)mo;
                st->local_wday = (uint8_t)day_of_week(y, mo, d);
                st->has_time = true;
            }
        }
    }

    /* Parse daily forecast (today + next 3 days) */
    cJSON *daily = cJSON_GetObjectItemCaseSensitive(root, "daily");
    st->daily_count = 0;
    if (cJSON_IsObject(daily)) {
        cJSON *d_time = cJSON_GetObjectItemCaseSensitive(daily, "time");
        cJSON *d_code = cJSON_GetObjectItemCaseSensitive(daily, "weather_code");
        cJSON *d_max = cJSON_GetObjectItemCaseSensitive(daily, "temperature_2m_max");
        cJSON *d_min = cJSON_GetObjectItemCaseSensitive(daily, "temperature_2m_min");
        cJSON *d_uv = cJSON_GetObjectItemCaseSensitive(daily, "uv_index_max");
        cJSON *d_rise = cJSON_GetObjectItemCaseSensitive(daily, "sunrise");
        cJSON *d_set = cJSON_GetObjectItemCaseSensitive(daily, "sunset");

        int n = cJSON_IsArray(d_time) ? cJSON_GetArraySize(d_time) : 0;
        if (n > 4) n = 4;
        for (int i = 0; i < n; i++) {
            cJSON *t_item = cJSON_GetArrayItem(d_time, i);
            cJSON *c_item = cJSON_IsArray(d_code) ? cJSON_GetArrayItem(d_code, i) : NULL;
            cJSON *hi_item = cJSON_IsArray(d_max) ? cJSON_GetArrayItem(d_max, i) : NULL;
            cJSON *lo_item = cJSON_IsArray(d_min) ? cJSON_GetArrayItem(d_min, i) : NULL;
            cJSON *uv_item = cJSON_IsArray(d_uv) ? cJSON_GetArrayItem(d_uv, i) : NULL;

            iso_date_to_weekday(cJSON_IsString(t_item) ? t_item->valuestring : NULL,
                                st->daily[i].weekday);
            st->daily[i].wmo_code = cJSON_IsNumber(c_item) ? (int)c_item->valuedouble : 0;
            st->daily[i].temp_max_c = cJSON_IsNumber(hi_item) ? (float)hi_item->valuedouble : st->temp_c;
            st->daily[i].temp_min_c = cJSON_IsNumber(lo_item) ? (float)lo_item->valuedouble : st->temp_c;
            st->daily[i].uv_max = cJSON_IsNumber(uv_item) ? (float)uv_item->valuedouble : 0.0f;
            st->daily_count++;
        }
        if (st->daily_count > 0) {
            st->today_high_c = st->daily[0].temp_max_c;
            st->today_low_c = st->daily[0].temp_min_c;
            st->uv_index = st->daily[0].uv_max;
        }
        if (cJSON_IsArray(d_rise) && cJSON_GetArraySize(d_rise) > 0) {
            cJSON *r0 = cJSON_GetArrayItem(d_rise, 0);
            extract_hhmm(cJSON_IsString(r0) ? r0->valuestring : NULL, st->sunrise);
        }
        if (cJSON_IsArray(d_set) && cJSON_GetArraySize(d_set) > 0) {
            cJSON *s0 = cJSON_GetArrayItem(d_set, 0);
            extract_hhmm(cJSON_IsString(s0) ? s0->valuestring : NULL, st->sunset);
        }
    }

    /* Parse hourly forecast: pick next 6 hours starting after current hour */
    cJSON *hourly = cJSON_GetObjectItemCaseSensitive(root, "hourly");
    st->hourly_count = 0;
    if (cJSON_IsObject(hourly)) {
        cJSON *h_time = cJSON_GetObjectItemCaseSensitive(hourly, "time");
        cJSON *h_temp = cJSON_GetObjectItemCaseSensitive(hourly, "temperature_2m");
        cJSON *h_code = cJSON_GetObjectItemCaseSensitive(hourly, "weather_code");
        cJSON *h_pop = cJSON_GetObjectItemCaseSensitive(hourly, "precipitation_probability");

        int total = cJSON_IsArray(h_time) ? cJSON_GetArraySize(h_time) : 0;
        int start_idx = 0;
        if (cur_hour_prefix[0]) {
            for (int i = 0; i < total; i++) {
                cJSON *ti = cJSON_GetArrayItem(h_time, i);
                if (cJSON_IsString(ti) && strncmp(ti->valuestring, cur_hour_prefix, 13) == 0) {
                    start_idx = i + 1;
                    break;
                }
            }
        }
        for (int i = start_idx; i < total && st->hourly_count < 6; i++) {
            cJSON *ti = cJSON_GetArrayItem(h_time, i);
            cJSON *tp = cJSON_IsArray(h_temp) ? cJSON_GetArrayItem(h_temp, i) : NULL;
            cJSON *wc = cJSON_IsArray(h_code) ? cJSON_GetArrayItem(h_code, i) : NULL;
            cJSON *pp = cJSON_IsArray(h_pop) ? cJSON_GetArrayItem(h_pop, i) : NULL;

            int hh = 0;
            if (cJSON_IsString(ti)) {
                const char *t_sep = strchr(ti->valuestring, 'T');
                if (t_sep) hh = atoi(t_sep + 1);
            }
            weather_hourly_t *slot = &st->hourly[st->hourly_count++];
            slot->hour = (uint8_t)(hh % 24);
            slot->temp_c = cJSON_IsNumber(tp) ? (float)tp->valuedouble : st->temp_c;
            slot->wmo_code = cJSON_IsNumber(wc) ? (int)wc->valuedouble : 0;
            slot->precip_prob = cJSON_IsNumber(pp) ? (uint8_t)pp->valuedouble : 0;
        }
    }

    st->has_weather = true;
    st->net_state = WEATHER_NET_READY;
    st->last_update_age_min = 0;

    cJSON_Delete(root);
    return true;
}

const char *weather_wmo_label(int code)
{
    switch (code) {
    case 0:  return "Clear Sky";
    case 1:  return "Mostly Clear";
    case 2:  return "Partly Cloudy";
    case 3:  return "Overcast";
    case 45:
    case 48: return "Foggy";
    case 51:
    case 53:
    case 55: return "Drizzle";
    case 56:
    case 57: return "Freezing Drizzle";
    case 61: return "Light Rain";
    case 63: return "Rain";
    case 65: return "Heavy Rain";
    case 66:
    case 67: return "Freezing Rain";
    case 71: return "Light Snow";
    case 73: return "Snow";
    case 75: return "Heavy Snow";
    case 77: return "Snow Grains";
    case 80:
    case 81: return "Rain Showers";
    case 82: return "Heavy Showers";
    case 85:
    case 86: return "Snow Showers";
    case 95: return "Thunderstorm";
    case 96:
    case 99: return "Storm & Hail";
    default: return "Cloudy";
    }
}

weather_category_t weather_wmo_category(int code)
{
    if (code == 0 || code == 1) return WEATHER_CAT_CLEAR;
    if (code == 2) return WEATHER_CAT_PARTLY_CLOUDY;
    if (code == 3) return WEATHER_CAT_CLOUDY;
    if (code == 45 || code == 48) return WEATHER_CAT_FOG;
    if (code >= 51 && code <= 57) return WEATHER_CAT_DRIZZLE;
    if ((code >= 61 && code <= 67) || (code >= 80 && code <= 82)) return WEATHER_CAT_RAIN;
    if ((code >= 71 && code <= 77) || (code >= 85 && code <= 86)) return WEATHER_CAT_SNOW;
    if (code >= 95) return WEATHER_CAT_STORM;
    return WEATHER_CAT_CLOUDY;
}
