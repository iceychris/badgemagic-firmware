#ifndef __DEBUG_H__
#define __DEBUG_H__

#include "CH58x_common.h"


#ifdef DEBUG
#define _TRACE() PRINT("> %s: %s()\n", __FILE__, __func__)

void print_setuppk(USB_SETUP_REQ *setup_req_pk);
void print_status_reg();
void print_intflag_reg();
#else
#define _TRACE() ((void)0)
#define print_setuppk(x) ((void)0)
#define print_status_reg() ((void)0)
#define print_intflag_reg() ((void)0)
#endif

#endif /* __DEBUG_H__ */
