#ifndef NEUTRAL_CORE_OFFERS_H
#define NEUTRAL_CORE_OFFERS_H

#include "text.h"

/** The names of the functions a C header offers: its prototypes, its inline functions and the function pointers its structs hold. */
void offers_of_header(const char *source, text_list *into);

/** The names a C file reads from a declaration: its string literals that are one word beginning with a small letter. */
void offers_of_reader(const char *source, text_list *into);

#endif
