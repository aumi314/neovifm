#include <stic.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <test-utils.h>

#include "../../src/neovifm/workspace_session.h"

#ifdef _WIN32
#define setenv(name, value, overwrite) _putenv_s(name, value)
#define unsetenv(name) _putenv_s(name, "")
#endif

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

static void
select_entry(nv_workspace_session_t *session, nv_session_pane_t pane,
		const char name[], nv_snapshot_error_t *error)
{
	const nv_pane_snapshot_t *const snapshot = pane == NV_SESSION_LEFT ?
		&session->left : &session->right;
	const size_t index = entry_index(snapshot, name);
	assert_true(index < snapshot->entry_count);
	assert_success(nv_workspace_session_apply(session, &(nv_session_command_t){
		.kind = NV_SESSION_SELECT_ENTRY, .pane = pane, .entry_index = index,
	}, error));
}

static void
restore_environment(const char name[], const char old_value[])
{
	if(old_value == NULL)
		assert_int_equal(0, unsetenv(name));
	else
		assert_int_equal(0, setenv(name, old_value, 1));
}

TEST(session_directory_history_navigates_with_cursor_restore_and_boundaries)
{
	const char *const left = SANDBOX_PATH "/history-left";
	const char *const right = SANDBOX_PATH "/history-right";
	const char *const child = SANDBOX_PATH "/history-left/child";
	create_dir(left);
	create_dir(right);
	create_dir(child);
	make_file(SANDBOX_PATH "/history-left/child/inside", "i");
	make_file(SANDBOX_PATH "/history-left/z-file", "z");

	nv_workspace_session_t session = {};
	nv_snapshot_error_t error = {};
	assert_success(nv_workspace_session_init(left, right, &session, &error));
	select_entry(&session, NV_SESSION_LEFT, "child", &error);
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_ENTER,
	}, &error));
	assert_string_equal(child, session.left.cwd_display);

	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_HISTORY_BACK,
	}, &error));
	assert_string_equal(left, session.left.cwd_display);
	assert_string_equal("child",
			session.left.entries[session.left.cursor].name_display);

	const uint64_t back_boundary_revision = session.left.snapshot_revision;
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_HISTORY_BACK,
	}, &error));
	assert_string_equal(left, session.left.cwd_display);
	assert_true(session.left.snapshot_revision == back_boundary_revision);

	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_HISTORY_FORWARD,
	}, &error));
	assert_string_equal(child, session.left.cwd_display);
	assert_string_equal("inside",
			session.left.entries[session.left.cursor].name_display);

	const uint64_t forward_boundary_revision = session.left.snapshot_revision;
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_HISTORY_FORWARD,
	}, &error));
	assert_string_equal(child, session.left.cwd_display);
	assert_true(session.left.snapshot_revision == forward_boundary_revision);

	nv_workspace_session_free(&session);
	nv_snapshot_error_free(&error);
	remove_file(SANDBOX_PATH "/history-left/child/inside");
	remove_file(SANDBOX_PATH "/history-left/z-file");
	remove_dir(child);
	remove_dir(left);
	remove_dir(right);
}

TEST(session_directory_history_truncates_forward_entries_when_branching)
{
	const char *const left = SANDBOX_PATH "/history-branch-left";
	const char *const right = SANDBOX_PATH "/history-branch-right";
	create_dir(left);
	create_dir(right);
	create_dir(SANDBOX_PATH "/history-branch-left/alpha");
	create_dir(SANDBOX_PATH "/history-branch-left/beta");

	nv_workspace_session_t session = {};
	nv_snapshot_error_t error = {};
	assert_success(nv_workspace_session_init(left, right, &session, &error));
	select_entry(&session, NV_SESSION_LEFT, "alpha", &error);
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_ENTER,
	}, &error));
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_HISTORY_BACK,
	}, &error));
	select_entry(&session, NV_SESSION_LEFT, "beta", &error);
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_ENTER,
	}, &error));
	assert_string_equal(SANDBOX_PATH "/history-branch-left/beta",
			session.left.cwd_display);

	const uint64_t truncated_revision = session.left.snapshot_revision;
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_HISTORY_FORWARD,
	}, &error));
	assert_string_equal(SANDBOX_PATH "/history-branch-left/beta",
			session.left.cwd_display);
	assert_true(session.left.snapshot_revision == truncated_revision);

	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_HISTORY_BACK,
	}, &error));
	assert_string_equal(left, session.left.cwd_display);
	assert_string_equal("beta",
			session.left.entries[session.left.cursor].name_display);
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_HISTORY_BACK,
	}, &error));
	assert_string_equal(left, session.left.cwd_display);

	nv_workspace_session_free(&session);
	nv_snapshot_error_free(&error);
	remove_dir(SANDBOX_PATH "/history-branch-left/alpha");
	remove_dir(SANDBOX_PATH "/history-branch-left/beta");
	remove_dir(left);
	remove_dir(right);
}

TEST(session_directory_history_is_bounded_per_tab)
{
	const char *const left = SANDBOX_PATH "/history-limit-left";
	const char *const right = SANDBOX_PATH "/history-limit-right";
	create_dir(left);
	create_dir(right);
	for(unsigned int i = 0U; i < 35U; ++i)
	{
		char path[128];
		snprintf(path, sizeof(path), "%s/d%02u", left, i);
		create_dir(path);
	}

	nv_workspace_session_t session = {};
	nv_snapshot_error_t error = {};
	assert_success(nv_workspace_session_init(left, right, &session, &error));
	for(unsigned int i = 0U; i < 35U; ++i)
	{
		char name[16];
		snprintf(name, sizeof(name), "d%02u", i);
		select_entry(&session, NV_SESSION_LEFT, name, &error);
		assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
			.kind = NV_SESSION_ENTER,
		}, &error));
		assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
			.kind = NV_SESSION_PARENT,
		}, &error));
	}
	assert_int_equal(NV_SESSION_MAX_DIRECTORY_HISTORY,
			session.left_tabs.items[0].directory_history_count);
	assert_int_equal(NV_SESSION_MAX_DIRECTORY_HISTORY - 1U,
			session.left_tabs.items[0].directory_history_index);

	const uint64_t before = session.left.snapshot_revision;
	for(size_t i = 0U; i < NV_SESSION_MAX_DIRECTORY_HISTORY - 1U; ++i)
	{
		assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
			.kind = NV_SESSION_HISTORY_BACK,
		}, &error));
	}
	assert_true(session.left.snapshot_revision ==
			before + NV_SESSION_MAX_DIRECTORY_HISTORY - 1U);
	const uint64_t at_start = session.left.snapshot_revision;
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_HISTORY_BACK,
	}, &error));
	assert_true(session.left.snapshot_revision == at_start);

	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_NEW_TAB, .pane = NV_SESSION_LEFT,
	}, &error));
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_HISTORY_BACK,
	}, &error));
	assert_int_equal(1U, session.left_tabs.items[1].directory_history_count);
	assert_int_equal(0U, session.left_tabs.items[1].directory_history_index);

	nv_workspace_session_free(&session);
	nv_snapshot_error_free(&error);
	for(unsigned int i = 0U; i < 35U; ++i)
	{
		char path[128];
		snprintf(path, sizeof(path), "%s/d%02u", left, i);
		remove_dir(path);
	}
	remove_dir(left);
	remove_dir(right);
}

TEST(session_directory_history_failure_keeps_current_workspace)
{
	const char *const left = SANDBOX_PATH "/history-missing-left";
	const char *const right = SANDBOX_PATH "/history-missing-right";
	const char *const child = SANDBOX_PATH "/history-missing-left/child";
	create_dir(left);
	create_dir(right);
	create_dir(child);

	nv_workspace_session_t session = {};
	nv_snapshot_error_t error = {};
	assert_success(nv_workspace_session_init(left, right, &session, &error));
	select_entry(&session, NV_SESSION_LEFT, "child", &error);
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_ENTER,
	}, &error));
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_HISTORY_BACK,
	}, &error));
	remove_dir(child);

	const uint64_t revision = session.left.snapshot_revision;
	assert_failure(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_HISTORY_FORWARD,
	}, &error));
	assert_string_equal("open-directory", error.code);
	assert_string_equal(left, session.left.cwd_display);
	assert_true(session.left.snapshot_revision == revision);
	nv_snapshot_error_free(&error);

	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_HISTORY_BACK,
	}, &error));
	assert_string_equal(left, session.left.cwd_display);

	nv_workspace_session_free(&session);
	nv_snapshot_error_free(&error);
	remove_dir(left);
	remove_dir(right);
}

TEST(session_directory_history_is_independent_per_tab_and_supports_pane_targets)
{
	const char *const left = SANDBOX_PATH "/history-tab-left";
	const char *const right = SANDBOX_PATH "/history-tab-right";
	const char *const child = SANDBOX_PATH "/history-tab-left/child";
	const char *const right_child = SANDBOX_PATH "/history-tab-right/child";
	create_dir(left);
	create_dir(right);
	create_dir(child);
	create_dir(right_child);

	nv_workspace_session_t session = {};
	nv_snapshot_error_t error = {};
	assert_success(nv_workspace_session_init(left, right, &session, &error));
	select_entry(&session, NV_SESSION_LEFT, "child", &error);
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_ENTER,
	}, &error));
	const uint64_t first_id = nv_workspace_session_tab_id(&session,
			NV_SESSION_LEFT, 0U);
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_NEW_TAB, .pane = NV_SESSION_LEFT,
	}, &error));
	const uint64_t second_id = nv_workspace_session_tab_id(&session,
			NV_SESSION_LEFT, 1U);
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_PARENT,
	}, &error));
	assert_string_equal(left, session.left.cwd_display);

	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_ACTIVATE_TAB, .pane = NV_SESSION_LEFT,
		.tab_id = first_id,
	}, &error));
	assert_string_equal(child, session.left.cwd_display);
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_HISTORY_BACK,
	}, &error));
	assert_string_equal(left, session.left.cwd_display);

	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_ACTIVATE_TAB, .pane = NV_SESSION_LEFT,
		.tab_id = second_id,
	}, &error));
	assert_string_equal(left, session.left.cwd_display);
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_HISTORY_BACK,
	}, &error));
	assert_string_equal(child, session.left.cwd_display);

	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_FOCUS, .pane = NV_SESSION_RIGHT,
	}, &error));
	select_entry(&session, NV_SESSION_RIGHT, "child", &error);
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_ENTER,
	}, &error));
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_HISTORY_BACK,
	}, &error));
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_FOCUS, .pane = NV_SESSION_LEFT,
	}, &error));
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_HISTORY_FORWARD, .has_pane = 1, .pane = NV_SESSION_RIGHT,
	}, &error));
	assert_int_equal(NV_SESSION_LEFT, session.active_pane);
	assert_string_equal(right_child, session.right.cwd_display);

	nv_workspace_session_free(&session);
	nv_snapshot_error_free(&error);
	remove_dir(right_child);
	remove_dir(child);
	remove_dir(left);
	remove_dir(right);
}

TEST(session_go_home_preserves_tab_preferences_and_dedupes_history)
{
	const char *const home = SANDBOX_PATH "/home-history";
	const char *const left = SANDBOX_PATH "/home-history-left";
	const char *const right = SANDBOX_PATH "/home-history-right";
	const char *const child = SANDBOX_PATH "/home-history/child";
	const char *const missing = SANDBOX_PATH "/missing-home-history";
	create_dir(home);
	create_dir(left);
	create_dir(right);
	create_dir(child);
	make_file(SANDBOX_PATH "/home-history/a", "a");
	make_file(SANDBOX_PATH "/home-history/b", "b");

#ifdef _WIN32
	const char *const home_variable = "USERPROFILE";
#else
	const char *const home_variable = "HOME";
#endif
	const char *const old_home_value = getenv(home_variable);
	char *const old_home = old_home_value == NULL ? NULL : strdup(old_home_value);
	assert_int_equal(0, setenv(home_variable, home, 1));

	nv_workspace_session_t session = {};
	nv_snapshot_error_t error = {};
	assert_success(nv_workspace_session_init(left, right, &session, &error));
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_SORT_BY, .pane = NV_SESSION_LEFT, .sort_key = NV_SORT_SIZE,
	}, &error));
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_TOGGLE_HIDDEN, .hidden_mode = NV_SESSION_HIDDEN_HIDE,
	}, &error));
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_GO_HOME,
	}, &error));
	assert_string_equal(home, session.left.cwd_display);
	assert_int_equal(0, session.left.show_hidden);
	assert_int_equal(NV_SORT_SIZE, session.left.sort_key);
	assert_int_equal(0, session.left.filtered_count);

	select_entry(&session, NV_SESSION_LEFT, "b", &error);
	select_entry(&session, NV_SESSION_LEFT, "child", &error);
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_ENTER,
	}, &error));
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_GO_HOME,
	}, &error));
	assert_string_equal(home, session.left.cwd_display);
	assert_string_equal("child",
			session.left.entries[session.left.cursor].name_display);
	assert_int_equal(0, session.left.show_hidden);
	assert_int_equal(NV_SORT_SIZE, session.left.sort_key);

	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_GO_HOME,
	}, &error));
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_HISTORY_BACK,
	}, &error));
	assert_string_equal(child, session.left.cwd_display);

	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_FOCUS, .pane = NV_SESSION_LEFT,
	}, &error));
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_GO_HOME, .has_pane = 1, .pane = NV_SESSION_RIGHT,
	}, &error));
	assert_int_equal(NV_SESSION_LEFT, session.active_pane);
	assert_string_equal(home, session.right.cwd_display);

	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_GO_HOME,
	}, &error));
	assert_int_equal(0, setenv(home_variable, missing, 1));
#ifdef _WIN32
	const char *const old_drive_value = getenv("HOMEDRIVE");
	const char *const old_path_value = getenv("HOMEPATH");
	char *const old_drive = old_drive_value == NULL ? NULL : strdup(old_drive_value);
	char *const old_path = old_path_value == NULL ? NULL : strdup(old_path_value);
	assert_int_equal(0, unsetenv("HOMEDRIVE"));
	assert_int_equal(0, unsetenv("HOMEPATH"));
#endif
	const char *const cwd = session.left.cwd_display;
	const uint64_t revision = session.left.snapshot_revision;
	assert_failure(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_GO_HOME,
	}, &error));
	assert_string_equal("home-unavailable", error.code);
	assert_string_equal(cwd, session.left.cwd_display);
	assert_true(session.left.snapshot_revision == revision);
	nv_snapshot_error_free(&error);

	nv_workspace_session_free(&session);
	nv_snapshot_error_free(&error);
	restore_environment(home_variable, old_home);
	free(old_home);
#ifdef _WIN32
	restore_environment("HOMEDRIVE", old_drive);
	restore_environment("HOMEPATH", old_path);
	free(old_drive);
	free(old_path);
#endif
	remove_file(SANDBOX_PATH "/home-history/a");
	remove_file(SANDBOX_PATH "/home-history/b");
	remove_dir(child);
	remove_dir(home);
	remove_dir(left);
	remove_dir(right);
}

/* vim: set tabstop=2 softtabstop=2 shiftwidth=2 noexpandtab cinoptions-=(0 : */
/* vim: set cinoptions+=t0 filetype=c : */
