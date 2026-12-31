#ifndef __CUSTOM_PARAM_STORAGE_H__
#define __CUSTOM_PARAM_STORAGE_H__

#include <ArduinoJson.h>
#include <stdbool.h>
#include <stdint.h>

#include "../iizi_app_parameters.h"

uint16_t cps_custom_parameter_count();
void cps_init(t_iizi_app_parameter *params, const uint16_t n_custom_params,
              bool read_config = true);
bool cps_to_json_array(JsonArray json_array);
bool cps_save();
bool cps_read_from_array(const JsonArray &custom_params_key_values);
bool cps_read();
const char *iizi_get_parameter_value(const char *param_key);

#endif  // __CUSTOM_PARAM_STORAGE_H__
