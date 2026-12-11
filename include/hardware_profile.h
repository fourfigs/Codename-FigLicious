#pragma once

#if defined(FIGLICIOUS_LITTLE_PIG) && defined(FIGLICIOUS_BIG_PIG)
#error "Select exactly one PIG-licious hardware profile"
#elif defined(FIGLICIOUS_LITTLE_PIG)
constexpr bool kLittlePigHardware = true;
constexpr char kHardwareEdition[] = "LittlePig";
constexpr char kDeviceLabel[] = "Little Pig";
constexpr char kPreferencesNamespace[] = "little-pig";
constexpr char kWebPreferencesNamespace[] = "little-web";
constexpr char kHistoryPreferencesNamespace[] = "little-hist";
constexpr char kSetupSsidPrefix[] = "LittlePig";
constexpr char kWebUsername[] = "LittlePig";
constexpr char kHostPrefix[] = "little-pig-";
#else
constexpr bool kLittlePigHardware = false;
constexpr char kHardwareEdition[] = "BigPig";
constexpr char kDeviceLabel[] = "Big Pig";
constexpr char kPreferencesNamespace[] = "wardriver";
constexpr char kWebPreferencesNamespace[] = "pig-web";
constexpr char kHistoryPreferencesNamespace[] = "pig-history";
constexpr char kSetupSsidPrefix[] = "BigPig";
constexpr char kWebUsername[] = "BigPig";
constexpr char kHostPrefix[] = "big-pig-";
#endif

constexpr char kSetupPassword[] = "Figlicious-Setup";
