/* Responsive breakpoints: effective width = viewport / zoom. */
#include "../src/ui/responsive.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    /* Breakpoint boundaries at 100% zoom. */
    assert(hl_breakpoint_for(1920, 100) == HL_BP_WIDE);
    assert(hl_breakpoint_for(1440, 100) == HL_BP_WIDE);
    assert(hl_breakpoint_for(1280, 100) == HL_BP_WIDE);
    assert(hl_breakpoint_for(1279, 100) == HL_BP_MEDIUM);
    assert(hl_breakpoint_for(1024, 100) == HL_BP_MEDIUM);
    assert(hl_breakpoint_for(1023, 100) == HL_BP_COMPACT);
    assert(hl_breakpoint_for(800, 100) == HL_BP_COMPACT);
    assert(hl_breakpoint_for(760, 100) == HL_BP_COMPACT);
    assert(hl_breakpoint_for(759, 100) == HL_BP_SMALL);
    assert(hl_breakpoint_for(HL_MIN_WINDOW_W, 100) == HL_BP_SMALL);
    /* Zoom moves the breakpoint: effective width decides. */
    assert(hl_breakpoint_for(1024, 200) == HL_BP_SMALL);   /* 512 eff */
    assert(hl_breakpoint_for(1440, 200) == HL_BP_SMALL);   /* 720 eff */
    assert(hl_breakpoint_for(1440, 150) == HL_BP_COMPACT); /* 960 eff */
    assert(hl_breakpoint_for(1920, 150) == HL_BP_WIDE);    /* 1280 eff */
    assert(hl_breakpoint_for(1800, 150) == HL_BP_MEDIUM);  /* 1200 eff */
    assert(hl_breakpoint_for(1440, 50) == HL_BP_WIDE);
    assert(hl_breakpoint_for(720, 50) == HL_BP_WIDE);      /* 1440 eff */
    assert(!strcmp(hl_breakpoint_name(HL_BP_SMALL), "small"));

    /* Navigation mode per breakpoint. */
    assert(hl_nav_mode(HL_BP_SMALL, 0) == HL_NAV_DRAWER);
    assert(hl_nav_mode(HL_BP_COMPACT, 0) == HL_NAV_ICONS);
    assert(hl_nav_mode(HL_BP_MEDIUM, 0) == HL_NAV_EXPANDED);
    assert(hl_nav_mode(HL_BP_WIDE, 0) == HL_NAV_EXPANDED);
    assert(hl_nav_mode(HL_BP_WIDE, 1) == HL_NAV_ICONS);

    /* Table column priority: key columns survive, low ones hide. */
    assert(hl_visible_col_count("sales", 6, HL_BP_WIDE) == 6);
    assert(hl_visible_col_count("sales", 6, HL_BP_MEDIUM) == 5);
    assert(hl_visible_col_count("sales", 6, HL_BP_COMPACT) == 4);
    assert(hl_visible_col_count("sales", 6, HL_BP_SMALL) == 3);
    /* sales small: شماره سند + طرف حساب + مبلغ; date/remaining/status hide */
    assert(hl_col_visible("sales", 0, 6, HL_BP_SMALL));
    assert(hl_col_visible("sales", 2, 6, HL_BP_SMALL));
    assert(hl_col_visible("sales", 3, 6, HL_BP_SMALL));
    assert(!hl_col_visible("sales", 1, 6, HL_BP_SMALL));
    assert(!hl_col_visible("sales", 4, 6, HL_BP_SMALL));
    assert(hl_col_visible("sales", 5, 6, HL_BP_COMPACT)); /* status back */
    /* contacts small: نام + مانده + وضعیت */
    assert(hl_col_visible("contacts", 1, 6, HL_BP_SMALL));
    assert(hl_col_visible("contacts", 4, 6, HL_BP_SMALL));
    assert(hl_col_visible("contacts", 5, 6, HL_BP_SMALL));
    assert(!hl_col_visible("contacts", 2, 6, HL_BP_MEDIUM)); /* phone last */
    /* Short tables are never cut. */
    assert(hl_visible_col_count("users", 3, HL_BP_SMALL) == 3);
    assert(hl_visible_col_count("cash", 4, HL_BP_SMALL) == 3);
    assert(hl_visible_col_count("report-profit", 2, HL_BP_SMALL) == 2);
    /* Unknown routes keep natural order. */
    assert(hl_col_visible("whatever", 0, 6, HL_BP_SMALL));
    assert(!hl_col_visible("whatever", 5, 6, HL_BP_SMALL));

    /* Dialogs fit the viewport; grids auto-fit. */
    assert(hl_dialog_width(520, 1440) == 520);
    assert(hl_dialog_width(520, 720) == 520);
    assert(hl_dialog_width(520, 480) == 448);
    assert(hl_grid_columns(1200, 230, 16, 4) == 4);
    assert(hl_grid_columns(700, 230, 16, 4) == 2);
    assert(hl_grid_columns(300, 230, 16, 4) == 1);
    assert(hl_grid_columns(2000, 230, 16, 4) == 4);

    printf("responsive tests passed\n");
    return 0;
}
