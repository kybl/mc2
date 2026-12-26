/*
   src/editor - tests for soft wrap

   Copyright (C) 2026
   Free Software Foundation, Inc.

   This file is part of the Midnight Commander.

   The Midnight Commander is free software: you can redistribute it
   and/or modify it under the terms of the GNU General Public License as
   published by the Free Software Foundation, either version 3 of the License,
   or (at your option) any later version.

   The Midnight Commander is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#define TEST_SUITE_NAME "/src/editor"

#include "tests/mctest.h"

#include "src/editor/editwidget.h"

static WGroup owner;
static WEdit *test_edit;

/* --------------------------------------------------------------------------------------------- */

/* @Before */
static void
setup (void)
{
    WRect r;

    str_init_strings (NULL);
    edit_options.filesize_threshold = (char *) "64M";
    edit_options.fake_half_tabs = FALSE;
    edit_options.soft_wrap = TRUE;

    // text area is 10x4
    rect_init (&r, 0, 0, 4, 10);
    test_edit = edit_init (NULL, &r, NULL);
    memset (&owner, 0, sizeof (owner));
    group_add_widget (&owner, WIDGET (test_edit));

    mc_global.utf8_display = TRUE;
    test_edit->utf8 = TRUE;
}

/* --------------------------------------------------------------------------------------------- */

/* @After */
static void
teardown (void)
{
    edit_clean (test_edit);
    group_remove_widget (test_edit);
    g_free (test_edit);
    str_uninit_strings ();
}

/* --------------------------------------------------------------------------------------------- */

static void
load_text (const char *text)
{
    for (; *text != '\0'; text++)
        edit_insert (test_edit, (unsigned char) *text);
    edit_cursor_move (test_edit, -test_edit->buffer.curs1);
    edit_update_wrap (test_edit);
}

/* --------------------------------------------------------------------------------------------- */

static const struct test_rows_ds
{
    const char *text;
    off_t rows[5];  // beginnings of rows; the last one is beyond the end of file
} test_rows_ds[] = {
    { "", { 0, 1 } },                                // 0. empty file
    { "123456789\nx", { 0, 10, 12 } },               // 1. the end of line fits in the row
    { "1234567890\nx", { 0, 10, 11, 13 } },          // 2. it doesn't
    { "123456789012345678901", { 0, 10, 20, 22 } },  // 3. three rows
    { "12345678\tx", { 0, 9, 11 } },                 // 4. tab is truncated
    { "123456789\x01z", { 0, 9, 12 } },              // 5. ^A is moved to the next row
    { "123456789\xe4\xb8\xadz", { 0, 9, 14 } },      // 6. so is a wide character
    { "\xc5\xbe\xc5\xbe\xc5\xbe"
      "12345678",
      { 0, 13, 15 } },  // 7. 2-byte characters
    { "\xe1\xf8\xec"
      "12345678",
      { 0, 10, 12 } },  // 8. invalid UTF-8
};

/* @Test(dataSource = "test_rows_ds") */
START_PARAMETRIZED_TEST (test_rows, test_rows_ds)
{
    off_t row = 0;
    size_t i;

    load_text (data->text);

    for (i = 0; row <= test_edit->buffer.size; i++)
    {
        const off_t next = edit_get_next_row (test_edit, row);

        ck_assert_int_eq (row, data->rows[i]);
        ck_assert_int_eq (edit_get_row (test_edit, row), row);
        ck_assert_int_eq (edit_get_row (test_edit, next - 1), row);
        row = next;
    }
    ck_assert_int_eq (row, data->rows[i]);
}
END_PARAMETRIZED_TEST

/* --------------------------------------------------------------------------------------------- */

static void
check_page (const off_t cursor, const off_t top, const long top_line, const long curs_row)
{
    edit_update_wrap (test_edit);
    edit_scroll_screen_over_cursor (test_edit);
    ck_assert_int_eq (test_edit->buffer.curs1, cursor);
    ck_assert_int_eq (test_edit->start_display, top);
    ck_assert_int_eq (test_edit->start_line, top_line);
    ck_assert_int_eq (test_edit->curs_row, curs_row);
}

/* --------------------------------------------------------------------------------------------- */

/* @Test */
START_TEST (test_moves)
{
    // rows: 0, 10, 20 (line 0), 26 (line 1), 29, 39 (line 2), 44 (line 3)
    load_text ("abcdefghijabcdefghijabcde\nxy\nabcdefghijabcd\nz");
    edit_cursor_move (test_edit, 7);
    test_edit->prev_col = edit_get_row_col (test_edit);

    edit_move_down (test_edit, 1, FALSE);
    check_page (17, 0, 0, 1);
    edit_move_down (test_edit, 1, FALSE);  // shorter row
    check_page (25, 0, 0, 2);
    edit_move_down (test_edit, 2, FALSE);  // the column is restored
    check_page (36, 10, 0, 3);
    edit_move_down (test_edit, 100, FALSE);
    check_page (45, 26, 1, 3);
    edit_scroll_downward (test_edit, 1);  // the last row stays at the bottom
    check_page (45, 26, 1, 3);
    edit_move_up (test_edit, 4, FALSE);
    check_page (25, 20, 0, 0);
    edit_move_up (test_edit, 100, FALSE);
    check_page (7, 0, 0, 0);
    edit_move_down (test_edit, 3, TRUE);  // the page is scrolled with the cursor
    check_page (28, 26, 1, 0);
    edit_move_to_line (test_edit, 2);  // logical line
    check_page (36, 26, 1, 1);

    // join lines at the top of the page: the page begins at the beginning of row again
    edit_cursor_move (test_edit, 26 - test_edit->buffer.curs1);
    edit_backspace (test_edit, FALSE);
    check_page (25, 20, 0, 0);

    // the page begins at the beginning of line if soft wrap is off
    edit_options.soft_wrap = FALSE;
    check_page (25, 0, 0, 0);
}
END_TEST

/* --------------------------------------------------------------------------------------------- */

int
main (void)
{
    TCase *tc_core;

    tc_core = tcase_create ("Core");

    tcase_add_checked_fixture (tc_core, setup, teardown);

    // Add new tests here: ***************
    mctest_add_parameterized_test (tc_core, test_rows, test_rows_ds);
    tcase_add_test (tc_core, test_moves);
    // ***********************************

    return mctest_run_all (tc_core);
}

/* --------------------------------------------------------------------------------------------- */
