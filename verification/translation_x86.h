#ifndef MEMSAFEC_TRANSLATION_X86_H
#define MEMSAFEC_TRANSLATION_X86_H

#include "translation_model.h"

TvStatus tv_x86_image(const char *directory, unsigned arguments, TvAffine expected, bool trapped);
bool tv_x86_self_test(void);

#endif
