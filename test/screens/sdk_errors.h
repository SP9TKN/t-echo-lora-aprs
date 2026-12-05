/* Minimal SDK replacement for the screen renderer (test/screens). */
#ifndef SDK_ERRORS_H
#define SDK_ERRORS_H

#include <stdint.h>
#include "nrf_error.h"

typedef uint32_t ret_code_t;

#define VERIFY_SUCCESS(arg) do { ret_code_t r__ = (arg); if(r__ != NRF_SUCCESS) { return r__; } } while(0)

#endif // SDK_ERRORS_H
