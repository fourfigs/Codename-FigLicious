#pragma once

#if defined(FIGLICIOUS_LITTLE_PIG) && defined(FIGLICIOUS_BIG_PIG)
#error "Select exactly one FIGlicious hardware profile"
#elif defined(FIGLICIOUS_LITTLE_PIG)
constexpr bool kLittlePigHardware = true;
constexpr char kHardwareEdition[] = "OneFig";
constexpr char kDeviceLabel[] = "One Fig";
constexpr char kPreferencesNamespace[] = "little-pig";
constexpr char kWebPreferencesNamespace[] = "little-web";
constexpr char kHistoryPreferencesNamespace[] = "little-hist";
constexpr char kSetupSsidPrefix[] = "OneFig";
constexpr char kWebUsername[] = "FIG";
constexpr char kHostPrefix[] = "one-fig-";
#else
constexpr bool kLittlePigHardware = false;
constexpr char kHardwareEdition[] = "4Fig";
constexpr char kDeviceLabel[] = "4 Fig";
constexpr char kPreferencesNamespace[] = "wardriver";
constexpr char kWebPreferencesNamespace[] = "pig-web";
constexpr char kHistoryPreferencesNamespace[] = "pig-history";
constexpr char kSetupSsidPrefix[] = "4Fig";
constexpr char kWebUsername[] = "FIG";
constexpr char kHostPrefix[] = "4-fig-";
#endif

constexpr char kSetupPassword[] = "FigNewtons-Setup";
