/*
 * mmd_config.example.h — what a program puts in its mmd_config.h.
 *
 * mm_drag.h includes "mmd_config.h", and that include is the whole of
 * how this library is configured: the program provides the file, on its
 * own include path, and this library never names anything of the
 * program's directly.
 *
 * This file is deliberately NOT called mmd_config.h.  A quoted include
 * searches the including file's own directory first, so a default here
 * under that name would win over the program's every time, and silently.
 *
 * ONLY #define, ever: mm_drag.S includes mm_drag.h, which includes the
 * program's file, and a `.S` goes through the C preprocessor and then
 * the assembler — which reads a declaration as a syntax error nobody
 * can make sense of.
 */
#ifndef MMD_CONFIG_H
#define MMD_CONFIG_H

/*
 * REQUIRED.  How many files one gesture may bring, and the depth of the
 * drop queue in mm_drag.S.  Set it to how many files the program can
 * hold, not how many it shows.  Each one costs MMD_DROP_BYTES of code
 * resource and twelve bytes of the Finder's stack during a press.
 */
#define MMD_MAX_DROPS 24

#endif /* MMD_CONFIG_H */
