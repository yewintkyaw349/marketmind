/*
 * simulation.h - Economic Simulation & Decision Analysis (Member 2)
 * Module owner: Arisara Vanit-anunchai (69070503453)
 */
#ifndef SIMULATION_H
#define SIMULATION_H

#include "common.h"

typedef struct {
    int product_id;
    int demand;
    int supply;
    int expected_sales;
    int shortage;   /* demand not met       */
    int surplus;    /* stock left unsold    */
} SimResult;

SimResult simulate_product(const Product *p, int demand);
void      run_simulation(const Business *biz);
void      compare_strategies(const Business *biz);

#endif
