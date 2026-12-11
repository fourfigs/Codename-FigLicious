#include <stdint.h>

// The repository-supplied C5 archive expects these hooks from its matching
// SDK patch set. Zero selects the driver's normal lifetime and disables the
// optional low-rate mode when the surrounding framework does not expose it.
extern "C" {
uint32_t g_offchan_packet_lifetime = 0;
int wifi_nvs_get_low_rate_enable() { return 0; }
}
