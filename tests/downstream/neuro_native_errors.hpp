#pragma once

// Keep the native owning tree and wrap only the parser entry point.
#define JsonParser StandaloneParser
#include "../../json.h"
#undef JsonParser
#include "neuro_json_errors.hpp"
