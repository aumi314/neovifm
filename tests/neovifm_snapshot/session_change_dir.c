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

static char *
save_environment(const char name[])
{
	const char *const value = getenv(name);
	return value == NULL ? NULL : strdup(value);
}

static void
restore_environment(const char name[], char *saved)
{
	if(saved == NULL)
		assert_int_equal(0, unsetenv(name));
	else
		assert_int_equal(0, setenv(name, saved, 1));
	free(saved);
}

TEST(session_change_dir_resolves_absolute_relative_and_pane_paths)
{
	const char *const left = SANDBOX_PATH "/cd-left";
	const char *const right = SANDBOX_PATH "/cd-right";
	const char *const target = SANDBOX_PATH "/cd-target";
	const char *const child = SANDBOX_PATH "/cd-target/child";
	const char *const right_child = SANDBOX_PATH "/cd-right/other";
	create_dir(left);
	create_dir(right);
	create_dir(target);
	create_dir(child);
	create_dir(right_child);
	make_file(SANDBOX_PATH "/cd-target/file.txt", "f");
	make_file(SANDBOX_PATH "/cd-target/child/inside.txt", "i");
	make_file(SANDBOX_PATH "/cd-right/other/right.txt", "r");

	nv_workspace_session_t session = {};
	nv_snapshot_error_t error = {};
	assert_success(nv_workspace_session_init(left, right, &session, &error));

	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_CHANGE_DIR, .change_dir_path = (char *)target,
	}, &error));
	assert_string_equal(target, session.left.cwd_display);
	assert_int_equal(2, session.left.entry_count);
	assert_true(entry_index(&session.left, "file.txt") < session.left.entry_count);

	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_CHANGE_DIR, .change_dir_path = (char *)"child",
	}, &error));
	assert_string_equal(child, session.left.cwd_display);
	assert_int_equal(1, session.left.entry_count);
	assert_string_equal("inside.txt",
			session.left.entries[session.left.cursor].name_display);

	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_CHANGE_DIR, .has_pane = 1, .pane = NV_SESSION_RIGHT,
		.change_dir_path = (char *)"other",
	}, &error));
	assert_int_equal(NV_SESSION_LEFT, session.active_pane);
	assert_string_equal(right_child, session.right.cwd_display);
	assert_string_equal("right.txt",
			session.right.entries[session.right.cursor].name_display);

	nv_workspace_session_free(&session);
	nv_snapshot_error_free(&error);
	remove_file(SANDBOX_PATH "/cd-right/other/right.txt");
	remove_file(SANDBOX_PATH "/cd-target/child/inside.txt");
	remove_file(SANDBOX_PATH "/cd-target/file.txt");
	remove_dir(right_child);
	remove_dir(child);
	remove_dir(target);
	remove_dir(left);
	remove_dir(right);
}

TEST(session_change_dir_expands_tilde_using_session_home)
{
	const char *const home = SANDBOX_PATH "/cd-home";
	const char *const child = SANDBOX_PATH "/cd-home/child";
	const char *const left = SANDBOX_PATH "/cd-home-left";
	const char *const right = SANDBOX_PATH "/cd-home-right";
	create_dir(home);
	create_dir(child);
	create_dir(left);
	create_dir(right);
	make_file(SANDBOX_PATH "/cd-home/child/home.txt", "h");
	char *const saved_home = save_environment("HOME");
	char *const saved_profile = save_environment("USERPROFILE");
	assert_int_equal(0, setenv("HOME", home, 1));
	assert_int_equal(0, setenv("USERPROFILE", home, 1));

	nv_workspace_session_t session = {};
	nv_snapshot_error_t error = {};
	assert_success(nv_workspace_session_init(left, right, &session, &error));
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_CHANGE_DIR, .change_dir_path = (char *)"~",
	}, &error));
	assert_string_equal(home, session.left.cwd_display);

	char expected[512];
	snprintf(expected, sizeof(expected), "%s/child", home);
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_CHANGE_DIR, .change_dir_path = (char *)"~/child",
	}, &error));
	assert_string_equal(expected, session.left.cwd_display);
	assert_string_equal("home.txt",
			session.left.entries[session.left.cursor].name_display);

	nv_workspace_session_free(&session);
	nv_snapshot_error_free(&error);
	restore_environment("HOME", saved_home);
	restore_environment("USERPROFILE", saved_profile);
	remove_file(SANDBOX_PATH "/cd-home/child/home.txt");
	remove_dir(child);
	remove_dir(home);
	remove_dir(left);
	remove_dir(right);
}

TEST(session_change_dir_rejects_invalid_missing_and_file_paths_without_mutation)
{
	const char *const left = SANDBOX_PATH "/cd-error-left";
	const char *const right = SANDBOX_PATH "/cd-error-right";
	create_dir(left);
	create_dir(right);
	make_file(SANDBOX_PATH "/cd-error-left/plain.txt", "p");

	nv_workspace_session_t session = {};
	nv_snapshot_error_t error = {};
	assert_success(nv_workspace_session_init(left, right, &session, &error));
	const uint64_t revision = session.left.snapshot_revision;

	assert_failure(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_CHANGE_DIR,
		.change_dir_path = (char *)(SANDBOX_PATH "/cd-error-missing"),
	}, &error));
	assert_non_null(error.code);
	assert_string_equal(left, session.left.cwd_display);
	assert_true(session.left.snapshot_revision == revision);
	nv_snapshot_error_free(&error);

	assert_failure(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_CHANGE_DIR,
		.change_dir_path = (char *)(SANDBOX_PATH "/cd-error-left/plain.txt"),
	}, &error));
	assert_non_null(error.code);
	assert_string_equal(left, session.left.cwd_display);
	assert_true(session.left.snapshot_revision == revision);
	nv_snapshot_error_free(&error);

	assert_failure(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_CHANGE_DIR, .change_dir_path = (char *)"",
	}, &error));
	assert_string_equal("invalid-path", error.code);
	assert_string_equal(left, session.left.cwd_display);
	assert_true(session.left.snapshot_revision == revision);
	nv_snapshot_error_free(&error);

	char too_long[NV_SESSION_MAX_PATH_BYTES + 2U];
	memset(too_long, 'a', NV_SESSION_MAX_PATH_BYTES + 1U);
	too_long[NV_SESSION_MAX_PATH_BYTES + 1U] = '\0';
	assert_failure(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_CHANGE_DIR, .change_dir_path = too_long,
	}, &error));
	assert_string_equal("invalid-path", error.code);
	assert_string_equal(left, session.left.cwd_display);
	assert_true(session.left.snapshot_revision == revision);
	nv_snapshot_error_free(&error);

	nv_workspace_session_free(&session);
	remove_file(SANDBOX_PATH "/cd-error-left/plain.txt");
	remove_dir(left);
	remove_dir(right);
}

TEST(session_change_dir_integrates_history_and_restores_cursor_history)
{
	const char *const left = SANDBOX_PATH "/cd-history-left";
	const char *const right = SANDBOX_PATH "/cd-history-right";
	const char *const child = SANDBOX_PATH "/cd-history-left/child";
	create_dir(left);
	create_dir(right);
	create_dir(child);
	make_file(SANDBOX_PATH "/cd-history-left/z.txt", "z");
	make_file(SANDBOX_PATH "/cd-history-left/child/inside.txt", "i");
	make_file(SANDBOX_PATH "/cd-history-left/child/z.txt", "z");

	nv_workspace_session_t session = {};
	nv_snapshot_error_t error = {};
	assert_success(nv_workspace_session_init(left, right, &session, &error));
	select_entry(&session, NV_SESSION_LEFT, "child", &error);
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_ENTER,
	}, &error));
	select_entry(&session, NV_SESSION_LEFT, "z.txt", &error);
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_CHANGE_DIR, .change_dir_path = (char *)left,
	}, &error));
	assert_string_equal(left, session.left.cwd_display);
	assert_string_equal("child",
			session.left.entries[session.left.cursor].name_display);

	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_CHANGE_DIR, .change_dir_path = (char *)"child",
	}, &error));
	assert_string_equal(child, session.left.cwd_display);
	assert_string_equal("z.txt",
			session.left.entries[session.left.cursor].name_display);

	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_HISTORY_BACK,
	}, &error));
	assert_string_equal(left, session.left.cwd_display);
	assert_string_equal("child",
			session.left.entries[session.left.cursor].name_display);
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_HISTORY_FORWARD,
	}, &error));
	assert_string_equal(child, session.left.cwd_display);
	assert_string_equal("z.txt",
			session.left.entries[session.left.cursor].name_display);

	nv_workspace_session_free(&session);
	nv_snapshot_error_free(&error);
	remove_file(SANDBOX_PATH "/cd-history-left/child/inside.txt");
	remove_file(SANDBOX_PATH "/cd-history-left/child/z.txt");
	remove_file(SANDBOX_PATH "/cd-history-left/z.txt");
	remove_dir(child);
	remove_dir(left);
	remove_dir(right);
}

TEST(session_change_dir_preserves_tab_show_hidden_and_sort_settings)
{
	const char *const left = SANDBOX_PATH "/cd-prefs-left";
	const char *const right = SANDBOX_PATH "/cd-prefs-right";
	const char *const child = SANDBOX_PATH "/cd-prefs-left/child";
	create_dir(left);
	create_dir(right);
	create_dir(child);
	make_file(SANDBOX_PATH "/cd-prefs-left/.hidden", "h");
	make_file(SANDBOX_PATH "/cd-prefs-left/visible", "v");
	make_file(SANDBOX_PATH "/cd-prefs-left/child/.hidden-child", "h");
	make_file(SANDBOX_PATH "/cd-prefs-left/child/visible-child", "v");

	nv_workspace_session_t session = {};
	nv_snapshot_error_t error = {};
	assert_success(nv_workspace_session_init(left, right, &session, &error));
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_TOGGLE_HIDDEN, .hidden_mode = NV_SESSION_HIDDEN_HIDE,
	}, &error));
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_SORT_BY, .pane = NV_SESSION_LEFT,
		.sort_key = NV_SORT_SIZE,
	}, &error));
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_SORT_BY, .pane = NV_SESSION_LEFT,
		.sort_key = NV_SORT_SIZE,
	}, &error));
	assert_int_equal(0, session.left.show_hidden);
	assert_true(session.left.sort_descending);

	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_CHANGE_DIR, .change_dir_path = (char *)"child",
	}, &error));
	assert_string_equal(child, session.left.cwd_display);
	assert_int_equal(0, session.left.show_hidden);
	assert_int_equal(NV_SORT_SIZE, session.left.sort_key);
	assert_true(session.left.sort_descending);
	assert_int_equal(1, session.left.entry_count);
	assert_int_equal(1, session.left.filtered_count);
	assert_true(entry_index(&session.left, "visible-child") <
			session.left.entry_count);
	assert_true(entry_index(&session.left, ".hidden-child") ==
			session.left.entry_count);

	nv_workspace_session_free(&session);
	nv_snapshot_error_free(&error);
	remove_file(SANDBOX_PATH "/cd-prefs-left/child/.hidden-child");
	remove_file(SANDBOX_PATH "/cd-prefs-left/child/visible-child");
	remove_file(SANDBOX_PATH "/cd-prefs-left/.hidden");
	remove_file(SANDBOX_PATH "/cd-prefs-left/visible");
	remove_dir(child);
	remove_dir(left);
	remove_dir(right);
}
