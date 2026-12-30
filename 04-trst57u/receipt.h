#pragma once
#include <stdio.h>

// Renders the single-field em_print_string layout. Returns byte count or -1.
int render_receipt(FILE *file, const char *message, char output[33]);
int read_transaction(FILE *file, char *out, size_t capacity);
