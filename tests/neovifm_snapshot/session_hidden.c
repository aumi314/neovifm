#include <stic.h>

#include <stdlib.h>
#include <string.h>

#include <test-utils.h>

#include "../../src/neovifm/workspace_session.h"

static size_t
entry_index(const nv_pane_snapshot_t *snapshot, const char name[])
{
	for(size_t i = 0U; i < snapshot->entry_count; ++i)
	{
		if(strcmp(snapshot->entries[i].name_display, name) == 0)
			return i;
	}
	return snapshot->entry_count;
}

static const nv_pane_entry_t *
entry_by_name(const nv_pane_snapshot_t *snapshot, const char name[])
{
	const size_t index = entry_index(snapshot, name);
	return index < snapshot->entry_count ? &snapshot->entries[index] : NULL;
}

TEST(session_hidden_toggle_filters_entries_and_preserves_cursor_and_selection)
{
	const char *const left = SANDBOX_PATH "/hidden-left";
	const char *const right = SANDBOX_PATH "/hidden-right";
	create_dir(left);
	create_dir(right);
	make_file(SANDBOX_PATH "/hidden-left/.alpha", "a");
	make_file(SANDBOX_PATH "/hidden-left/.zeta", "z");
	make_file(SANDBOX_PATH "/hidden-left/beta", "b");
	make_file(SANDBOX_PATH "/hidden-left/gamma", "g");

	nv_workspace_session_t session = {};
	nv_snapshot_error_t error = {};
	assert_success(nv_workspace_session_init(left, right, &session, &error));
	assert_int_equal(1, session.left.show_hidden);
	assert_int_equal(4, session.left.entry_count);
	assert_int_equal(0, session.left.filtered_count);
	assert_false(session.left.filter_active);

	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_SELECT_ENTRY, .pane = NV_SESSION_LEFT,
		.entry_index = entry_index(&session.left, "gamma"),
	}, &error));
	assert_string_equal("gamma",
			session.left.entries[session.left.cursor].name_display);
	const uint64_t revision_before_toggle = session.left.snapshot_revision;
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_TOGGLE_HIDDEN, .has_pane = 1,
		.pane = NV_SESSION_LEFT, .hidden_mode = NV_SESSION_HIDDEN_HIDE,
	}, &error));
	assert_int_equal(0, session.left.show_hidden);
	assert_int_equal(2, session.left.entry_count);
	assert_int_equal(2, session.left.filtered_count);
	assert_true(session.left.filter_active);
	assert_true(session.left.snapshot_revision > revision_before_toggle);
	assert_null(entry_by_name(&session.left, ".alpha"));
	assert_null(entry_by_name(&session.left, ".zeta"));
	assert_non_null(entry_by_name(&session.left, "beta"));
	assert_string_equal("gamma",
			session.left.entries[session.left.cursor].name_display);

	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_TOGGLE_HIDDEN,
		.hidden_mode = NV_SESSION_HIDDEN_HIDE,
	}, &error));
	assert_int_equal(2, session.left.entry_count);
	assert_int_equal(2, session.left.filtered_count);

	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_TOGGLE_HIDDEN,
		.hidden_mode = NV_SESSION_HIDDEN_SHOW,
	}, &error));
	assert_int_equal(1, session.left.show_hidden);
	assert_int_equal(4, session.left.entry_count);
	assert_int_equal(0, session.left.filtered_count);
	assert_false(session.left.filter_active);
	assert_string_equal("gamma",
			session.left.entries[session.left.cursor].name_display);

	const size_t hidden_index = entry_index(&session.left, ".alpha");
	assert_true(hidden_index < session.left.entry_count);
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_SELECT_ENTRY, .pane = NV_SESSION_LEFT,
		.entry_index = hidden_index, .toggle_selection = 1,
	}, &error));
	assert_int_equal(1, session.left.selection_count);
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_TOGGLE_HIDDEN,
		.hidden_mode = NV_SESSION_HIDDEN_TOGGLE,
	}, &error));
	assert_int_equal(0, session.left.show_hidden);
	assert_int_equal(0, session.left.selection_count);
	assert_int_equal(2, session.left.entry_count);
	assert_true(session.left.cursor >= 0);
	assert_true((size_t)session.left.cursor < session.left.entry_count);
	assert_false(session.left.entries[session.left.cursor].selected);

	nv_workspace_session_free(&session);
	nv_snapshot_error_free(&error);
	remove_file(SANDBOX_PATH "/hidden-left/.alpha");
	remove_file(SANDBOX_PATH "/hidden-left/.zeta");
	remove_file(SANDBOX_PATH "/hidden-left/beta");
	remove_file(SANDBOX_PATH "/hidden-left/gamma");
	remove_dir(left);
	remove_dir(right);
}

TEST(session_hidden_toggle_is_per_tab_and_pane)
{
	const char *const left = SANDBOX_PATH "/hidden-tab-left";
	const char *const right = SANDBOX_PATH "/hidden-tab-right";
	create_dir(left);
	create_dir(right);
	make_file(SANDBOX_PATH "/hidden-tab-left/.hidden", "h");
	make_file(SANDBOX_PATH "/hidden-tab-left/visible", "v");
	make_file(SANDBOX_PATH "/hidden-tab-right/.hidden", "h");
	make_file(SANDBOX_PATH "/hidden-tab-right/visible", "v");

	nv_workspace_session_t session = {};
	nv_snapshot_error_t error = {};
	assert_success(nv_workspace_session_init(left, right, &session, &error));
	const uint64_t first_id = nv_workspace_session_tab_id(&session,
			NV_SESSION_LEFT, 0U);
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_NEW_TAB, .pane = NV_SESSION_LEFT,
	}, &error));
	const uint64_t second_id = nv_workspace_session_tab_id(&session,
			NV_SESSION_LEFT, 1U);
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_TOGGLE_HIDDEN,
		.hidden_mode = NV_SESSION_HIDDEN_HIDE,
	}, &error));
	assert_int_equal(0, session.left.show_hidden);
	assert_int_equal(1, session.left.entry_count);
	assert_int_equal(1, session.left.filtered_count);

	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_ACTIVATE_TAB, .pane = NV_SESSION_LEFT,
		.tab_id = first_id,
	}, &error));
	assert_int_equal(1, session.left.show_hidden);
	assert_int_equal(2, session.left.entry_count);
	assert_non_null(entry_by_name(&session.left, ".hidden"));

	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_ACTIVATE_TAB, .pane = NV_SESSION_LEFT,
		.tab_id = second_id,
	}, &error));
	assert_int_equal(0, session.left.show_hidden);
	assert_int_equal(1, session.left.entry_count);

	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_TOGGLE_HIDDEN, .has_pane = 1,
		.pane = NV_SESSION_RIGHT, .hidden_mode = NV_SESSION_HIDDEN_HIDE,
	}, &error));
	assert_int_equal(NV_SESSION_LEFT, session.active_pane);
	assert_int_equal(0, session.right.show_hidden);
	assert_int_equal(1, session.right.entry_count);
	assert_int_equal(1, session.right.filtered_count);

	nv_workspace_session_free(&session);
	nv_snapshot_error_free(&error);
	remove_file(SANDBOX_PATH "/hidden-tab-left/.hidden");
	remove_file(SANDBOX_PATH "/hidden-tab-left/visible");
	remove_file(SANDBOX_PATH "/hidden-tab-right/.hidden");
	remove_file(SANDBOX_PATH "/hidden-tab-right/visible");
	remove_dir(left);
	remove_dir(right);
}

TEST(session_hidden_filter_empties_an_all_hidden_directory)
{
	const char *const left = SANDBOX_PATH "/hidden-empty-left";
	const char *const right = SANDBOX_PATH "/hidden-empty-right";
	create_dir(left);
	create_dir(right);
	make_file(SANDBOX_PATH "/hidden-empty-left/.only", "o");

	nv_workspace_session_t session = {};
	nv_snapshot_error_t error = {};
	assert_success(nv_workspace_session_init(left, right, &session, &error));
	assert_int_equal(1, session.left.entry_count);
	assert_int_equal(0, session.left.cursor);

	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_TOGGLE_HIDDEN,
		.hidden_mode = NV_SESSION_HIDDEN_HIDE,
	}, &error));
	assert_int_equal(0, session.left.show_hidden);
	assert_int_equal(0, session.left.entry_count);
	assert_int_equal(-1, session.left.cursor);
	assert_int_equal(1, session.left.filtered_count);
	assert_true(session.left.filter_active);

	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_TOGGLE_HIDDEN,
		.hidden_mode = NV_SESSION_HIDDEN_SHOW,
	}, &error));
	assert_int_equal(1, session.left.entry_count);
	assert_int_equal(0, session.left.cursor);
	assert_int_equal(0, session.left.filtered_count);
	assert_false(session.left.filter_active);

	nv_workspace_session_free(&session);
	nv_snapshot_error_free(&error);
	remove_file(SANDBOX_PATH "/hidden-empty-left/.only");
	remove_dir(left);
	remove_dir(right);
}

TEST(session_state_restores_show_hidden_per_tab)
{
	const char *const left = SANDBOX_PATH "/hidden-state-left";
	const char *const right = SANDBOX_PATH "/hidden-state-right";
	const char *const state = SANDBOX_PATH "/hidden-session-state.json";
	create_dir(left);
	create_dir(right);
	make_file(SANDBOX_PATH "/hidden-state-left/.hidden", "h");
	make_file(SANDBOX_PATH "/hidden-state-left/visible", "v");
	make_file(SANDBOX_PATH "/hidden-state-right/.hidden", "h");
	make_file(SANDBOX_PATH "/hidden-state-right/visible", "v");

	nv_workspace_session_t session = {};
	nv_snapshot_error_t error = {};
	assert_success(nv_workspace_session_init(left, right, &session, &error));
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_NEW_TAB, .pane = NV_SESSION_LEFT,
	}, &error));
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_ACTIVATE_TAB, .pane = NV_SESSION_LEFT,
		.tab_id = nv_workspace_session_tab_id(&session, NV_SESSION_LEFT, 0U),
	}, &error));
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_TOGGLE_HIDDEN,
		.hidden_mode = NV_SESSION_HIDDEN_HIDE,
	}, &error));
	assert_success(nv_workspace_session_save_state(&session, state, &error));

	nv_workspace_session_t restored = {};
	assert_success(nv_workspace_session_init(right, left, &restored, &error));
	assert_success(nv_workspace_session_load_state(&restored, state, &error));
	assert_int_equal(0, restored.left.show_hidden);
	assert_int_equal(1, restored.left.entry_count);
	assert_int_equal(1, restored.left.filtered_count);
	const nv_pane_snapshot_t *const second =
		nv_workspace_session_tab_snapshot(&restored, NV_SESSION_LEFT, 1U);
	assert_int_equal(1, second->show_hidden);
	assert_int_equal(2, second->entry_count);
	assert_non_null(entry_by_name(second, ".hidden"));
	assert_int_equal(1, restored.right.show_hidden);
	assert_int_equal(2, restored.right.entry_count);

	nv_workspace_session_free(&restored);
	nv_workspace_session_free(&session);
	nv_snapshot_error_free(&error);
	remove_file(state);
	remove_file(SANDBOX_PATH "/hidden-state-left/.hidden");
	remove_file(SANDBOX_PATH "/hidden-state-left/visible");
	remove_file(SANDBOX_PATH "/hidden-state-right/.hidden");
	remove_file(SANDBOX_PATH "/hidden-state-right/visible");
	remove_dir(left);
	remove_dir(right);
}

/* vim: set tabstop=2 softtabstop=2 shiftwidth=2 noexpandtab cinoptions-=(0 : */
/* vim: set cinoptions+=t0 filetype=c : */
