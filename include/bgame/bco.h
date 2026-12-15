#ifndef BGAME_BCO_H
#define BGAME_BCO_H

#include <bgame/reloadable.h>
#define BCO_WRAPPER BSFN
#include <bco.h>

extern bco_group_t bgame_coros;

void
bgame_bco_check_reload(void);

void
bgame_bco_before_reload(void);

void
bgame_bco_after_reload(void);

#endif
