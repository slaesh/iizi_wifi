#ifndef __IIZI_DEVICE_INFO_H__
#define __IIZI_DEVICE_INFO_H__

#include <stdint.h>

typedef struct {
  const char *key;
  const char *label;
  const char *value;             // static string, or NULL if getter is set
  const char *(*getter)(void);   // optional dynamic value callback
} t_iizi_device_info;

void iizi_wifi_mng_set_version(const char *version);
void iizi_wifi_mng_set_device_info(const t_iizi_device_info *infos,
                                   uint16_t n_infos);

#endif  // __IIZI_DEVICE_INFO_H__
