#pragma once
#include <stddef.h>
void owl_timing_frame(unsigned frame);                 // at the end of every frame
void owl_timing_report(char* text, size_t size);       // one log line about the frames since the last report
