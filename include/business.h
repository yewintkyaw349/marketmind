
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

/* Asks which currency the business uses and stores it in biz->currency */
void ask_currency(Business *biz);

/* Save biz to data/business.csv automatically before every input
 * prompt, whenever it has changed */
void enable_autosave(const Business *biz);

/* Main menu */
void show_main_menu(const Business *biz);

#endif
