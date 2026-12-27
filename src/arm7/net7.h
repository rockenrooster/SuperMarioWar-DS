#ifndef SMW_NET7_H
#define SMW_NET7_H

#include <calico/types.h>

/* net7_radio.c */
void net7Init(void);                        /* once, after pmInit */
void net7RxFrame(const void *frame, u32 len);
void net7RxSkipped(void);
void net7RxResync(void);

#endif
