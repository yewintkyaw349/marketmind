
/*
 * business.h - Business Setup & Main System
 * Module owner: Khubi Pradhan (69070503493)
 */

#ifndef BUSINESS_H
#define BUSINESS_H

#include "common.h"

/* Business initialization and setup */
void init_business(Business *biz);
void setup_business(Business *biz);

/* Main menu */
void show_main_menu(const Business *biz);

#endif
