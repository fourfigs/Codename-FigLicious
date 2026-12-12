#include <stdint.h>

// The installed C5 framework libraries reference these hooks but do not
// provide definitions. Zero keeps the normal packet lifetime and disables
// the optional low-rate mode.
extern "C" {
uint32_t g_offchan_packet_lifetime = 0;
int wifi_nvs_get_low_rate_enable() { return 0; }
}
