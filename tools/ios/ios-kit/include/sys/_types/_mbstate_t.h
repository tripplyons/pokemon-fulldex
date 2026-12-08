/* FullDex, Put On My iPhone (native DS): mbstate_t at iOS's size (128 bytes). */
#pragma once
typedef union { char __mbstate8[128]; long long _mbstateL; } __mbstate_t;
typedef __mbstate_t mbstate_t;
